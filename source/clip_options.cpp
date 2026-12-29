#include "clip_options.h"
#include "live_preview.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <array>
#include <cmath>

namespace {
constexpr int MinROI=5, MinCamHeight=15, MaxCamHeight=60;
int audioId(ClipAudioMode m){switch(m){case ClipAudioMode::Game:return 1;case ClipAudioMode::Mic:return 2;case ClipAudioMode::GameAndMic:return 3;case ClipAudioMode::MixAll:return 4;default:return 0;}}
ClipAudioMode audioMode(int n){switch(n){case 1:return ClipAudioMode::Game;case 2:return ClipAudioMode::Mic;case 3:return ClipAudioMode::GameAndMic;case 4:return ClipAudioMode::MixAll;default:return ClipAudioMode::All;}}
QRectF saneROI(QRectF r,QRectF fallback){
    if(!std::isfinite(r.x())||!std::isfinite(r.y())||!std::isfinite(r.width())||!std::isfinite(r.height()))r=fallback;
    const qreal w=qBound(qreal(MinROI),r.width(),qreal(100)),h=qBound(qreal(MinROI),r.height(),qreal(100));
    return QRectF(qBound(qreal(0),r.x(),100-w),qBound(qreal(0),r.y(),100-h),w,h);
}
QJsonObject rectJson(QRectF r){return{{QStringLiteral("x"),r.x()},{QStringLiteral("y"),r.y()},{QStringLiteral("w"),r.width()},{QStringLiteral("h"),r.height()}};}
QRectF readRect(const QJsonObject& o,QRectF d){return saneROI(QRectF(o.value(QStringLiteral("x")).toDouble(d.x()),o.value(QStringLiteral("y")).toDouble(d.y()),o.value(QStringLiteral("w")).toDouble(d.width()),o.value(QStringLiteral("h")).toDouble(d.height())),d);}
QRectF pixels(const QRectF& r,const QSize& size){return{size.width()*r.x()/100.,size.height()*r.y()/100.,size.width()*r.width()/100.,size.height()*r.height()/100.};}
QRectF fitted(QRectF r,QSizeF src){if(src.isEmpty()||r.isEmpty())return{};const qreal k=qMin(r.width()/src.width(),r.height()/src.height());QSizeF sz=src*k;return QRectF(r.center()-QPointF(sz.width()/2,sz.height()/2),sz);}
QRectF cropped(QRectF src,QSizeF dst,int anchor){if(src.isEmpty()||dst.isEmpty())return{};const qreal ar=dst.width()/dst.height();if(src.width()/src.height()>ar){qreal w=src.height()*ar;return{src.x()+(src.width()-w)*qBound(0,anchor,100)/100.,src.y(),w,src.height()};}qreal h=src.width()/ar;return{src.x(),src.y()+(src.height()-h)/2,src.width(),h};}
void paintRegion(QPainter& p,const QImage& frame,QRectF src,QRectF dst,bool fit,int anchor){if(src.isEmpty()||dst.isEmpty())return;if(fit)dst=fitted(dst,src.size());else src=cropped(src,dst.size(),anchor);p.drawImage(dst,frame,src);}
QLabel* label(const QString& t){auto* l=new QLabel(t);l->setWordWrap(true);l->setMinimumWidth(0);l->setMinimumHeight(qMax(20,l->fontMetrics().height()+4));auto policy=QSizePolicy(QSizePolicy::Ignored,QSizePolicy::Minimum);policy.setHeightForWidth(true);l->setSizePolicy(policy);return l;}
void row(QVBoxLayout* l,const QString& title,QWidget* widget){auto* h=new QHBoxLayout;h->setSpacing(6);h->addWidget(label(title),1);h->addWidget(widget,1);l->addLayout(h);}
QComboBox* combo(const char* name){auto* c=new QComboBox;c->setObjectName(QString::fromLatin1(name));c->setMinimumWidth(0);c->setMinimumHeight(32);c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);c->setMinimumContentsLength(12);c->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);return c;}
void select(QComboBox* c,int data){int i=c->findData(data);if(i>=0)c->setCurrentIndex(i);}
QSpinBox* spin(const char* name,int min,int max,int value,QString suffix={}){auto* s=new QSpinBox;s->setObjectName(QString::fromLatin1(name));s->setRange(min,max);s->setValue(value);s->setSuffix(suffix);s->setKeyboardTracking(false);s->setMinimumWidth(0);s->setMinimumHeight(32);s->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);return s;}
class PreviewPane final:public QWidget {
public:
    explicit PreviewPane(QWidget* p=nullptr):QWidget(p){setObjectName(QStringLiteral("clipdockAdvancedPreview"));setMinimumHeight(190);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);}
    ClipOptions options; bool fit=false;int anchor=50;QImage image;
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QColor base=palette().color(QPalette::Base),txt=palette().color(QPalette::Text),grid=palette().color(QPalette::Mid),accent(89,181,167),camera(239,177,86);
        p.fillRect(rect(),palette().color(QPalette::Window));
        QRectF bounds=rect().adjusted(3,3,-3,-3);if(bounds.width()<110)return;
        const qreal outH=bounds.height()-26,outW=outH*9/16.;
        QRectF out(bounds.right()-outW-5,bounds.top()+20,outW,outH),sourceArea(bounds.left()+5,bounds.top()+20,qMax(10.,out.left()-bounds.left()-13),outH);
        p.setPen(txt);p.drawText(QRectF(sourceArea.left(),bounds.top(),sourceArea.width(),18),Qt::AlignLeft|Qt::AlignVCenter,QStringLiteral("Кадр OBS"));p.drawText(QRectF(out.left(),bounds.top(),out.width(),18),Qt::AlignCenter,QStringLiteral("9:16"));
        QRectF src=fitted(sourceArea,image.isNull()?QSizeF(16,9):QSizeF(image.size()));
        p.setPen(QPen(grid,1));p.setBrush(base);p.drawRoundedRect(src,4,4);p.drawRoundedRect(out,4,4);
        if(!image.isNull()){
            p.drawImage(src,image);QImage preview=renderPortraitPreview(image,options,fit,anchor);if(!preview.isNull())p.drawImage(out,preview);
        }else{
            p.setPen(txt);p.drawText(src.adjusted(8,4,-8,-4),Qt::AlignCenter|Qt::TextWordWrap,QStringLiteral("Ожидаем кадр программы OBS"));
            p.setPen(txt);p.drawText(out.adjusted(4,4,-4,-4),Qt::AlignCenter|Qt::TextWordWrap,QStringLiteral("Композиция"));
        }
        auto overlay=[&](QRectF roi,const QColor& c,const QString& t){QRectF r(src.x()+src.width()*roi.x()/100,src.y()+src.height()*roi.y()/100,src.width()*roi.width()/100,src.height()*roi.height()/100);QColor fill=c;fill.setAlpha(25);p.fillRect(r,fill);p.setPen(QPen(c,2));p.setBrush(Qt::NoBrush);p.drawRect(r.adjusted(1,1,-1,-1));if(r.width()>32&&r.height()>20){QRectF tr=r.adjusted(4,2,-3,-2);p.setPen(c);p.drawText(tr,Qt::AlignTop|Qt::AlignLeft,t);}};
        if(options.stacked){overlay(options.gameROI,accent,QStringLiteral("Игра"));overlay(options.webcamROI,camera,QStringLiteral("Камера"));const qreal y=options.webcamTop?out.top()+out.height()*options.webcamHeightPercent/100.:out.bottom()-out.height()*options.webcamHeightPercent/100.;p.setPen(QPen(camera,1,Qt::DashLine));p.drawLine(QPointF(out.left(),y),QPointF(out.right(),y));}
        else if(!fit&&!image.isNull()){QRectF c=cropped(QRectF(QPointF(),image.size()),QSizeF(9,16),anchor);overlay(QRectF(c.x()*100/image.width(),c.y()*100/image.height(),c.width()*100/image.width(),c.height()*100/image.height()),accent,QString());}
        else if(!image.isNull())overlay(QRectF(0,0,100,100),accent,QString());
                if(options.safeGuide){const qreal side=out.width()*options.safeSide/100.,top=out.height()*options.safeTop/100.,bottom=out.height()*options.safeBottom/100.;QRectF safe=out.adjusted(side,top,-side,-bottom);QColor mask(0,0,0,90);p.fillRect(QRectF(out.left(),out.top(),out.width(),top),mask);p.fillRect(QRectF(out.left(),safe.bottom(),out.width(),bottom),mask);p.fillRect(QRectF(out.left(),safe.top(),side,safe.height()),mask);p.fillRect(QRectF(safe.right(),safe.top(),side,safe.height()),mask);p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(246,222,107),1.25,Qt::DashLine));p.drawRect(safe);}
        p.setBrush(Qt::NoBrush);p.setPen(QPen(grid,1));p.drawRect(out);
    }
};
struct RegionEditor {
    std::array<QSpinBox*,4> fields{}; // x, y, width, height; maximums depend on the other field
    QWidget* build(const QString& title,const char* stem,QRectF r){
        auto* box=new QGroupBox(title);auto* g=new QGridLayout(box);g->setSizeConstraint(QLayout::SetMinimumSize);box->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);g->setContentsMargins(8,8,8,8);g->setHorizontalSpacing(5);g->setVerticalSpacing(4);
        const char* names[]={"X","Y","W","H"};const QString captions[]={QStringLiteral("Слева"),QStringLiteral("Сверху"),QStringLiteral("Ширина"),QStringLiteral("Высота")};const int vals[]={qRound(r.x()),qRound(r.y()),qRound(r.width()),qRound(r.height())};
        for(int i=0;i<4;i++){const QByteArray id=QByteArray(stem)+names[i];fields[i]=spin(id.constData(),i<2?0:MinROI,i<2?100-MinROI:100,vals[i],QStringLiteral("%"));fields[i]->setPrefix(captions[i]+QStringLiteral(": "));fields[i]->setAccessibleName(captions[i]);g->addWidget(fields[i],i/2,i%2);}
        g->setColumnStretch(0,1);g->setColumnStretch(1,1);return box;
    }
    void setBounds(){// honor edited coordinate by shrinking only the available maximum; no invalid rectangle
        const QSignalBlocker a(fields[0]),b(fields[1]),c(fields[2]),d(fields[3]);
        fields[0]->setMaximum(100-fields[2]->value());fields[1]->setMaximum(100-fields[3]->value());
        fields[2]->setMaximum(100-fields[0]->value());fields[3]->setMaximum(100-fields[1]->value());
    }
    QRectF value()const{return saneROI({qreal(fields[0]->value()),qreal(fields[1]->value()),qreal(fields[2]->value()),qreal(fields[3]->value())},QRectF(0,0,100,100));}
};
}

