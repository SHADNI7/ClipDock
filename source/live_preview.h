#pragma once
#include <QImage>
#include <QSize>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>

struct gs_texture_render;
struct gs_stage_surface;

// Local, volatile, on-demand program preview. The UI owns visibility and calls
// request()/takeFrame()/stop() from its own Qt thread. No disk, network, encoder,
// new canvas/output, audio callback, or OS screen capture.
class LivePreview final {
public:
    LivePreview() = default;
    ~LivePreview();
    LivePreview(const LivePreview&) = delete;
    LivePreview& operator=(const LivePreview&) = delete;
    bool request();                    // queues at most one readback, max every 750 ms
    QImage takeFrame();                // detached CPU image; null when no new frame
    void stop();                       // remove callback, drop pending/new frame, release GPU memory
    static QSize boundedSize(uint32_t width,uint32_t height);
    static QImage copyBgraRows(const uint8_t* data,uint32_t pitch,uint32_t width,uint32_t height);
private:
    using Clock=std::chrono::steady_clock;
    static void rendered(void* self);
    void onRendered();
    void destroyGraphics();
    std::atomic<bool> enabled_{false};
    std::atomic<bool> requested_{false};
    std::atomic<bool> inFlight_{false};
    bool registered_=false;                 // UI thread only
    Clock::time_point lastRequest_{};       // UI thread only
    gs_texture_render* render_=nullptr;     // graphics callback only, or stopped
    gs_stage_surface* stage_=nullptr;
    uint32_t width_=0,height_=0;
    bool awaitingRead_=false;
    Clock::time_point stagedAt_{};
    std::mutex mailbox_;
    QImage latest_;
};
