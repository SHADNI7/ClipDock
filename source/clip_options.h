#pragma once
#include "clip_export.h"
#include <QDialog>
#include <QImage>
#include <QJsonObject>
#include <QRectF>
#include <memory>

// Self-contained advanced options; old profiles default to original audio and 1080p.
struct ClipOptions {
    ClipAudioMode audioMode=ClipAudioMode::All;
    int gameTrack=1,micTrack=2; // real stream indices, 1-based in this API/UI
    bool stacked=false,webcamTop=true,normalizeAudio=false,safeGuide=false;
    QRectF gameROI{0,0,100,100},webcamROI{72,0,28,28}; // percent of combined recorded frame
    int webcamHeightPercent=30,verticalHeight=1920,targetFps=60;
    int safeTop=8,safeBottom=15,safeSide=6; // approximate visual guide only, never baked
    static ClipOptions fromJson(const QJsonObject&);
    QJsonObject toJson()const;
    void normalize();
    void apply(ClipJob&)const;
};
// CPU-only bounded preview; actual source frame, no capture or file I/O here.
QImage renderPortraitPreview(const QImage&,const ClipOptions&,bool fit,int anchor,int width=270);

class ClipOptionsDialog final: public QDialog {
public:
    explicit ClipOptionsDialog(const ClipOptions&,bool fit,int anchor,QWidget* parent=nullptr);
    ~ClipOptionsDialog() override;
    ClipOptions options()const;
    void setPreviewFrame(const QImage&); // also useful for independent deterministic widget QA
protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
private:
    struct Impl;
    std::unique_ptr<Impl> d;
};