void ClipOptions::normalize(){audioMode=::audioMode(audioId(audioMode));gameTrack=qBound(1,gameTrack,6);micTrack=qBound(1,micTrack,6);gameROI=saneROI(gameROI,QRectF(0,0,100,100));webcamROI=saneROI(webcamROI,QRectF(72,0,28,28));webcamHeightPercent=qBound(MinCamHeight,webcamHeightPercent,MaxCamHeight);verticalHeight=verticalHeight==1280?1280:1920;targetFps=targetFps==30||targetFps==60?targetFps:0;safeTop=qBound(0,safeTop,40);safeBottom=qBound(0,safeBottom,40);safeSide=qBound(0,safeSide,30);}
ClipOptions ClipOptions::fromJson(const QJsonObject& j){ClipOptions o;o.audioMode=::audioMode(j.value(QStringLiteral("audio_mode")).toInt());o.gameTrack=j.value(QStringLiteral("game_track")).toInt(1);o.micTrack=j.value(QStringLiteral("mic_track")).toInt(2);o.stacked=j.value(QStringLiteral("stacked")).toBool(false);o.webcamTop=j.value(QStringLiteral("webcam_top")).toBool(true);o.gameROI=readRect(j.value(QStringLiteral("game_roi")).toObject(),o.gameROI);o.webcamROI=readRect(j.value(QStringLiteral("webcam_roi")).toObject(),o.webcamROI);o.webcamHeightPercent=j.value(QStringLiteral("webcam_height")).toInt(30);o.verticalHeight=j.value(QStringLiteral("vertical_height")).toInt(1920);o.targetFps=j.value(QStringLiteral("target_fps")).toInt(60);o.normalizeAudio=j.value(QStringLiteral("normalize_audio")).toBool(false);o.safeGuide=j.value(QStringLiteral("safe_guide")).toBool(false);o.safeTop=j.value(QStringLiteral("safe_top")).toInt(8);o.safeBottom=j.value(QStringLiteral("safe_bottom")).toInt(15);o.safeSide=j.value(QStringLiteral("safe_side")).toInt(6);o.normalize();return o;}
QJsonObject ClipOptions::toJson()const{ClipOptions v=*this;v.normalize();return{{QStringLiteral("audio_mode"),audioId(v.audioMode)},{QStringLiteral("game_track"),v.gameTrack},{QStringLiteral("mic_track"),v.micTrack},{QStringLiteral("stacked"),v.stacked},{QStringLiteral("webcam_top"),v.webcamTop},{QStringLiteral("game_roi"),rectJson(v.gameROI)},{QStringLiteral("webcam_roi"),rectJson(v.webcamROI)},{QStringLiteral("webcam_height"),v.webcamHeightPercent},{QStringLiteral("vertical_height"),v.verticalHeight},{QStringLiteral("target_fps"),v.targetFps},{QStringLiteral("normalize_audio"),v.normalizeAudio},{QStringLiteral("safe_guide"),v.safeGuide},{QStringLiteral("safe_top"),v.safeTop},{QStringLiteral("safe_bottom"),v.safeBottom},{QStringLiteral("safe_side"),v.safeSide}};}
void ClipOptions::apply(ClipJob& j)const{ClipOptions v=*this;v.normalize();j.audioMode=v.audioMode;j.gameTrack=v.gameTrack;j.micTrack=v.micTrack;j.stacked=j.portrait&&v.stacked;j.webcamTop=v.webcamTop;j.gameROI=v.gameROI;j.webcamROI=v.webcamROI;j.webcamHeightPercent=v.webcamHeightPercent;j.verticalHeight=v.verticalHeight;j.targetFps=j.portrait?v.targetFps:0;j.normalizeAudio=v.normalizeAudio;}
QImage renderPortraitPreview(const QImage& source,const ClipOptions& config,bool fit,int anchor,int width){
    if(source.isNull())return{};ClipOptions o=config;o.normalize();width=qBound(90,width,540);const int height=qRound(width*16/9.);QImage dst(width,height,QImage::Format_RGB32);dst.fill(Qt::black);
    QPainter p(&dst);p.setRenderHint(QPainter::SmoothPixmapTransform);const QRectF all(0,0,width,height);
    if(!o.stacked)paintRegion(p,source,QRectF(QPointF(),source.size()),all,fit,anchor);
    else{const int ch=qBound(1,qRound(height*o.webcamHeightPercent/100.),height-1);const QRectF cam(0,o.webcamTop?0:height-ch,width,ch),game(0,o.webcamTop?ch:0,width,height-ch);paintRegion(p,source,pixels(o.gameROI,source.size()),game,fit,anchor);paintRegion(p,source,pixels(o.webcamROI,source.size()),cam,false,50);}
    return dst;
}

