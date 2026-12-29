#include "live_preview.h"
#include <obs.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <algorithm>
#include <cstring>
#include <cmath>

using namespace std::chrono_literals;
namespace {
constexpr uint32_t MaxDimension=480;
constexpr uint32_t MaxRowsBytes=MaxDimension*4;
}
LivePreview::~LivePreview(){stop();}

QSize LivePreview::boundedSize(uint32_t width,uint32_t height){
    if(!width||!height)return {};
    const double scale=std::min({1.0,double(MaxDimension)/width,double(MaxDimension)/height});
    return QSize(std::max(1,int(std::lround(width*scale))),std::max(1,int(std::lround(height*scale))));
}
QImage LivePreview::copyBgraRows(const uint8_t* data,uint32_t pitch,uint32_t width,uint32_t height){
    if(!data||!width||!height||width>MaxDimension||height>MaxDimension||pitch<width*4)return {};
    QImage image(int(width),int(height),QImage::Format_RGB32);
    if(image.isNull())return {};
    // OBS's Windows BGRA staging format and Qt RGB32 are B,G,R,A in memory on x64.
    // Copy all rows before unmapping; do not retain a pointer into OBS's staging buffer.
    for(uint32_t y=0;y<height;++y){
        auto* row=image.scanLine(int(y));
        std::memcpy(row,data+size_t(y)*pitch,width*4);
        for(uint32_t x=0;x<width;++x)row[x*4+3]=255;
    }
    return image;
}
bool LivePreview::request(){
    if(!obs_initialized())return false;
    const auto now=Clock::now();
    if(lastRequest_!=Clock::time_point{}&&now-lastRequest_<750ms)return false;
    obs_video_info vi{};
    if(!obs_get_video_info(&vi)||!vi.base_width||!vi.base_height)return false;
    if(inFlight_.load(std::memory_order_acquire)||requested_.load(std::memory_order_acquire))return false;
    if(!registered_){
        enabled_.store(true,std::memory_order_release);
        obs_add_main_rendered_callback(&LivePreview::rendered,this);
        registered_=true;
    }
    lastRequest_=now;
    requested_.store(true,std::memory_order_release);
    return true;
}
QImage LivePreview::takeFrame(){
    std::lock_guard<std::mutex> lock(mailbox_);
    QImage result=std::move(latest_);latest_=QImage();
    return result;
}
void LivePreview::stop(){
    enabled_.store(false,std::memory_order_release);
    requested_.store(false,std::memory_order_release);
    // libobs remove synchronizes with its graphics callback-list mutex. Do NOT
    // enter graphics (or hold the mailbox) while removing the callback.
    if(registered_&&obs_initialized())obs_remove_main_rendered_callback(&LivePreview::rendered,this);
    registered_=false;
    if(obs_initialized()&&(stage_||render_)){
        obs_enter_graphics();
        destroyGraphics();
        obs_leave_graphics();
    }else{
        stage_=nullptr;render_=nullptr;width_=height_=0;awaitingRead_=false;
    }
    inFlight_.store(false,std::memory_order_release);
    lastRequest_=Clock::time_point{};
    std::lock_guard<std::mutex> lock(mailbox_);latest_=QImage();
}
void LivePreview::destroyGraphics(){
    if(stage_)gs_stagesurface_destroy(stage_);
    if(render_)gs_texrender_destroy(render_);
    stage_=nullptr;render_=nullptr;width_=height_=0;awaitingRead_=false;
}
void LivePreview::rendered(void* self){
    static_cast<LivePreview*>(self)->onRendered();
}
void LivePreview::onRendered(){
    // Executed on libobs's graphics thread after rendering; no widget/Qt event
    // calls. Invisible or idle preview does no GPU work.
    if(!enabled_.load(std::memory_order_acquire))return;
    if(awaitingRead_){
        // GPU copy was submitted on a past render; let several frames finish
        // before mapping, rather than synchronously stalling the same render.
        if(Clock::now()-stagedAt_<80ms)return;
        uint8_t* mapped=nullptr;uint32_t pitch=0;
        QImage frame;
        if(stage_&&gs_stagesurface_map(stage_,&mapped,&pitch)){
            frame=copyBgraRows(mapped,pitch,width_,height_);
            gs_stagesurface_unmap(stage_);
        }
        awaitingRead_=false;
        inFlight_.store(false,std::memory_order_release);
        if(!frame.isNull()&&enabled_.load(std::memory_order_acquire)){
            std::lock_guard<std::mutex> lock(mailbox_);latest_=std::move(frame);
        }
        return;
    }
    if(!requested_.exchange(false,std::memory_order_acq_rel))return;
    inFlight_.store(true,std::memory_order_release);
    obs_video_info vi{};
    if(!obs_get_video_info(&vi)){inFlight_.store(false,std::memory_order_release);return;}
    auto* program=obs_get_main_texture();
    if(!program){inFlight_.store(false,std::memory_order_release);return;}
    const uint32_t baseW=gs_texture_get_width(program),baseH=gs_texture_get_height(program);
    const QSize sz=boundedSize(baseW,baseH);
    if(sz.isEmpty()){inFlight_.store(false,std::memory_order_release);return;}
    const uint32_t w=uint32_t(sz.width()),h=uint32_t(sz.height());
    if(!render_||!stage_||width_!=w||height_!=h){
        destroyGraphics();
        render_=gs_texrender_create(GS_BGRA,GS_ZS_NONE);
        stage_=gs_stagesurface_create(w,h,GS_BGRA);
        width_=w;height_=h;
    }
    if(!render_||!stage_){destroyGraphics();inFlight_.store(false,std::memory_order_release);return;}
    gs_texrender_reset(render_);
    if(!gs_texrender_begin(render_,w,h)){inFlight_.store(false,std::memory_order_release);return;}
    // Texrender saves/restores target, viewport, projection and matrix. OBS's
    // main-texture utility keeps official SDR/HDR conversion and blend state.
    struct vec4 clear{};vec4_set(&clear,0.0f,0.0f,0.0f,1.0f);
    gs_clear(GS_CLEAR_COLOR,&clear,1.0f,0);
    gs_ortho(0.0f,float(baseW),0.0f,float(baseH),-100.0f,100.0f);
    obs_render_main_texture();
    gs_texrender_end(render_);
    auto* resized=gs_texrender_get_texture(render_);
    if(!resized){inFlight_.store(false,std::memory_order_release);return;}
    gs_stage_texture(stage_,resized);
    stagedAt_=Clock::now();
    awaitingRead_=true;
}
