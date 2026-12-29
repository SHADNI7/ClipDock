#include "live_preview.h"
#include <iostream>
#include <stdexcept>
#include <array>
static unsigned checks=0;
void check(bool v,const char* s){++checks;if(!v)throw std::runtime_error(s);}
int main(){
    check(LivePreview::boundedSize(1920,1080)==QSize(480,270),"16:9");
    check(LivePreview::boundedSize(3440,1440)==QSize(480,201),"ultrawide");
    check(LivePreview::boundedSize(1080,1920)==QSize(270,480),"portrait");
    check(LivePreview::boundedSize(320,180)==QSize(320,180),"never upscale");
    check(LivePreview::boundedSize(0,100).isEmpty(),"empty width");
    check(LivePreview::boundedSize(100,0).isEmpty(),"empty height");
    check(LivePreview::boundedSize(10000,1)==QSize(480,1),"positive skinny");
    std::array<uint8_t,24> data{0,0,255,1, 0,255,0,2, 20,30,40,50, 255,0,0,3, 10,20,30,4, 99,99,99,99};
    auto frame=LivePreview::copyBgraRows(data.data(),12,2,2);
    check(frame.size()==QSize(2,2),"padded stride");
    check(frame.pixelColor(0,0)==QColor(255,0,0),"top-left red");
    check(frame.pixelColor(1,0)==QColor(0,255,0),"top-right green");
    check(frame.pixelColor(0,1)==QColor(0,0,255),"bottom-left blue");
    check(frame.pixelColor(1,1)==QColor(30,20,10),"bottom-right opaque");
    data.fill(0);check(frame.pixelColor(0,0)==QColor(255,0,0),"detached copy");
    check(LivePreview::copyBgraRows(nullptr,12,2,2).isNull(),"null");
    check(LivePreview::copyBgraRows(data.data(),7,2,2).isNull(),"pitch");
    check(LivePreview::copyBgraRows(data.data(),12,2,481).isNull(),"bounded");
    LivePreview p;
    check(!p.request(),"no OBS context");
    check(p.takeFrame().isNull(),"fallback");
    p.stop();p.stop();
    check(p.takeFrame().isNull(),"idempotent stop");
    std::cout<<"PASS "<<checks<<" static/CPU preview checks\n";
}