struct ClipOptionsDialog::Impl {
    ClipOptions values;LivePreview capture;QTimer timer;PreviewPane* preview=nullptr;QLabel* status=nullptr;
    QComboBox *quality=nullptr,*fps=nullptr,*audio=nullptr,*position=nullptr;QSpinBox *gameTrack=nullptr,*micTrack=nullptr,*cameraHeight=nullptr;QCheckBox *stacked=nullptr,*normalizeAudio=nullptr,*safeGuide=nullptr;QSpinBox *safeTop=nullptr,*safeBottom=nullptr,*safeSide=nullptr;QWidget *layoutOptions=nullptr,*guideOptions=nullptr;RegionEditor game,cam;
    void update(){
        game.setBounds();cam.setBounds();values.verticalHeight=quality->currentData().toInt();values.targetFps=fps->currentData().toInt();values.audioMode=::audioMode(audio->currentData().toInt());values.gameTrack=gameTrack->value();values.micTrack=micTrack->value();values.stacked=stacked->isChecked();values.webcamTop=position->currentData().toBool();values.webcamHeightPercent=cameraHeight->value();values.gameROI=game.value();values.webcamROI=cam.value();values.normalizeAudio=normalizeAudio->isChecked();values.safeGuide=safeGuide->isChecked();values.safeTop=safeTop->value();values.safeBottom=safeBottom->value();values.safeSide=safeSide->value();values.normalize();guideOptions->setVisible(values.safeGuide);
        layoutOptions->setVisible(values.stacked);layoutOptions->updateGeometry();guideOptions->updateGeometry();gameTrack->setEnabled(values.audioMode==ClipAudioMode::Game||values.audioMode==ClipAudioMode::GameAndMic);micTrack->setEnabled(values.audioMode==ClipAudioMode::Mic||values.audioMode==ClipAudioMode::GameAndMic);preview->options=values;preview->update();
    }
};
ClipOptionsDialog::ClipOptionsDialog(const ClipOptions& initial,bool fit,int anchor,QWidget* parent):QDialog(parent),d(std::make_unique<Impl>()){
    d->values=initial;d->values.normalize();const ClipOptions v=d->values;setObjectName(QStringLiteral("clipdockAdvancedOptions"));setWindowTitle(QStringLiteral("Параметры клипа"));setModal(true);setMinimumSize(400,450);resize(510,650);
    auto* root=new QVBoxLayout(this);root->setContentsMargins(10,9,10,9);root->setSpacing(7);
    d->preview=new PreviewPane;d->preview->options=v;d->preview->fit=fit;d->preview->anchor=qBound(0,anchor,100);root->addWidget(d->preview);
    d->status=label(QStringLiteral("Предпросмотр только текущего кадра программы OBS, без записи."));d->status->setObjectName(QStringLiteral("clipdockAdvancedPreviewStatus"));root->addWidget(d->status);
    auto* sc=new QScrollArea;sc->setObjectName(QStringLiteral("clipdockAdvancedScroll"));sc->setWidgetResizable(true);sc->setFrameShape(QFrame::NoFrame);sc->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);auto* body=new QWidget;body->setMinimumWidth(0);auto* layout=new QVBoxLayout(body);layout->setSizeConstraint(QLayout::SetMinimumSize);body->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);layout->setContentsMargins(0,0,3,0);layout->setSpacing(7);sc->setWidget(body);root->addWidget(sc,1);
    auto* format=new QGroupBox(QStringLiteral("Видео"));auto* f=new QVBoxLayout(format);f->setSizeConstraint(QLayout::SetMinimumSize);format->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);f->setContentsMargins(8,8,8,8);f->setSpacing(5);
    d->quality=combo("clipdockVerticalQuality");d->quality->addItem(QStringLiteral("1080 × 1920 (Full HD)"),1920);d->quality->addItem(QStringLiteral("720 × 1280 (HD)"),1280);select(d->quality,v.verticalHeight);row(f,QStringLiteral("Вертикальный размер"),d->quality);
    d->fps=combo("clipdockTargetFps");d->fps->addItem(QStringLiteral("Как в записи"),0);d->fps->addItem(QStringLiteral("До 30 FPS"),30);d->fps->addItem(QStringLiteral("До 60 FPS"),60);select(d->fps,v.targetFps);row(f,QStringLiteral("Частота кадров"),d->fps);f->addWidget(label(QStringLiteral("FPS ограничивается частотой исходной записи. Кадры не дорисовываются.")));layout->addWidget(format);
    auto* sound=new QGroupBox(QStringLiteral("Звуковые дорожки"));auto* a=new QVBoxLayout(sound);a->setSizeConstraint(QLayout::SetMinimumSize);sound->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);a->setContentsMargins(8,8,8,8);a->setSpacing(5);
    d->audio=combo("clipdockAudioMode");d->audio->addItem(QStringLiteral("Все дорожки записи"),0);d->audio->addItem(QStringLiteral("Только игра"),1);d->audio->addItem(QStringLiteral("Только микрофон"),2);d->audio->addItem(QStringLiteral("Игра и микрофон"),3);d->audio->addItem(QStringLiteral("Смешать все в одну"),4);select(d->audio,audioId(v.audioMode));row(a,QStringLiteral("Звук в клипе"),d->audio);
    auto* tracks=new QGridLayout;d->gameTrack=spin("clipdockGameTrack",1,6,v.gameTrack);d->micTrack=spin("clipdockMicTrack",1,6,v.micTrack);tracks->addWidget(label(QStringLiteral("Игра, дорожка")),0,0);tracks->addWidget(d->gameTrack,0,1);tracks->addWidget(label(QStringLiteral("Микрофон, дорожка")),1,0);tracks->addWidget(d->micTrack,1,1);tracks->setColumnStretch(0,1);tracks->setColumnStretch(1,1);a->addLayout(tracks);a->addWidget(label(QStringLiteral("Номера соответствуют порядку аудиопотоков в файле повтора, от 1. OBS должен записывать нужные дорожки отдельно.")));    d->normalizeAudio=new QCheckBox(QStringLiteral("Выровнять громкость при экспорте"));d->normalizeAudio->setObjectName(QStringLiteral("clipdockNormalizeAudio"));d->normalizeAudio->setChecked(v.normalizeAudio);a->addWidget(d->normalizeAudio);a->addWidget(label(QStringLiteral("По умолчанию выключено: громкость оригинала сохраняется.")));layout->addWidget(sound);
    auto* composition=new QGroupBox(QStringLiteral("Вертикальная компоновка"));auto* c=new QVBoxLayout(composition);c->setSizeConstraint(QLayout::SetMinimumSize);composition->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);c->setContentsMargins(8,8,8,8);c->setSpacing(6);d->stacked=new QCheckBox(QStringLiteral("Игра + веб-камера (из общего кадра)"));d->stacked->setObjectName(QStringLiteral("clipdockStackedLayout"));d->stacked->setChecked(v.stacked);c->addWidget(d->stacked);c->addWidget(label(QStringLiteral("Режим обрезки или вписывания игры берётся из основных настроек клипа.")));
    d->layoutOptions=new QWidget;d->layoutOptions->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);auto* c2=new QVBoxLayout(d->layoutOptions);c2->setSizeConstraint(QLayout::SetMinimumSize);c2->setContentsMargins(0,0,0,0);c2->setSpacing(6);d->position=combo("clipdockWebcamPosition");d->position->addItem(QStringLiteral("Сверху"),1);d->position->addItem(QStringLiteral("Снизу"),0);select(d->position,v.webcamTop?1:0);row(c2,QStringLiteral("Камера"),d->position);d->cameraHeight=spin("clipdockWebcamHeight",MinCamHeight,MaxCamHeight,v.webcamHeightPercent,QStringLiteral("%"));row(c2,QStringLiteral("Доля высоты камеры"),d->cameraHeight);
    c2->addWidget(label(QStringLiteral("Области выбираются в процентах исходного записанного кадра. Камера уже должна находиться в кадре OBS.")));c2->addWidget(d->game.build(QStringLiteral("Область игры"),"clipdockGameROI",v.gameROI));c2->addWidget(d->cam.build(QStringLiteral("Область веб-камеры"),"clipdockWebcamROI",v.webcamROI));c->addWidget(d->layoutOptions);    layout->addWidget(composition);
    auto* safe=new QGroupBox(QStringLiteral("Безопасная зона"));auto* sg=new QVBoxLayout(safe);sg->setSizeConstraint(QLayout::SetMinimumSize);safe->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);sg->setContentsMargins(8,8,8,8);sg->setSpacing(5);d->safeGuide=new QCheckBox(QStringLiteral("Показать направляющие"));d->safeGuide->setObjectName(QStringLiteral("clipdockSafeGuide"));d->safeGuide->setChecked(v.safeGuide);sg->addWidget(d->safeGuide);sg->addWidget(label(QStringLiteral("Примерные границы для текста и важных объектов. Только предпросмотр; в видео ничего не добавляется.")));d->guideOptions=new QWidget;d->guideOptions->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Minimum);auto* gl=new QVBoxLayout(d->guideOptions);gl->setSizeConstraint(QLayout::SetMinimumSize);gl->setContentsMargins(0,0,0,0);d->safeTop=spin("clipdockSafeTop",0,40,v.safeTop,QStringLiteral("%"));d->safeBottom=spin("clipdockSafeBottom",0,40,v.safeBottom,QStringLiteral("%"));d->safeSide=spin("clipdockSafeSide",0,30,v.safeSide,QStringLiteral("%"));row(gl,QStringLiteral("Отступ сверху"),d->safeTop);row(gl,QStringLiteral("Отступ снизу"),d->safeBottom);row(gl,QStringLiteral("Отступ по бокам"),d->safeSide);sg->addWidget(d->guideOptions);layout->addWidget(safe);layout->addStretch(1);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("Сохранить"));buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("clipdockAdvancedSave"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Отмена"));buttons->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("clipdockAdvancedCancel"));root->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    auto change=[this]{d->update();};for(QComboBox* x:{d->quality,d->fps,d->audio,d->position})connect(x,qOverload<int>(&QComboBox::currentIndexChanged),this,[change](int){change();});for(QSpinBox* x:{d->gameTrack,d->micTrack,d->cameraHeight,d->safeTop,d->safeBottom,d->safeSide})connect(x,qOverload<int>(&QSpinBox::valueChanged),this,[change](int){change();});for(QSpinBox* x:d->game.fields)connect(x,qOverload<int>(&QSpinBox::valueChanged),this,[change](int){change();});for(QSpinBox* x:d->cam.fields)connect(x,qOverload<int>(&QSpinBox::valueChanged),this,[change](int){change();});for(QCheckBox* x:{d->stacked,d->normalizeAudio,d->safeGuide})connect(x,&QCheckBox::toggled,this,[change](bool){change();});d->update();
    d->timer.setInterval(800);d->timer.setTimerType(Qt::CoarseTimer);connect(&d->timer,&QTimer::timeout,this,[this]{auto image=d->capture.takeFrame();if(!image.isNull())setPreviewFrame(image);d->capture.request();});
}
ClipOptionsDialog::~ClipOptionsDialog(){d->timer.stop();d->capture.stop();}
ClipOptions ClipOptionsDialog::options()const{return d->values;}
void ClipOptionsDialog::setPreviewFrame(const QImage& image){if(image.isNull())return;d->preview->image=image;d->preview->update();d->status->setText(QStringLiteral("Живой кадр OBS · локальный предпросмотр, без записи и отправки."));}
void ClipOptionsDialog::showEvent(QShowEvent* e){QDialog::showEvent(e);d->capture.request();d->timer.start();}
void ClipOptionsDialog::hideEvent(QHideEvent* e){d->timer.stop();d->capture.stop();QDialog::hideEvent(e);}