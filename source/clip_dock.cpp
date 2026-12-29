#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/bmem.h>
#include <QApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QTabBar>
#include <QLabel>
#include <QResizeEvent>
#include <QFontMetrics>
#include <QPushButton>
#include <QComboBox>
#include <QAbstractItemView>
#include <QToolButton>
#include <QDialog>
#include <QKeyEvent>
#include <QAbstractSpinBox>
#include <QTextEdit>
#include <QElapsedTimer>
#include <QSet>
#include <algorithm>
#include <windows.h>
#include <QSignalBlocker>
#include <QCheckBox>
#include <QSlider>
#include <QProgressBar>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QFileDialog>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QScrollArea>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSaveFile>
#include <QFileInfo>
#include <QDir>
#include <QTemporaryFile>
#include <QTimer>
#include <QDateTime>
#include <QPointer>
#include <QPainter>
#include <QMessageBox>
#include <QMetaObject>
#include <QQueue>
#include <array>
#include "clip_export.h"
#include "chords.h"
#include "live_preview.h"
#include "clip_options.h"
#include "trim_dialog.h"
#include "cover_tools.h"
#include <QInputDialog>
#include <QRegularExpression>
#include <QHideEvent>
#include <QShowEvent>
#include <QDockWidget>
#include <QScreen>
#include "completion_sound.h"
#include <QImage>
#include <mmsystem.h>
#include <cmath>
OBS_DECLARE_MODULE()
MODULE_EXPORT const char *obs_module_name(void){return "ClipDock";}
MODULE_EXPORT const char *obs_module_description(void){return "ClipDock: local Replay Buffer clips + optional Twitch clips";}
namespace {
constexpr auto DockId="clip-dock-dock";
QString str(const char* x){return x?QString::fromUtf8(x):QString();}
QString configPath(){char* a=obs_module_config_path("clipdock.json");QString p=str(a);bfree(a);return p;}
QString lastReplay(){char* a=obs_frontend_get_last_replay();QString p=str(a);bfree(a);return p;}
QLabel* textLabel(const QString& text,bool wrap=true){auto l=new QLabel(text);l->setWordWrap(wrap);if(wrap){QSizePolicy p(QSizePolicy::Ignored,QSizePolicy::Preferred);p.setHeightForWidth(true);l->setSizePolicy(p);l->setMinimumWidth(0);}return l;}
// Filesystem paths can be arbitrarily long. Do not let a path increase the dock/scroll area's minimum width.
// A single, middle-elided line adapts to real dock width; the full path remains in the tooltip.
class PathLabel final:public QLabel {
 QString full;bool path=false;
 void updateDisplay(){if(path){QString v=fontMetrics().elidedText(full,Qt::ElideMiddle,qMax(10,width()-4));if(text()!=v)QLabel::setText(v);}else if(text()!=full)QLabel::setText(full);}
protected:void resizeEvent(QResizeEvent* e)override{QLabel::resizeEvent(e);updateDisplay();}
public:
 explicit PathLabel(QWidget* parent=nullptr):QLabel(parent){setMinimumWidth(0);setTextInteractionFlags(Qt::TextSelectableByMouse);}
 void setDisplay(QString s,bool isPath){full=s;path=isPath;setToolTip(isPath?full:QString());setWordWrap(!isPath);QSizePolicy p(QSizePolicy::Ignored,QSizePolicy::Preferred);p.setHeightForWidth(!isPath);setSizePolicy(p);setMinimumWidth(0);updateDisplay();updateGeometry();}
 QSize sizeHint()const override{auto v=QLabel::sizeHint();v.setWidth(0);return v;}
 QSize minimumSizeHint()const override{return QSize(0,qMax(fontMetrics().height()+2,QLabel::minimumSizeHint().height()));}
};
QPushButton* button(const QString& text,const char* name=nullptr){auto b=new QPushButton(text);if(name)b->setObjectName(QString::fromLatin1(name));b->setMinimumHeight(31);return b;}
QWidget* scrollTab(QVBoxLayout*& layout){auto body=new QWidget;layout=new QVBoxLayout(body);layout->setContentsMargins(9,9,9,9);layout->setSpacing(7);layout->setSizeConstraint(QLayout::SetMinimumSize);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);scroll->setWidget(body);return scroll;}
void addRow(QVBoxLayout* l,const QString& label,QWidget* input){auto h=new QHBoxLayout;auto t=textLabel(label,true);h->addWidget(t,1);h->addWidget(input,0);l->addLayout(h);}
int comboInt(QComboBox* c,int fallback){bool ok=false;int v=c->currentData().toInt(&ok);return ok?v:fallback;}
void selectData(QComboBox* c,const QVariant& data){int i=c->findData(data);if(i>=0)c->setCurrentIndex(i);}
// OBS applies app-wide styles to popups. Set view + viewport palette and direct styles locally,
 // including inactive/disabled groups; the popup window itself never inherits an ambiguous app palette.
class ThemedCombo final : public QComboBox {
 QString bg,ink,muted,edge,active,accent;
 void paintPopup(){
  if(bg.isEmpty())return;
  auto* v=view();if(!v)return;
  QPalette pal=v->palette();
  for(auto group:{QPalette::Active,QPalette::Inactive,QPalette::Disabled}){
   const bool disabled=group==QPalette::Disabled;
   pal.setColor(group,QPalette::Window,QColor(bg));pal.setColor(group,QPalette::Base,QColor(bg));
   pal.setColor(group,QPalette::AlternateBase,QColor(bg));pal.setColor(group,QPalette::Text,QColor(disabled?muted:ink));
   pal.setColor(group,QPalette::WindowText,QColor(disabled?muted:ink));pal.setColor(group,QPalette::ButtonText,QColor(disabled?muted:ink));
   pal.setColor(group,QPalette::Highlight,QColor(active));pal.setColor(group,QPalette::HighlightedText,QColor(ink));
  }
  v->setPalette(pal);v->viewport()->setPalette(pal);v->viewport()->setAutoFillBackground(true);
  auto popup=v->window();if(popup&&popup!=window()&&QString::fromLatin1(popup->metaObject()->className()).contains("ComboBoxPrivateContainer")){popup->setPalette(pal);popup->setStyleSheet(QStringLiteral("QWidget{background:%1;color:%2;}").arg(bg,ink));}
  v->setStyleSheet(QStringLiteral("QAbstractItemView{background:%1;color:%2;border:1px solid %3;outline:none;padding:2px;selection-background-color:%4;selection-color:%2;} QAbstractItemView::item{background:%1;color:%2;padding:6px;min-height:20px;} QAbstractItemView::item:hover,QAbstractItemView::item:selected,QAbstractItemView::item:focus{background:%4;color:%2;} QAbstractItemView::item:disabled{background:%1;color:%5;} QAbstractItemView:focus{border-color:%6;}").arg(bg,ink,edge,active,muted,accent));
  v->setMouseTracking(true);
 }
public:
 explicit ThemedCombo(QWidget* parent=nullptr):QComboBox(parent){setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);setMinimumHeight(31);}
 void setPopupColors(const QString& b,const QString& i,const QString& m,const QString& e,const QString& a,const QString& ac){bg=b;ink=i;muted=m;edge=e;active=a;accent=ac;int w=0;for(int n=0;n<count();++n)w=qMax(w,fontMetrics().horizontalAdvance(itemText(n)));setMinimumWidth(qMax(88,w+56));paintPopup();}
 void showPopup()override{paintPopup();QComboBox::showPopup();paintPopup();}
};
class CropPreview final:public QWidget{
public:
 bool fit=false;int anchor=50;QColor themeAccent=QColor(89,181,167);QImage frame;ClipOptions options;
 CropPreview(){setObjectName("clipdockCropDiagram");setMinimumHeight(98);setMaximumHeight(184);QSizePolicy sp(QSizePolicy::Expanding,QSizePolicy::Preferred);sp.setHeightForWidth(true);setSizePolicy(sp);}
QSize sizeHint()const override{return QSize(310,heightForWidth(qMax(310,width())));}
 int heightForWidth(int w)const override{return qBound(105,int((w-105)/2.36)+20,184);}
protected:
 void paintEvent(QPaintEvent*)override{
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);QColor bg=palette().color(QPalette::Base),fg=palette().color(QPalette::Text),accent=themeAccent;QRectF area=rect().adjusted(7,7,-7,-7);p.setPen(Qt::NoPen);p.setBrush(bg);p.drawRoundedRect(area,7,7);
  const qreal h=qMax(30.,qMin(area.height()-10.,(area.width()-110.)/(16./9+9./16))),w=h*16/9,y=area.center().y()-h/2;QRectF source(area.left()+7,y,w,h),out(area.right()-h*9/16-7,y,h*9/16,h);
  p.setPen(Qt::NoPen);p.setBrush(QColor(48,65,75));p.drawRoundedRect(source,4,4);
  if(!frame.isNull()){
   const QSizeF fitted=QSizeF(frame.size()).scaled(source.size(),Qt::KeepAspectRatio);QRectF fr(source.center()-QPointF(fitted.width()/2,fitted.height()/2),fitted);p.drawImage(fr,frame);
   if(options.stacked){auto roi=[&](QRectF v,QColor c){QRectF z(fr.x()+v.x()/100*fr.width(),fr.y()+v.y()/100*fr.height(),v.width()/100*fr.width(),v.height()/100*fr.height());p.setBrush(Qt::NoBrush);p.setPen(QPen(c,1.3));p.drawRect(z);};roi(options.gameROI,accent);roi(options.webcamROI,QColor(255,191,103));}else if(!fit){qreal cw=qMin(fr.width(),fr.height()*9/16),ch=qMin(fr.height(),fr.width()*16/9);QRectF cr(fr.x()+(fr.width()-cw)*anchor/100.,fr.y()+(fr.height()-ch)/2,cw,ch);p.setBrush(Qt::NoBrush);p.setPen(QPen(accent,1.8));p.drawRect(cr);}
   const QImage composed=renderPortraitPreview(frame,options,fit,anchor,qBound(120,int(out.width()*2),200));if(!composed.isNull())p.drawImage(out,composed);
  }else{
   p.setPen(QPen(QColor(115,136,145),1));for(int i=1;i<4;i++)p.drawLine(source.left()+i*source.width()/4,source.top(),source.left()+i*source.width()/4,source.bottom());
   if(!fit&&!options.stacked){qreal cw=h*9/16;QRectF cr(source.left()+(source.width()-cw)*anchor/100.,source.top(),cw,h);QColor shade=accent;shade.setAlpha(70);p.setBrush(shade);p.setPen(QPen(accent,2));p.drawRoundedRect(cr,3,3);}
   p.setBrush(QColor(29,55,59));p.setPen(QPen(accent,1.5));p.drawRoundedRect(out,4,4);
   if(options.stacked){qreal cam=out.height()*options.webcamHeightPercent/100.;QRectF c=options.webcamTop?QRectF(out.x(),out.y(),out.width(),cam):QRectF(out.x(),out.bottom()-cam,out.width(),cam);p.fillRect(c.adjusted(2,2,-2,-2),QColor(126,103,63));p.setPen(QPen(accent,1));p.drawLine(out.left(),options.webcamTop?c.bottom():c.top(),out.right(),options.webcamTop?c.bottom():c.top());}
   else if(fit){QRectF f(out.left()+2,out.center().y()-(out.width()-4)*9/32,out.width()-4,(out.width()-4)*9/16);p.setBrush(QColor(85,150,150));p.drawRoundedRect(f,2,2);}else{p.setBrush(QColor(68,118,121));p.drawRoundedRect(out.adjusted(3,3,-3,-3),3,3);}
  }
  p.setPen(QPen(accent,1.4));p.setBrush(Qt::NoBrush);p.drawRoundedRect(out,3,3);p.setPen(fg);p.drawText(QRectF(source.right()+4,area.top()+10,qMax(0.,out.left()-source.right()-8),area.height()-20),Qt::AlignCenter|Qt::TextWordWrap,QStringLiteral("9:16\n%1×%2").arg(options.verticalHeight==1280?720:1080).arg(options.verticalHeight));
 }
};
// Single dialog records only focused key presses, never system-wide raw input. A user must confirm.
class ChordCaptureDialog final: public QDialog {
 ChordEngine::Chord candidate;QSet<int> held;QLabel* preview=nullptr;QPushButton* confirm=nullptr;bool overflow=false;
 void refresh(){const auto key=ChordEngine::canonical(candidate);const bool valid=!overflow&&ChordEngine::valid(key)&&!key.empty();preview->setText(overflow?QStringLiteral("Не более трёх клавиш одновременно"):valid?ChordEngine::text(key):QStringLiteral("Нажмите комбинацию клавиш"));confirm->setEnabled(valid);}
protected:
 bool event(QEvent* e)override{if(e->type()==QEvent::ShortcutOverride){e->accept();return true;}if(e->type()==QEvent::KeyPress){keyPressEvent(static_cast<QKeyEvent*>(e));return true;}if(e->type()==QEvent::KeyRelease){keyReleaseEvent(static_cast<QKeyEvent*>(e));return true;}if(e->type()==QEvent::WindowDeactivate)held.clear();return QDialog::event(e);}
 void keyPressEvent(QKeyEvent* e)override{if(e->isAutoRepeat()){e->accept();return;}if(e->key()==Qt::Key_Escape){reject();return;}const int k=ChordEngine::keyFromEvent(*e);if(k<=0){e->accept();return;}if(held.isEmpty()){candidate.clear();overflow=false;}held.insert(k);candidate.push_back(k);for(int m:ChordEngine::modifiersFromEvent(*e))candidate.push_back(m);candidate=ChordEngine::canonical(candidate);if(candidate.size()>3)overflow=true;refresh();e->accept();}
 void keyReleaseEvent(QKeyEvent* e)override{if(!e->isAutoRepeat()){const int k=ChordEngine::keyFromEvent(*e);held.remove(k);}e->accept();}
public:
 explicit ChordCaptureDialog(QWidget* parent):QDialog(parent){setObjectName("clipdockChordCapture");setWindowTitle(QStringLiteral("Назначить комбинацию"));setModal(true);setMinimumWidth(300);setFocusPolicy(Qt::StrongFocus);auto l=new QVBoxLayout(this);l->addWidget(textLabel(QStringLiteral("Удерживайте от одной до трёх клавиш одновременно, например F1 + 1. Затем подтвердите. Esc отменяет.")));preview=textLabel(QStringLiteral("Нажмите комбинацию клавиш"));preview->setObjectName("clipdockChordPreview");preview->setAlignment(Qt::AlignCenter);preview->setMinimumHeight(36);l->addWidget(preview);auto row=new QHBoxLayout;confirm=button(QStringLiteral("Сохранить"),"clipdockChordConfirm");auto cancel=button(QStringLiteral("Отмена"),"clipdockChordCancel");confirm->setEnabled(false);confirm->setFocusPolicy(Qt::NoFocus);cancel->setFocusPolicy(Qt::NoFocus);row->addWidget(confirm);row->addWidget(cancel);l->addLayout(row);connect(confirm,&QPushButton::clicked,this,&QDialog::accept);connect(cancel,&QPushButton::clicked,this,&QDialog::reject);setFocus(Qt::OtherFocusReason);}
 ChordEngine::Chord selected()const{return ChordEngine::canonical(candidate);}
};
class ClipDock;
struct HotkeyCtx{QPointer<ClipDock> dock;int action=0;};
class ClipDock final:public QWidget{
public:
 explicit ClipDock(QWidget* parent=nullptr):QWidget(parent),exporter(this){
  setObjectName(QStringLiteral("clipdockPanel"));setMinimumWidth(276);loadConfig();buildUi();applyTheme();activationClock.start();
  exporter.progress=[this](int value,QString s){progressBar->setValue(value);jobStatus->setText(s);};
  exporter.finished=[this](const ClipResult& r){exportFinished(r);};
  mediaTools.progress=[this](const QString& msg){if(!shutting)jobStatus->setText(msg);};
  mediaTools.finished=[this](const CoverResult& result){if(shutting)return;if(result.ok){jobStatus->setText(QStringLiteral("Готово: %1").arg(QFileInfo(result.output).fileName()));notifyTone(true);}else{jobStatus->setText(result.error);recordError(result.error,QStringLiteral("Обложка"));notifyTone(false);}refreshBuffer();};
  registerHotkeys();refreshNativeChordCache();refreshChordUi();refreshBuffer();renderHistory();chordTimer.setInterval(32);chordTimer.setTimerType(Qt::CoarseTimer);connect(&chordTimer,&QTimer::timeout,this,[this]{pollChords();});updateChordTimer();statusTimer.setInterval(1000);connect(&statusTimer,&QTimer::timeout,this,[this]{refreshBuffer();updateLivePreview();});statusTimer.start();
 }
 ~ClipDock()override{shutdown();}
protected:
 void hideEvent(QHideEvent* e)override{stopLivePreview();QWidget::hideEvent(e);}
 void showEvent(QShowEvent* e)override{QWidget::showEvent(e);if(tabs)scheduleFloatingFit();}
 bool event(QEvent* e)override{bool result=QWidget::event(e);if(e->type()==QEvent::ParentChange&&tabs)scheduleFloatingFit();return result;}

public:
 void shutdown(){if(shutting)return;shutting=true;statusTimer.stop();chordTimer.stop();anchorSaveTimer.stop();livePreview.stop();mediaTools.finished={};mediaTools.progress={};mediaTools.cancel();saveConfig();for(auto id:hotkeys)if(id!=OBS_INVALID_HOTKEY_ID)obs_hotkey_unregister(id);hotkeys.fill(OBS_INVALID_HOTKEY_ID);exporter.finished={};exporter.progress={};exporter.cancel();pending.active=false;queue.clear();}
 void action(int a,bool custom=false){if(shutting||a<0||a>=4||bindingCaptureActive||activationClock.elapsed()<captureSuppressUntil)return;const qint64 now=activationClock.elapsed();if(lastActionSource[a]!=custom&&now-lastActionAt[a]<110)return;lastActionAt[a]=now;lastActionSource[a]=custom;if(a==3){requestLocal(1,twitchDuration);return;}requestLocal(a);}
 void frontend(obs_frontend_event event){if(event==OBS_FRONTEND_EVENT_REPLAY_BUFFER_SAVED){handleReplay();}else if(event==OBS_FRONTEND_EVENT_REPLAY_BUFFER_STOPPED){bufferClock.invalidate();bufferStartKnown=false;lastBufferActive=false;lastConfirmedReplay=0.;if(pending.active){pending.active=false;jobStatus->setText(QStringLiteral("Буфер остановлен до сохранения клипа."));}refreshBuffer();}else if(event==OBS_FRONTEND_EVENT_REPLAY_BUFFER_STARTED){bufferClock.start();bufferStartKnown=true;lastBufferActive=true;lastConfirmedReplay=0.;refreshBuffer();}else if(event==OBS_FRONTEND_EVENT_PROFILE_CHANGED||event==OBS_FRONTEND_EVENT_FINISHED_LOADING)refreshBuffer();else if(event==OBS_FRONTEND_EVENT_EXIT)shutdown();}
 void persist(){if(!shutting)saveConfig();}
private:
 QPointer<QDockWidget> observedDock;QMetaObject::Connection dockTopLevelConnection;quint64 fitGeneration=0;int expandedHeightBeforeCollapse=0;
 QDockWidget* ownDock()const{for(QWidget* w=parentWidget();w;w=w->parentWidget())if(auto* dock=qobject_cast<QDockWidget*>(w))return dock;return nullptr;}
 void observeDock(){QDockWidget* dock=ownDock();if(observedDock==dock)return;if(dockTopLevelConnection)QObject::disconnect(dockTopLevelConnection);observedDock=dock;if(dock)dockTopLevelConnection=connect(dock,&QDockWidget::topLevelChanged,this,[this](bool floating){if(floating)scheduleFloatingFit();else ++fitGeneration;});}
 void scheduleFloatingFit(int restoreHeight=0){
  if(shutting||!tabs)return;quint64 ticket=++fitGeneration;QTimer::singleShot(0,this,[this,ticket,restoreHeight]{if(shutting||ticket!=fitGeneration)return;observeDock();fitFloatingNow(restoreHeight);});
 }
 void fitFloatingNow(int restoreHeight){
  QDockWidget* dock=observedDock;if(!dock||!dock->isFloating()||!dock->isWindow()||!dock->isVisible()||dock->isMaximized()||dock->isMinimized()||!isVisible())return;
  auto* page=qobject_cast<QScrollArea*>(tabs->currentWidget());if(!page||!page->widget()||!page->widget()->layout())return;
  auto* body=page->widget();auto* layout=body->layout();layout->invalidate();layout->activate();const int w=qMax(100,page->viewport()->width());
  const int hfw=layout->hasHeightForWidth()?layout->heightForWidth(w):-1;const int natural=qMax(layout->minimumSize().height(),hfw>=0?hfw:layout->sizeHint().height());const int chrome=qMax(0,dock->height()-page->viewport()->height());
  QScreen* screen=dock->screen();if(!screen)return;const QRect bounds=screen->availableGeometry();const int nonclient=qMax(0,dock->frameGeometry().height()-dock->height());const int ceiling=qMax(180,bounds.height()-nonclient-12);const int floor=qMin(ceiling,qMax(180,dock->minimumHeight()));
  const int target=qBound(floor,restoreHeight>0?restoreHeight:natural+chrome+3,ceiling);
  if(qAbs(target-dock->height())>3)dock->resize(dock->width(),target);
  // Only own floating window, keep top-left unless new height would leave this screen.
  const QRect frame=dock->frameGeometry();int y=frame.top();if(frame.bottom()>bounds.bottom())y-=frame.bottom()-bounds.bottom();if(y<bounds.top())y=bounds.top();if(y!=frame.top())dock->move(dock->pos()+QPoint(0,y-frame.top()));
 }
 struct Pending {bool active=false;int mode=0,seconds=60,anchor=50;bool fit=false,extra=false;QString folder;quint64 ticket=0;ClipJob options;bool waitingTail=false;qint64 captureAt=0;};Pending pending;
 ClipExporter exporter;LivePreview livePreview;CoverTools mediaTools;ClipOptions advanced;ClipEncodeMode encoderMode=ClipEncodeMode::Auto;QString streamTitle;int postRoll=0;int completionSoundStyle=0;bool liveRunning=false;int liveEmptyTicks=0;QJsonArray profiles,errorHistory;ClipTools currentTools;QQueue<ClipJob> queue;ClipJob activeJob,lastFailed;bool haveFailed=false,shutting=false;QString folder,ffmpegPath,theme=QStringLiteral("graphite"),crop=QStringLiteral("center");int localDuration=60,twitchDuration=60,anchor=50;bool extraPortrait=false,historyExpanded=true;QJsonArray history;QJsonObject keys;QTimer statusTimer,anchorSaveTimer,chordTimer;ChordEngine chords;std::array<QPushButton*,4> chordButtons{};std::array<QPushButton*,4> chordClearButtons{};std::vector<ChordEngine::Chord> nativeChords;QLabel* chordStatus=nullptr;QElapsedTimer activationClock,bufferClock;bool lastBufferActive=false,bufferStartKnown=false;double lastConfirmedReplay=0.;std::array<qint64,4> lastActionAt{-10000,-10000,-10000,-10000};std::array<bool,4> lastActionSource{};bool bindingCaptureActive=false;qint64 captureSuppressUntil=-1;quint64 sequence=0;QString lastReplayHandled;
 std::array<obs_hotkey_id,4> hotkeys{OBS_INVALID_HOTKEY_ID,OBS_INVALID_HOTKEY_ID,OBS_INVALID_HOTKEY_ID,OBS_INVALID_HOTKEY_ID};std::array<HotkeyCtx,4> hkCtx;
 QTabWidget* tabs=nullptr;QLabel *bufferStatus=nullptr,*bufferDetail=nullptr,*bufferEstimate=nullptr,*livePreviewStatus=nullptr,*jobStatus=nullptr,*vkBufferLabel=nullptr,*twitchBufferLabel=nullptr,*vkJobLabel=nullptr,*twitchJobLabel=nullptr,*vkLastLabel=nullptr,*vkBindLabel=nullptr,*twitchLastLabel=nullptr,*twitchBindLabel=nullptr,*portraitLabel=nullptr,*anchorValue=nullptr;PathLabel *folderLabel=nullptr,*vkFolderLabel=nullptr,*twitchFolderLabel=nullptr,*ffmpegLabel=nullptr;QComboBox *localSeconds=nullptr,*vkSeconds=nullptr,*onlineSeconds=nullptr,*cropBox=nullptr,*themeBox=nullptr,*postRollBox=nullptr,*encoderBox=nullptr,*profileBox=nullptr,*historyFilter=nullptr;QSlider* anchorSlider=nullptr;QCheckBox* extraBox=nullptr;CropPreview* previewDiagram=nullptr;QProgressBar* progressBar=nullptr,*bufferFill=nullptr;QListWidget* historyList=nullptr;QWidget* historyBody=nullptr,*ffmpegDiagnostic=nullptr;QToolButton* historyToggle=nullptr;QPushButton* anchorReset=nullptr,*livePreviewButton=nullptr,*historyFavorite=nullptr,*historyBatch=nullptr,*trimButton=nullptr,*verticalCopyButton=nullptr,*coverButton=nullptr,*profileSaveButton=nullptr,*errorLogButton=nullptr;QComboBox* soundBox=nullptr;QPushButton* soundPreview=nullptr;QLineEdit* historySearch=nullptr,*streamTitleEdit=nullptr;QPushButton *vkButton=nullptr,*vkSaveButton=nullptr,*vkFolderButton=nullptr,*vkLastButton=nullptr,*twitchFolderButton=nullptr,*twitchLastButton=nullptr,*twButton=nullptr,*bothButton=nullptr,*startButton=nullptr,*cancelButton=nullptr,*retryButton=nullptr,*folderButton=nullptr,*previewButton=nullptr,*discoverButton=nullptr,*onlineButton=nullptr,*openTwitchButton=nullptr;
 void loadConfig(){QFile file(configPath());if(!file.open(QIODevice::ReadOnly)||file.size()>512*1024)return;auto o=QJsonDocument::fromJson(file.readAll()).object();folder=o.value("folder").toString();ffmpegPath=o.value("ffmpeg").toString();auto t=o.value("theme").toString();if(t=="graphite"||t=="blue"||t=="light"||t=="copper"||t=="amethyst"||t=="neon")theme=t;auto c=o.value("crop").toString();if(c=="center"||c=="fit")crop=c;int d=o.value("localDuration").toInt(60);if(ClipExporter::durationAllowed(d))localDuration=d;d=o.value("twitchDuration").toInt(o.value("onlineDuration").toInt(60));if(d==15||d==30||d==45||d==60)twitchDuration=d;anchor=qBound(0,o.value("anchor").toInt(50),100);extraPortrait=o.value("extraPortrait").toBool();historyExpanded=o.value("historyExpanded").toBool(true);history=o.value("history").toArray();while(history.size()>40)history.removeLast();advanced=ClipOptions::fromJson(o.value("advanced").toObject());int enc=o.value("encoderMode").toInt(0);if(enc>=0&&enc<=2)encoderMode=ClipEncodeMode(enc);int tail=o.value("postRoll").toInt(0);if(tail==0||tail==3||tail==5||tail==10)postRoll=tail;streamTitle=o.value("streamTitle").toString().left(150);completionSoundStyle=qBound(0,o.value("completionSoundStyle").toInt(o.value("completionSound").toBool(false)?1:0),3);profiles=o.value("profiles").toArray();while(profiles.size()>24)profiles.removeLast();errorHistory=o.value("errorHistory").toArray();while(errorHistory.size()>30)errorHistory.removeLast();loadRetry(o.value("retryJob").toObject());keys=o.value("hotkeys").toObject();auto saved=o.value("chords").toObject();for(int i=0;i<4;i++){auto c=ChordEngine::fromJson(saved.value(QString::number(i)));if(!c.empty())chords.assign(i,c);}}
 void saveConfig(){QJsonObject o{{"folder",folder},{"ffmpeg",ffmpegPath},{"theme",theme},{"crop",crop},{"localDuration",localDuration},{"twitchDuration",twitchDuration},{"anchor",anchor},{"extraPortrait",extraPortrait},{"historyExpanded",historyExpanded},{"history",history},{"advanced",advanced.toJson()},{"encoderMode",int(encoderMode)},{"postRoll",postRoll},{"streamTitle",streamTitle},{"completionSound",completionSoundStyle>0},{"completionSoundStyle",completionSoundStyle},{"profiles",profiles},{"errorHistory",errorHistory},{"retryJob",haveFailed?serializeRetry(lastFailed):QJsonObject{}}};for(int i=0;i<4;i++)if(hotkeys[i]!=OBS_INVALID_HOTKEY_ID){obs_data_array_t* arr=obs_hotkey_save(hotkeys[i]);obs_data_t* d=obs_data_create();obs_data_set_array(d,"bindings",arr);auto key=QJsonDocument::fromJson(QByteArray(obs_data_get_json(d))).object().value("bindings");keys[QString::number(i)]=key;obs_data_release(d);obs_data_array_release(arr);}o["hotkeys"]=keys;QJsonObject chordData;for(int i=0;i<4;++i)chordData.insert(QString::number(i),ChordEngine::toJson(chords.binding(i)));o["chords"]=chordData;refreshNativeChordCache();const QString p=configPath();QDir().mkpath(QFileInfo(p).absolutePath());QSaveFile f(p);if(f.open(QIODevice::WriteOnly)){f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));f.commit();}}
 static void hotkey(void* data,obs_hotkey_id,obs_hotkey_t*,bool pressed){auto* h=static_cast<HotkeyCtx*>(data);if(!pressed||!h||h->dock.isNull())return;auto dock=h->dock;int a=h->action;QMetaObject::invokeMethod(dock.data(),[dock,a]{if(dock)dock->action(a);},Qt::QueuedConnection);}
 void refreshNativeChordCache(){
  nativeChords.clear();
  for(int i=0;i<4;i++)for(auto v:keys.value(QString::number(i)).toArray()){
   auto o=v.toObject();const QString n=o.value("key").toString();if(n.isEmpty())continue;
   ChordEngine::Chord c;int k=obs_key_to_virtual_key(obs_key_from_name(n.toUtf8().constData()));if(k>0)c.push_back(k);
   if(o.value("shift").toBool())c.push_back(VK_SHIFT);if(o.value("control").toBool())c.push_back(VK_CONTROL);if(o.value("alt").toBool())c.push_back(VK_MENU);if(o.value("command").toBool())c.push_back(VK_LWIN);
   c=ChordEngine::canonical(c);if(!c.empty())nativeChords.push_back(c);
  }
 }
 bool conflictsNative(const ChordEngine::Chord& c)const{for(const auto& n:nativeChords)if(ChordEngine::conflicts(c,n))return true;return false;}
 void refreshChordUi(){for(int i=0;i<4;i++)if(chordButtons[i]){auto c=chords.binding(i);chordButtons[i]->setText(c.empty()?QStringLiteral("Назначить"):ChordEngine::text(c));chordButtons[i]->setToolTip(c.empty()?QStringLiteral("Нажать и записать сочетание"):ChordEngine::text(c));chordClearButtons[i]->setEnabled(!c.empty());}if(twitchBindLabel){auto c=chords.binding(3);twitchBindLabel->setText(c.empty()?QStringLiteral("Бинд ClipDock: не назначен"):ChordEngine::text(c));}if(vkBindLabel){auto c=chords.binding(0);vkBindLabel->setText(c.empty()?QStringLiteral("Бинд ClipDock: не назначен"):ChordEngine::text(c));}}
 void updateChordTimer(){bool have=false;for(int i=0;i<4;++i)have=have||!chords.binding(i).empty();if(have&&!chordTimer.isActive())chordTimer.start();if(!have)chordTimer.stop();}
 void pollChords(){
  QWidget* f=QApplication::focusWidget();bool typing=f&&isAncestorOf(f)&&(qobject_cast<QLineEdit*>(f)||qobject_cast<QTextEdit*>(f)||qobject_cast<QAbstractSpinBox*>(f));
  bool suppressed=shutting||bindingCaptureActive||typing||QApplication::activeModalWidget()!=nullptr||activationClock.elapsed()<captureSuppressUntil;
  for(int a:chords.poll(suppressed)){if(conflictsNative(chords.binding(a))){chordStatus->setText(QStringLiteral("Конфликт с горячей клавишей OBS. Измените один из биндов."));continue;}action(a,true);}
 }
 void captureChord(int a){
  // Save current native hotkeys before conflict comparison, so assigning a subset also fails.
  saveConfig();bindingCaptureActive=true;ChordCaptureDialog dialog(this);int result=dialog.exec();bindingCaptureActive=false;captureSuppressUntil=activationClock.elapsed()+250;
  if(result!=QDialog::Accepted)return;auto c=dialog.selected();
  if(conflictsNative(c)){chordStatus->setText(QStringLiteral("Конфликт с биндами ClipDock в OBS. Удалите старый бинд или выберите другое сочетание."));return;}
  if(!chords.assign(a,c)){chordStatus->setText(QStringLiteral("Сочетание занято или пересекается с другим биндом."));return;}
  chordStatus->setText(QStringLiteral("Сочетание сохранено."));refreshChordUi();updateChordTimer();saveConfig();
 }
 void clearChord(int a){chords.assign(a,{});refreshChordUi();updateChordTimer();saveConfig();chordStatus->setText(QStringLiteral("Сочетание удалено."));}
 void registerHotkeys(){const char* names[]={"clipdock.vk","clipdock.twitch","clipdock.both","clipdock.online"};const char* labels[]={"ClipDock: VK 9:16 (локально)","ClipDock: Twitch оригинал (локально)","ClipDock: оба локальных клипа","ClipDock: Twitch · локальный пресет"};for(int i=0;i<4;++i){hkCtx[i]={this,i};hotkeys[i]=obs_hotkey_register_frontend(names[i],labels[i],hotkey,&hkCtx[i]);if(keys.contains(QString::number(i))){QJsonObject o{{"bindings",keys.value(QString::number(i))}};auto json=QJsonDocument(o).toJson(QJsonDocument::Compact);obs_data_t* d=obs_data_create_from_json(json.constData());if(d){auto arr=obs_data_get_array(d,"bindings");if(arr){obs_hotkey_load(hotkeys[i],arr);obs_data_array_release(arr);}obs_data_release(d);}}}}
 ClipJob jobDefaults()const{ClipJob j;j.encoderMode=encoderMode;j.portrait=true;advanced.apply(j);j.fit=crop=="fit";j.anchor=anchor;j.streamTitle=streamTitleEdit?streamTitleEdit->text().trimmed():streamTitle;return j;}
 void stopLivePreview(){
  if(liveRunning){livePreview.stop();liveRunning=false;}
  if(previewDiagram&&!previewDiagram->frame.isNull()){previewDiagram->frame=QImage();previewDiagram->update();}
 }
 void updateLivePreview(){
  if(!livePreviewButton||!previewDiagram||!livePreviewStatus||!tabs)return;
  bool active=!shutting&&livePreviewButton->isChecked()&&isVisible()&&tabs->currentIndex()==1&&QApplication::activeModalWidget()==nullptr;
  if(!active){stopLivePreview();livePreviewStatus->setText(QStringLiteral("Схема кадрирования · живой кадр выключен"));return;}
  if(!liveRunning){liveRunning=true;liveEmptyTicks=0;}
  QImage img=livePreview.takeFrame();if(!img.isNull()){previewDiagram->frame=img;previewDiagram->update();liveEmptyTicks=0;livePreviewStatus->setText(QStringLiteral("Кадр OBS · локальный предпросмотр"));}else if(++liveEmptyTicks>=4){if(!previewDiagram->frame.isNull()){previewDiagram->frame=QImage();previewDiagram->update();}livePreviewStatus->setText(QStringLiteral("Кадр пока недоступен · показана схема"));}else if(previewDiagram->frame.isNull())livePreviewStatus->setText(QStringLiteral("Получение кадра OBS…"));
  livePreview.request();
 }
 void notifyTone(bool ok){
  if(completionSoundStyle<=0||completionSoundStyle>3||shutting)return;
  static const std::array<QByteArray,3> good={makeCompletionWave(1,true),makeCompletionWave(2,true),makeCompletionWave(3,true)},bad={makeCompletionWave(1,false),makeCompletionWave(2,false),makeCompletionWave(3,false)};
  const auto& data=(ok?good:bad).at(completionSoundStyle-1);const BOOL played=PlaySoundW(reinterpret_cast<LPCWSTR>(data.constData()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
  blog(LOG_INFO,"CLIPDOCK SOUND style=%d result=%s played=%d",completionSoundStyle,ok?"success":"failure",int(played!=0));
 }
 void recordError(QString reason,const QString& stage){
  reason=reason.simplified();if(reason.isEmpty()||reason.contains(QStringLiteral("отмен"),Qt::CaseInsensitive))return;
  reason.replace(QRegularExpression(QStringLiteral("(?i)https?://\\S+")),QStringLiteral("[URL скрыт]"));
  reason.replace(QRegularExpression(QStringLiteral("(?i)(token|secret|authorization)\\s*[:=]\\s*\\S+")),QStringLiteral("[данные скрыты]"));
  errorHistory.prepend(QJsonObject{{"time",QDateTime::currentDateTime().toString(Qt::ISODate)},{"stage",stage.left(60)},{"reason",reason.left(250)}});while(errorHistory.size()>30)errorHistory.removeLast();if(errorLogButton)errorLogButton->setText(QStringLiteral("Журнал экспорта (%1)").arg(errorHistory.size()));saveConfig();
 }
 void showErrorLog(){
  QDialog d(this);d.setWindowTitle(QStringLiteral("Журнал экспорта ClipDock"));d.setObjectName("clipdockErrorDialog");d.resize(420,380);auto l=new QVBoxLayout(&d);l->addWidget(textLabel(QStringLiteral("До 30 последних ошибок, только локально. Исходные файлы и токены не отображаются.")));
  auto list=new QListWidget;list->setObjectName("clipdockErrorHistory");for(auto v:errorHistory){auto j=v.toObject();list->addItem(QStringLiteral("%1 · %2\n%3").arg(j.value("time").toString(),j.value("stage").toString(),j.value("reason").toString()));}if(errorHistory.isEmpty())list->addItem(QStringLiteral("Ошибок нет"));list->setWordWrap(true);l->addWidget(list,1);auto close=button(QStringLiteral("Закрыть"));l->addWidget(close);connect(close,&QPushButton::clicked,&d,&QDialog::accept);d.exec();
 }
 QJsonObject serializeRetry(const ClipJob& j)const{
  ClipOptions o;o.audioMode=j.audioMode;o.gameTrack=j.gameTrack;o.micTrack=j.micTrack;o.stacked=j.stacked;o.webcamTop=j.webcamTop;o.gameROI=j.gameROI;o.webcamROI=j.webcamROI;o.webcamHeightPercent=j.webcamHeightPercent;o.verticalHeight=j.verticalHeight;o.targetFps=j.targetFps;o.normalizeAudio=j.normalizeAudio;
  return {{"input",j.input},{"inputBytes",double(QFileInfo(j.input).size())},{"folder",j.folder},{"prefix",j.prefix},{"seconds",j.seconds},{"portrait",j.portrait},{"fit",j.fit},{"anchor",j.anchor},{"encoder",int(j.encoderMode)},{"trimStart",j.trimStartSec},{"trimEnd",j.trimEndSec},{"title",j.streamTitle},{"advanced",o.toJson()}};
 }
 void loadRetry(const QJsonObject& o){
  if(o.isEmpty())return;QString input=o.value("input").toString(),dst=o.value("folder").toString(),prefix=o.value("prefix").toString();
  QFileInfo in(input),fo(dst);if(!in.isFile()||!fo.isDir()||in.canonicalFilePath()!=input||fo.canonicalFilePath()!=dst||in.size()!=qint64(o.value("inputBytes").toDouble())||!(prefix.startsWith("VK_")||prefix.startsWith("Twitch_")))return;
  ClipJob j;j.input=input;j.folder=dst;j.prefix=prefix;j.seconds=o.value("seconds").toInt(60);if(!ClipExporter::durationAllowed(j.seconds))return;j.portrait=o.value("portrait").toBool();j.fit=o.value("fit").toBool();j.anchor=qBound(0,o.value("anchor").toInt(50),100);int enc=o.value("encoder").toInt(0);if(enc>=0&&enc<=2)j.encoderMode=ClipEncodeMode(enc);j.trimStartSec=o.value("trimStart").toDouble(-1);j.trimEndSec=o.value("trimEnd").toDouble(-1);j.streamTitle=o.value("title").toString().left(150);ClipOptions::fromJson(o.value("advanced").toObject()).apply(j);lastFailed=j;haveFailed=true;
 }
 void refreshProfiles(){
  if(!profileBox)return;QSignalBlocker block(profileBox);profileBox->clear();profileBox->addItem(QStringLiteral("Без профиля"),-1);for(int i=0;i<profiles.size();++i){auto item=profiles.at(i).toObject();QString name=item.value("name").toString().left(24);if(!name.isEmpty())profileBox->addItem(name,i);}profileBox->setMinimumWidth(115);profileBox->setMaximumWidth(205);
 }
 void saveProfile(){
  bool ok=false;QString name=QInputDialog::getText(this,QStringLiteral("Сохранить профиль"),QStringLiteral("Название игры / сцены"),QLineEdit::Normal,QString(),&ok).trimmed().left(24);if(!ok||name.isEmpty())return;int replace=-1;for(int i=0;i<profiles.size();++i)if(profiles.at(i).toObject().value("name").toString().compare(name,Qt::CaseInsensitive)==0){replace=i;break;}
  if(replace<0&&profiles.size()>=24){jobStatus->setText(QStringLiteral("Сохранено максимум 24 профиля. Используйте существующее название для замены."));return;}
  QJsonObject o{{"name",name},{"advanced",advanced.toJson()},{"crop",crop},{"anchor",anchor}};if(replace>=0){if(QMessageBox::question(this,QStringLiteral("ClipDock"),QStringLiteral("Заменить профиль с этим названием?"))!=QMessageBox::Yes)return;profiles.replace(replace,o);}else{profiles.append(o);replace=profiles.size()-1;}refreshProfiles();{QSignalBlocker block(profileBox);selectData(profileBox,replace);}saveConfig();jobStatus->setText(QStringLiteral("Профиль сохранён."));
 }
 void selectProfile(){
  int i=comboInt(profileBox,-1);if(i<0||i>=profiles.size())return;auto o=profiles.at(i).toObject();advanced=ClipOptions::fromJson(o.value("advanced").toObject());crop=o.value("crop").toString()=="fit"?"fit":"center";anchor=qBound(0,o.value("anchor").toInt(50),100);{QSignalBlocker b1(cropBox),b2(anchorSlider);selectData(cropBox,crop);anchorSlider->setValue(anchor);}
  anchorSlider->setEnabled(crop!="fit");anchorValue->setEnabled(crop!="fit");anchorValue->setText(QString::number(anchor)+"%");previewDiagram->fit=crop=="fit";previewDiagram->anchor=anchor;previewDiagram->options=advanced;previewDiagram->update();saveConfig();jobStatus->setText(QStringLiteral("Профиль применён."));
 }
 int historyIndex(const QString& path)const{for(int i=0;i<history.size();i++)if(history.at(i).toObject().value("path").toString()==path)return i;return -1;}
 QString selectedHistoryRaw()const{return historyList&&historyList->currentItem()?historyList->currentItem()->data(Qt::UserRole).toString():QString();}
 QString ownedHistoryPath(const QString& raw,QJsonObject* entry=nullptr)const{
  int i=historyIndex(raw);if(i<0)return {};auto e=history.at(i).toObject();QFileInfo info(raw);QString canon=info.canonicalFilePath();if(canon.isEmpty()||!info.isFile()||info.suffix().compare("mp4",Qt::CaseInsensitive)!=0||info.size()!=qint64(e.value("bytes").toDouble()))return {};
  QString stem=info.fileName(),dir=info.dir().dirName();if(!(stem.startsWith("VK_",Qt::CaseInsensitive)||stem.startsWith("Twitch_",Qt::CaseInsensitive))||!(dir.compare("VK",Qt::CaseInsensitive)==0||dir.compare("Twitch",Qt::CaseInsensitive)==0))return {};
  if(entry)*entry=e;return canon;
 }
 void refreshHistoryActions(){
  if(!historyList||!previewButton)return;QString raw=selectedHistoryRaw();QJsonObject e;bool selected=!ownedHistoryPath(raw,&e).isEmpty(),idle=!mediaTools.busy();bool horizontal=selected&&e.value("width").toInt()>e.value("height").toInt();
  previewButton->setEnabled(selected);trimButton->setEnabled(selected&&idle);verticalCopyButton->setEnabled(horizontal&&idle);coverButton->setEnabled(selected&&idle&&!exporter.busy()&&queue.isEmpty()&&!pending.active);historyFavorite->setEnabled(!raw.isEmpty()&&historyIndex(raw)>=0);historyFavorite->setText(e.value("favorite").toBool()?QStringLiteral("★ Убрать"):QStringLiteral("☆ Избранное"));historyBatch->setEnabled(idle&&!historyList->selectedItems().isEmpty());
 }
 void toggleFavorite(){QString raw=selectedHistoryRaw();int i=historyIndex(raw);if(i<0)return;QJsonObject e=history.at(i).toObject();e["favorite"]=!e.value("favorite").toBool();history.replace(i,e);saveConfig();renderHistory();}
 bool ensureTools(){refreshTools();if(currentTools.valid())return true;QString error=QStringLiteral("Экспорт MP4 недоступен. Откройте настройки → диагностика.");jobStatus->setText(error);recordError(error,QStringLiteral("FFmpeg"));tabs->setCurrentIndex(3);return false;}
 bool historyJobAvailable(){if(mediaTools.busy()||queue.size()>=8){jobStatus->setText(QStringLiteral("Дождитесь завершения текущего задания."));return false;}return ensureTools();}
 void trimSelected(){
  if(!historyJobAvailable())return;QJsonObject e;QString path=ownedHistoryPath(selectedHistoryRaw(),&e);if(path.isEmpty()){jobStatus->setText(QStringLiteral("Исходный клип недоступен или изменён."));return;}
  stopLivePreview();double a=0,b=0;if(!chooseTrim(this,path,currentTools,a,b)){updateLivePreview();return;}updateLivePreview();
  ClipJob j;j.input=path;j.folder=QFileInfo(path).dir().canonicalPath();j.prefix=QFileInfo(path).fileName().startsWith("VK_")?QStringLiteral("VK_9x16_trim"):QStringLiteral("Twitch_trim");j.encoderMode=encoderMode;j.trimStartSec=a;j.trimEndSec=b;j.streamTitle=e.value("title").toString();queue.enqueue(j);startNext();refreshBuffer();
 }
 void enqueueVertical(bool batch){
  if(!historyJobAvailable())return;QList<QListWidgetItem*> items=batch?historyList->selectedItems():QList<QListWidgetItem*>{historyList->currentItem()};int added=0,skipped=0;
  for(auto item:items){if(!item||queue.size()>=8){skipped++;continue;}QJsonObject e;QString input=ownedHistoryPath(item->data(Qt::UserRole).toString(),&e);double duration=e.value("seconds").toDouble();if(input.isEmpty()||e.value("width").toInt()<=e.value("height").toInt()||duration<.1){skipped++;continue;}
   ClipJob j=jobDefaults();j.input=input;j.folder=QFileInfo(input).dir().canonicalPath();j.prefix=QFileInfo(input).fileName().startsWith("VK_")?QStringLiteral("VK_9x16_copy"):QStringLiteral("Twitch_9x16_copy");j.portrait=true;j.trimStartSec=0;j.trimEndSec=duration;if(j.streamTitle.isEmpty())j.streamTitle=e.value("title").toString();queue.enqueue(j);added++;}
  jobStatus->setText(QStringLiteral("В очередь: %1 · пропущено: %2").arg(added).arg(skipped));if(added)startNext();refreshBuffer();
 }
 bool mediaAvailable(QString& path,QJsonObject& e){
  if(mediaTools.busy()||exporter.busy()||pending.active||!queue.isEmpty()){jobStatus->setText(QStringLiteral("Сначала завершите текущую обработку."));return false;}if(!ensureTools())return false;path=ownedHistoryPath(selectedHistoryRaw(),&e);if(path.isEmpty()){jobStatus->setText(QStringLiteral("Клип недоступен или изменён."));return false;}return true;
 }
 void startCover(){QJsonObject e;QString path;if(!mediaAvailable(path,e))return;bool ok=false;double seconds=QInputDialog::getDouble(this,QStringLiteral("Кадр обложки"),QStringLiteral("Время кадра в секундах"),0,0,qMax(0.,e.value("seconds").toDouble()-.05),2,&ok);if(!ok)return;mediaTools.startCover(path,currentTools,seconds);refreshBuffer();}
 void buildUi(){
  auto root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(2);auto header=new QWidget;header->setObjectName("clipdockHeader");auto hl=new QVBoxLayout(header);hl->setContentsMargins(10,4,10,4);hl->setSpacing(0);auto title=textLabel(QStringLiteral("ClipDock"),false);title->setObjectName("bigTitle");hl->addWidget(title);auto sub=textLabel(QStringLiteral("Буфер повтора · нарезка клипов"),false);sub->setObjectName("smallMuted");hl->addWidget(sub);root->addWidget(header);
  tabs=new QTabWidget;tabs->setDocumentMode(true);tabs->tabBar()->setExpanding(true);tabs->tabBar()->setUsesScrollButtons(false);tabs->tabBar()->setElideMode(Qt::ElideNone);root->addWidget(tabs,1);auto signature=textLabel(QStringLiteral("by SHADNI"),false);signature->setObjectName("clipdockSignature");signature->setAlignment(Qt::AlignRight|Qt::AlignVCenter);signature->setContentsMargins(0,0,7,0);signature->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);root->addWidget(signature);QVBoxLayout *loc,*vk,*on,*set;
  tabs->addTab(scrollTab(loc),QStringLiteral("Клипы"));tabs->addTab(scrollTab(vk),QStringLiteral("VK"));tabs->addTab(scrollTab(on),QStringLiteral("Twitch"));tabs->addTab(scrollTab(set),QStringLiteral("Настройки"));
  bufferStatus=textLabel(QStringLiteral("Буфер повтора"));bufferStatus->setObjectName("sectionTitle");loc->addWidget(bufferStatus);bufferDetail=textLabel(QStringLiteral("Проверка OBS…"));bufferDetail->setObjectName("smallMuted");loc->addWidget(bufferDetail);bufferEstimate=textLabel(QStringLiteral("Накопление: буфер остановлен"));bufferEstimate->setObjectName("clipdockBufferEstimate");bufferEstimate->setToolTip(QStringLiteral("Оценка по времени с запуска и лимиту OBS. Ограничение памяти может уменьшить реальный повтор; точная длительность проверяется после сохранения."));loc->addWidget(bufferEstimate);bufferFill=new QProgressBar;bufferFill->setObjectName("clipdockBufferFill");bufferFill->setRange(0,100);bufferFill->setValue(0);bufferFill->setTextVisible(false);bufferFill->setFixedHeight(7);loc->addWidget(bufferFill);startButton=button(QStringLiteral("Запустить буфер"),"clipdockStartBuffer");loc->addWidget(startButton);
  localSeconds=new ThemedCombo;localSeconds->setObjectName("clipdockLocalDuration");for(int d:{15,30,45,60,90,120,150,175})localSeconds->addItem(QStringLiteral("%1 с").arg(d),d);selectData(localSeconds,localDuration);addRow(loc,QStringLiteral("Общая длительность"),localSeconds);
  auto vkTitle=textLabel(QStringLiteral("VK · вертикальные клипы"));vkTitle->setObjectName("sectionTitle");vk->addWidget(vkTitle);vkBufferLabel=textLabel(QStringLiteral("Буфер OBS"));vkBufferLabel->setObjectName("smallMuted");vk->addWidget(vkBufferLabel);
  vkSeconds=new ThemedCombo;vkSeconds->setObjectName("clipdockVkDuration");for(int d:{15,30,45,60,90,120,150,175})vkSeconds->addItem(QStringLiteral("%1 с").arg(d),d);selectData(vkSeconds,localDuration);addRow(vk,QStringLiteral("Общая длительность"),vkSeconds);vkSeconds->setToolTip(QStringLiteral("Та же длительность, что во вкладке Клипы и биндах VK/оба."));
  cropBox=new ThemedCombo;cropBox->setObjectName("clipdockCropMode");cropBox->addItem(QStringLiteral("Обрезать 9:16"),QStringLiteral("center"));cropBox->addItem(QStringLiteral("Вписать 9:16"),QStringLiteral("fit"));selectData(cropBox,crop);addRow(vk,QStringLiteral("Режим кадра 9:16"),cropBox);previewDiagram=new CropPreview;previewDiagram->fit=crop=="fit";previewDiagram->anchor=anchor;vk->addWidget(previewDiagram);previewDiagram->options=advanced;
  auto liveRow=new QHBoxLayout;livePreviewButton=button(QStringLiteral("Живой кадр"),"clipdockLivePreview");livePreviewButton->setCheckable(true);livePreviewButton->setToolTip(QStringLiteral("Локальный кадр программы OBS, только при видимой панели. Не записывается и не передаётся."));liveRow->addWidget(livePreviewButton);auto advancedButton=button(QStringLiteral("Параметры клипа"),"clipdockClipOptions");liveRow->addWidget(advancedButton);advancedButton->setToolTip(QStringLiteral("Разрешение, FPS, аудио, компоновка камера+игра и безопасная зона."));vk->addLayout(liveRow);livePreviewStatus=textLabel(QStringLiteral("Схема кадрирования · живой кадр выключен"));livePreviewStatus->setObjectName("clipdockLivePreviewStatus");liveRow=nullptr;vk->addWidget(livePreviewStatus);
  postRollBox=new ThemedCombo;postRollBox->setObjectName("clipdockPostRoll");postRollBox->addItem(QStringLiteral("Выкл."),0);for(int sec:{3,5,10})postRollBox->addItem(QStringLiteral("%1 с").arg(sec),sec);selectData(postRollBox,postRoll);postRollBox->setToolTip(QStringLiteral("Локально: сохраняет повтор спустя выбранное время, общая длительность клипа не увеличивается."));addRow(loc,QStringLiteral("Дозапись после нажатия"),postRollBox);
  auto anchorRow=new QHBoxLayout;anchorRow->setSpacing(6);portraitLabel=textLabel(QStringLiteral("Положение кадра"),false);portraitLabel->setObjectName("smallMuted");portraitLabel->setToolTip(QStringLiteral("0% — слева, 50% — центр, 100% — справа."));anchorRow->addWidget(portraitLabel,1);anchorValue=textLabel(QString::number(anchor)+QStringLiteral("%"),false);anchorValue->setObjectName("clipdockAnchorValue");anchorValue->setAlignment(Qt::AlignRight|Qt::AlignVCenter);anchorValue->setMinimumWidth(36);anchorRow->addWidget(anchorValue);anchorReset=button(QStringLiteral("Центр"),"clipdockAnchorReset");anchorReset->setMinimumHeight(25);anchorReset->setMaximumHeight(28);anchorReset->setToolTip(QStringLiteral("Обрезка кадра по центру (50%)"));anchorRow->addWidget(anchorReset);vk->addLayout(anchorRow);anchorSlider=new QSlider(Qt::Horizontal);anchorSlider->setObjectName("clipdockAnchor");anchorSlider->setRange(0,100);anchorSlider->setSingleStep(1);anchorSlider->setPageStep(10);anchorSlider->setValue(anchor);anchorSlider->setEnabled(crop!="fit");anchorSlider->setToolTip(QStringLiteral("0% — слева, 50% — центр, 100% — справа."));vk->addWidget(anchorSlider);
  auto vp=textLabel(QStringLiteral("Профили кадрирования"));vp->setObjectName("sectionTitle");vk->addWidget(vp);auto vpr=new QHBoxLayout;profileBox=new ThemedCombo;profileBox->setObjectName("clipdockProfile");profileSaveButton=button(QStringLiteral("Сохранить"),"clipdockProfileSave");vpr->addWidget(profileBox,1);vpr->addWidget(profileSaveButton);vk->addLayout(vpr);refreshProfiles();
  vkSaveButton=button(QStringLiteral("Сохранить VK 9:16 на ПК"),"clipdockVkSave");vk->addWidget(vkSaveButton);vkJobLabel=textLabel(QStringLiteral("Готов к работе"));vkJobLabel->setObjectName("smallMuted");vk->addWidget(vkJobLabel);
  vkLastLabel=textLabel(QStringLiteral("Последний VK клип: пока нет"));vkLastLabel->setObjectName("clipdockVkLast");vk->addWidget(vkLastLabel);vkFolderLabel=new PathLabel;vkFolderLabel->setObjectName("clipdockVkFolder");vk->addWidget(vkFolderLabel);auto vfiles=new QHBoxLayout;vkFolderButton=button(QStringLiteral("Папка VK"),"clipdockVkOpenFolder");vkLastButton=button(QStringLiteral("Последний клип"),"clipdockVkOpenLast");vfiles->addWidget(vkFolderButton);vfiles->addWidget(vkLastButton);vk->addLayout(vfiles);auto vbind=new QHBoxLayout;vkBindLabel=textLabel(QStringLiteral("Бинд ClipDock: не назначен"));vkBindLabel->setObjectName("clipdockVkBind");vbind->addWidget(vkBindLabel,1);auto assignVk=button(QStringLiteral("Назначить"),"clipdockVkBindPreset");vbind->addWidget(assignVk);vk->addLayout(vbind);connect(assignVk,&QPushButton::clicked,this,[this]{captureChord(0);});vk->addWidget(textLabel(QStringLiteral("Кадр общий с копией Twitch 9:16. VK только локально.")));vk->addStretch(1);
  auto row=new QHBoxLayout;vkButton=button(QStringLiteral("VK 9:16"),"clipdockVk");twButton=button(QStringLiteral("Twitch оригинал"),"clipdockTwitch");twButton->setToolTip(QStringLiteral("Сохранить локальный оригинал Twitch с общей выбранной длительностью."));row->addWidget(vkButton);row->addWidget(twButton);loc->addLayout(row);bothButton=button(QStringLiteral("Сохранить оба"),"clipdockBoth");loc->addWidget(bothButton);
  jobStatus=textLabel(QStringLiteral("Готов к работе"));jobStatus->setObjectName("smallMuted");loc->addWidget(jobStatus);progressBar=new QProgressBar;progressBar->setRange(0,100);progressBar->setValue(0);progressBar->setTextVisible(true);progressBar->setFixedHeight(15);loc->addWidget(progressBar);row=new QHBoxLayout;cancelButton=button(QStringLiteral("Отменить экспорт"),"clipdockCancel");retryButton=button(QStringLiteral("Повторить"));row->addWidget(cancelButton);row->addWidget(retryButton);loc->addLayout(row);
  historyToggle=new QToolButton;historyToggle->setObjectName("clipdockHistoryToggle");historyToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);historyToggle->setCheckable(true);historyToggle->setChecked(historyExpanded);historyToggle->setArrowType(historyExpanded?Qt::DownArrow:Qt::RightArrow);historyToggle->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);historyToggle->setText(QStringLiteral("История локальных клипов (0)"));historyToggle->setToolTip(QStringLiteral("Развернуть или свернуть историю. Клипы не удаляются."));loc->addWidget(historyToggle);
  historyBody=new QWidget;historyBody->setObjectName("clipdockHistoryBody");auto histLayout=new QVBoxLayout(historyBody);histLayout->setContentsMargins(0,0,0,0);histLayout->setSpacing(5);historySearch=new QLineEdit;historySearch->setObjectName("clipdockHistorySearch");historySearch->setPlaceholderText(QStringLiteral("Поиск: название или дата"));histLayout->addWidget(historySearch);historyFilter=new ThemedCombo;historyFilter->setObjectName("clipdockHistoryFilter");historyFilter->addItem(QStringLiteral("Все"),"all");historyFilter->addItem(QStringLiteral("VK"),"vk");historyFilter->addItem(QStringLiteral("Twitch"),"twitch");historyFilter->addItem(QStringLiteral("Избранное"),"fav");histLayout->addWidget(historyFilter);historyList=new QListWidget;historyList->setObjectName("clipdockHistoryList");historyList->setSelectionMode(QAbstractItemView::ExtendedSelection);historyList->setMinimumHeight(76);historyList->setMaximumHeight(132);histLayout->addWidget(historyList);row=new QHBoxLayout;folderButton=button(QStringLiteral("Открыть папку"),"clipdockOpenFolder");previewButton=button(QStringLiteral("Просмотр файла"),"clipdockPreview");row->addWidget(folderButton);row->addWidget(previewButton);histLayout->addLayout(row);
  auto addActionRow=[&](QPushButton*& a,const char* an,const QString& at,QPushButton*& b,const char* bn,const QString& bt){auto rr=new QHBoxLayout;a=button(at,an);b=button(bt,bn);rr->addWidget(a);rr->addWidget(b);histLayout->addLayout(rr);};
  addActionRow(trimButton,"clipdockTrim",QStringLiteral("Подрезать"),verticalCopyButton,"clipdockVerticalCopy",QStringLiteral("Копия 9:16"));
  coverButton=button(QStringLiteral("Обложка"),"clipdockCover");histLayout->addWidget(coverButton);
  addActionRow(historyFavorite,"clipdockFavorite",QStringLiteral("★ Избранное"),historyBatch,"clipdockBatch",QStringLiteral("Пакет 9:16"));
  historyBatch->setToolTip(QStringLiteral("Создать новые вертикальные копии выделенных горизонтальных клипов. Исходники сохраняются."));
  loc->addWidget(historyBody);historyBody->setVisible(historyExpanded);loc->addStretch(1);
  auto tl=textLabel(QStringLiteral("Twitch · локальные клипы"));tl->setObjectName("sectionTitle");on->addWidget(tl);
  auto limit=textLabel(QStringLiteral("Пресеты Twitch — до 60 с. Для более длинного локального клипа используйте вкладку Клипы."));limit->setObjectName("smallMuted");on->addWidget(limit);
  onlineSeconds=new ThemedCombo;onlineSeconds->setObjectName("clipdockOnlineDuration");for(int d:{15,30,45,60})onlineSeconds->addItem(QStringLiteral("%1 с").arg(d),d);selectData(onlineSeconds,twitchDuration);addRow(on,QStringLiteral("Пресет Twitch"),onlineSeconds);
  onlineButton=button(QStringLiteral("Сохранить клип на ПК"),"clipdockOnline");on->addWidget(onlineButton);extraBox=new QCheckBox(QStringLiteral("Доп. копия 9:16"));extraBox->setObjectName("clipdockTwitchExtraPortrait");extraBox->setChecked(extraPortrait);on->addWidget(extraBox);
  
  twitchBufferLabel=textLabel(QStringLiteral("Буфер OBS"));twitchBufferLabel->setObjectName("clipdockTwitchBuffer");on->addWidget(twitchBufferLabel);
  twitchJobLabel=textLabel(QStringLiteral("Готов к работе"));twitchJobLabel->setObjectName("smallMuted");on->addWidget(twitchJobLabel);
  auto toVk=button(QStringLiteral("Настроить кадр 9:16 → VK"),"clipdockTwitchPortraitSettings");on->addWidget(toVk);connect(toVk,&QPushButton::clicked,this,[this]{tabs->setCurrentIndex(1);});
  auto ts=textLabel(QStringLiteral("Локальные файлы"));ts->setObjectName("sectionTitle");on->addWidget(ts);twitchFolderLabel=new PathLabel;twitchFolderLabel->setObjectName("clipdockTwitchFolder");on->addWidget(twitchFolderLabel);
  twitchFolderButton=button(QStringLiteral("Открыть папку Twitch"),"clipdockTwitchOpenFolder");on->addWidget(twitchFolderButton);twitchLastLabel=textLabel(QStringLiteral("Последний клип: пока нет"));twitchLastLabel->setObjectName("clipdockTwitchLast");on->addWidget(twitchLastLabel);twitchLastButton=button(QStringLiteral("Открыть последний клип"),"clipdockTwitchOpenLast");on->addWidget(twitchLastButton);
  auto hs=textLabel(QStringLiteral("Горячая клавиша пресета"));hs->setObjectName("sectionTitle");on->addWidget(hs);twitchBindLabel=textLabel(QStringLiteral("Не назначена"));twitchBindLabel->setObjectName("clipdockTwitchBind");on->addWidget(twitchBindLabel);auto assignTwitch=button(QStringLiteral("Назначить комбинацию"),"clipdockTwitchBindPreset");on->addWidget(assignTwitch);connect(assignTwitch,&QPushButton::clicked,this,[this]{captureChord(3);});
  openTwitchButton=button(QStringLiteral("Открыть Twitch"),"clipdockOpenTwitch");openTwitchButton->setToolTip(QStringLiteral("Открыть официальную панель автора Twitch в браузере."));on->addWidget(openTwitchButton);
  on->addWidget(textLabel(QStringLiteral("Публикация и субтитры — вручную в официальном редакторе Twitch. Дозапись общая.")));on->addStretch(1);
  auto p=textLabel(QStringLiteral("Расположение файлов"));p->setObjectName("sectionTitle");set->addWidget(p);folderLabel=new PathLabel;folderLabel->setDisplay(folder.isEmpty()?QStringLiteral("Папка не выбрана. Выберите один раз при первом сохранении."):QDir::toNativeSeparators(folder),!folder.isEmpty());folderLabel->setObjectName("smallMuted");folderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);set->addWidget(folderLabel);auto browse=button(QStringLiteral("Выбрать / изменить папку"),"clipdockChooseFolder");set->addWidget(browse);set->addWidget(textLabel(QStringLiteral("Внутри папки создаются подпапки VK и Twitch. Исходные повторы OBS не удаляются.")));
  ffmpegDiagnostic=new QWidget;ffmpegDiagnostic->setObjectName("clipdockMissingExporter");auto dl=new QVBoxLayout(ffmpegDiagnostic);dl->setContentsMargins(0,0,0,0);dl->setSpacing(6);p=textLabel(QStringLiteral("Диагностика экспорта"));p->setObjectName("sectionTitle");dl->addWidget(p);ffmpegLabel=new PathLabel;ffmpegLabel->setObjectName("smallMuted");dl->addWidget(ffmpegLabel);row=new QHBoxLayout;auto chooseFfmpeg=button(QStringLiteral("Указать FFmpeg"),"clipdockLocateExporter");discoverButton=button(QStringLiteral("Повторить поиск"),"clipdockFindExporter");row->addWidget(chooseFfmpeg);row->addWidget(discoverButton);dl->addLayout(row);set->addWidget(ffmpegDiagnostic);
  themeBox=new ThemedCombo;themeBox->setObjectName("clipdockTheme");themeBox->addItem(QStringLiteral("Графит"),QStringLiteral("graphite"));themeBox->addItem(QStringLiteral("Ночной синий"),QStringLiteral("blue"));themeBox->addItem(QStringLiteral("Светлая"),QStringLiteral("light"));themeBox->addItem(QStringLiteral("Медь"),QStringLiteral("copper"));themeBox->addItem(QStringLiteral("Аметист"),QStringLiteral("amethyst"));themeBox->addItem(QStringLiteral("Неон"),QStringLiteral("neon"));selectData(themeBox,theme);addRow(set,QStringLiteral("Тема"),themeBox);
  encoderBox=new ThemedCombo;encoderBox->setObjectName("clipdockEncoder");encoderBox->addItem(QStringLiteral("Авто (NVENC)"),int(ClipEncodeMode::Auto));encoderBox->addItem(QStringLiteral("ЦП (x264)"),int(ClipEncodeMode::CPU));encoderBox->addItem(QStringLiteral("NVENC с резервом"),int(ClipEncodeMode::NVENC));selectData(encoderBox,int(encoderMode));addRow(set,QStringLiteral("Кодирование"),encoderBox);
  soundBox=new ThemedCombo;soundBox->setObjectName("clipdockCompletionSound");soundBox->addItem(QStringLiteral("Выкл."),0);soundBox->addItem(QStringLiteral("Мягкий сигнал"),1);soundBox->addItem(QStringLiteral("Щелчок"),2);soundBox->addItem(QStringLiteral("Двойной импульс"),3);selectData(soundBox,completionSoundStyle);auto soundLabel=textLabel(QStringLiteral("Звук завершения"));soundLabel->setObjectName("smallMuted");set->addWidget(soundLabel);row=new QHBoxLayout;row->addWidget(soundBox,1);soundPreview=button(QStringLiteral("Прослушать"),"clipdockSoundPreview");soundPreview->setEnabled(completionSoundStyle!=0);row->addWidget(soundPreview);set->addLayout(row);
  p=textLabel(QStringLiteral("Название трансляции (необязательно)"));p->setObjectName("sectionTitle");set->addWidget(p);streamTitleEdit=new QLineEdit;streamTitleEdit->setObjectName("clipdockStreamTitle");streamTitleEdit->setMaxLength(150);streamTitleEdit->setPlaceholderText(QStringLiteral("Для имени локального файла"));streamTitleEdit->setText(streamTitle);set->addWidget(streamTitleEdit);

  errorLogButton=button(QStringLiteral("Журнал экспорта (%1)").arg(errorHistory.size()),"clipdockErrorLog");set->addWidget(errorLogButton);
  p=textLabel(QStringLiteral("Горячие клавиши"));p->setObjectName("sectionTitle");set->addWidget(p);
  set->addWidget(textLabel(QStringLiteral("Сочетания работают глобально: например F1 + 1. ClipDock не перехватывает нажатия у игры. Не дублируйте бинды OBS.")));
  const QStringList actionNames={QStringLiteral("VK 9:16"),QStringLiteral("Twitch · общая длительность"),QStringLiteral("Оба локальных"),QStringLiteral("Twitch · локальный пресет")};
  for(int i=0;i<4;++i){auto cr=new QHBoxLayout;cr->setSpacing(5);cr->addWidget(textLabel(actionNames[i],true),1);chordButtons[i]=button(QStringLiteral("Назначить"));chordButtons[i]->setObjectName(QStringLiteral("clipdockChordBind%1").arg(i));chordButtons[i]->setMinimumWidth(94);chordButtons[i]->setToolTip(QStringLiteral("Записать комбинацию"));chordClearButtons[i]=button(QStringLiteral("×"));chordClearButtons[i]->setObjectName(QStringLiteral("clipdockChordClear%1").arg(i));chordClearButtons[i]->setFixedWidth(28);chordClearButtons[i]->setToolTip(QStringLiteral("Удалить назначенную комбинацию"));cr->addWidget(chordButtons[i]);cr->addWidget(chordClearButtons[i]);set->addLayout(cr);connect(chordButtons[i],&QPushButton::clicked,this,[this,i]{captureChord(i);});connect(chordClearButtons[i],&QPushButton::clicked,this,[this,i]{clearChord(i);});}
  chordStatus=textLabel(QString());chordStatus->setObjectName("smallMuted");set->addWidget(chordStatus);
  set->addWidget(textLabel(QStringLiteral("OBS → Настройки → Горячие клавиши → ClipDock. Бинды: VK, Twitch и оба — общая длительность; Twitch · локальный пресет — 15–60 с. Все клипы сохраняются локально.")));set->addWidget(textLabel(QStringLiteral("Для длинных клипов увеличьте длительность буфера повтора в OBS до 175 с самостоятельно. ClipDock не меняет профиль, память буфера или эфир.")));set->addStretch(1);
  connect(startButton,&QPushButton::clicked,this,[this]{if(!obs_frontend_replay_buffer_active()){obs_frontend_replay_buffer_start();jobStatus->setText(QStringLiteral("Запрос запуска буфера…"));}});
  connect(vkButton,&QPushButton::clicked,this,[this]{requestLocal(0);});connect(vkSaveButton,&QPushButton::clicked,this,[this]{requestLocal(0);});connect(twButton,&QPushButton::clicked,this,[this]{requestLocal(1);});connect(bothButton,&QPushButton::clicked,this,[this]{requestLocal(2);});
  auto setGlobalDuration=[this](QComboBox* src,QComboBox* other){localDuration=comboInt(src,60);{QSignalBlocker block(other);selectData(other,localDuration);}saveConfig();refreshBuffer();};connect(localSeconds,&QComboBox::currentIndexChanged,this,[this,setGlobalDuration]{setGlobalDuration(localSeconds,vkSeconds);});connect(vkSeconds,&QComboBox::currentIndexChanged,this,[this,setGlobalDuration]{setGlobalDuration(vkSeconds,localSeconds);});connect(onlineSeconds,&QComboBox::currentIndexChanged,this,[this]{twitchDuration=comboInt(onlineSeconds,60);saveConfig();});
  connect(cropBox,&QComboBox::currentIndexChanged,this,[this]{crop=cropBox->currentData().toString();previewDiagram->fit=crop=="fit";anchorSlider->setEnabled(crop!="fit");anchorValue->setEnabled(crop!="fit");previewDiagram->update();saveConfig();});anchorValue->setEnabled(crop!="fit");anchorSaveTimer.setSingleShot(true);connect(&anchorSaveTimer,&QTimer::timeout,this,[this]{if(!shutting)saveConfig();});connect(anchorSlider,&QSlider::valueChanged,this,[this](int x){anchor=x;anchorValue->setText(QString::number(x)+QStringLiteral("%"));previewDiagram->anchor=x;previewDiagram->update();anchorSaveTimer.start(180);});connect(anchorSlider,&QSlider::sliderReleased,this,[this]{anchorSaveTimer.stop();saveConfig();});connect(anchorReset,&QPushButton::clicked,this,[this]{selectData(cropBox,QStringLiteral("center"));anchorSlider->setValue(50);anchorSaveTimer.stop();saveConfig();});connect(historyToggle,&QToolButton::toggled,this,[this](bool expanded){auto* d=ownDock();if(!expanded&&d&&d->isFloating()&&d->isWindow())expandedHeightBeforeCollapse=d->height();historyExpanded=expanded;historyToggle->setArrowType(expanded?Qt::DownArrow:Qt::RightArrow);historyBody->setVisible(expanded);saveConfig();if(expanded){int restore=expandedHeightBeforeCollapse;expandedHeightBeforeCollapse=0;scheduleFloatingFit(restore);}else scheduleFloatingFit();});
  connect(cancelButton,&QPushButton::clicked,this,[this]{queue.clear();bool hadPending=pending.active;pending.active=false;if(mediaTools.busy())mediaTools.cancel();if(exporter.busy())exporter.cancel();else if(hadPending){jobStatus->setText(QStringLiteral("Запрос экспорта отменён. Исходный повтор OBS не удалён."));}refreshBuffer();});connect(retryButton,&QPushButton::clicked,this,[this]{if(haveFailed&&!exporter.busy()&&!mediaTools.busy()&&queue.size()<8){queue.enqueue(lastFailed);haveFailed=false;saveConfig();startNext();}});
  connect(browse,&QPushButton::clicked,this,[this]{chooseFolder();});connect(folderButton,&QPushButton::clicked,this,[this]{if(!folder.isEmpty()&&QFileInfo(folder).isDir())QDesktopServices::openUrl(QUrl::fromLocalFile(folder));else chooseFolder();});
  connect(previewButton,&QPushButton::clicked,this,[this]{preview();});connect(historyList,&QListWidget::itemDoubleClicked,this,[this]{preview();});connect(historyList,&QListWidget::currentRowChanged,this,[this]{refreshHistoryActions();});connect(historyList,&QListWidget::itemSelectionChanged,this,[this]{refreshHistoryActions();});
  connect(historySearch,&QLineEdit::textChanged,this,[this]{renderHistory();});connect(historyFilter,&QComboBox::currentIndexChanged,this,[this]{renderHistory();});
  connect(trimButton,&QPushButton::clicked,this,[this]{trimSelected();});connect(verticalCopyButton,&QPushButton::clicked,this,[this]{enqueueVertical(false);});connect(historyBatch,&QPushButton::clicked,this,[this]{enqueueVertical(true);});connect(historyFavorite,&QPushButton::clicked,this,[this]{toggleFavorite();});connect(coverButton,&QPushButton::clicked,this,[this]{startCover();});
  connect(livePreviewButton,&QPushButton::toggled,this,[this]{liveEmptyTicks=0;updateLivePreview();});connect(tabs,&QTabWidget::currentChanged,this,[this]{updateLivePreview();scheduleFloatingFit();});connect(advancedButton,&QPushButton::clicked,this,[this]{stopLivePreview();ClipOptionsDialog dialog(advanced,crop=="fit",anchor,this);if(dialog.exec()==QDialog::Accepted){advanced=dialog.options();previewDiagram->options=advanced;previewDiagram->update();saveConfig();}updateLivePreview();});
  connect(postRollBox,&QComboBox::currentIndexChanged,this,[this]{postRoll=comboInt(postRollBox,0);saveConfig();});connect(encoderBox,&QComboBox::currentIndexChanged,this,[this]{encoderMode=ClipEncodeMode(comboInt(encoderBox,0));saveConfig();});connect(soundBox,&QComboBox::currentIndexChanged,this,[this]{completionSoundStyle=comboInt(soundBox,0);soundPreview->setEnabled(completionSoundStyle!=0);saveConfig();});connect(soundPreview,&QPushButton::clicked,this,[this]{notifyTone(true);});connect(streamTitleEdit,&QLineEdit::editingFinished,this,[this]{streamTitle=streamTitleEdit->text().trimmed();saveConfig();});
  connect(profileBox,&QComboBox::currentIndexChanged,this,[this]{selectProfile();});connect(profileSaveButton,&QPushButton::clicked,this,[this]{saveProfile();});connect(errorLogButton,&QPushButton::clicked,this,[this]{showErrorLog();});
  connect(chooseFfmpeg,&QPushButton::clicked,this,[this]{QString f=QFileDialog::getOpenFileName(this,QStringLiteral("Выберите ffmpeg.exe"),ffmpegPath,QStringLiteral("FFmpeg (ffmpeg.exe)"));if(!f.isEmpty()){auto t=ClipTools::discover(f);if(t.valid()&&QFileInfo(f).canonicalFilePath()==t.ffmpeg){ffmpegPath=t.ffmpeg;currentTools=t;saveConfig();}else QMessageBox::warning(this,QStringLiteral("ClipDock"),QStringLiteral("Рядом с ffmpeg.exe должен находиться ffprobe.exe."));refreshTools();}});connect(discoverButton,&QPushButton::clicked,this,[this]{refreshTools();saveConfig();});connect(extraBox,&QCheckBox::toggled,this,[this](bool b){extraPortrait=b;saveConfig();});connect(themeBox,&QComboBox::currentIndexChanged,this,[this]{theme=themeBox->currentData().toString();applyTheme();saveConfig();});
  connect(onlineButton,&QPushButton::clicked,this,[this]{requestLocal(1,twitchDuration);});
  auto openPlatformFolder=[this](const QString& platform){if(!folder.isEmpty()){QFileInfo parent(folder),sub(QDir(folder).filePath(platform));QString base=parent.canonicalFilePath(),dest=sub.canonicalFilePath();if(!base.isEmpty()&&!dest.isEmpty()&&dest.startsWith(QDir::cleanPath(base)+"/",Qt::CaseInsensitive)&&sub.isDir()){QDesktopServices::openUrl(QUrl::fromLocalFile(dest));return;}}tabs->setCurrentIndex(3);};
  connect(twitchFolderButton,&QPushButton::clicked,this,[openPlatformFolder]{openPlatformFolder("Twitch");});connect(vkFolderButton,&QPushButton::clicked,this,[openPlatformFolder]{openPlatformFolder("VK");});
  connect(vkLastButton,&QPushButton::clicked,this,[this]{QString path=latestPlatformPath("VK");if(!path.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(path));else refreshPlatformHistory();});
  connect(twitchLastButton,&QPushButton::clicked,this,[this]{QString path=latestPlatformPath("Twitch");if(!path.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(path));else refreshPlatformHistory();});connect(openTwitchButton,&QPushButton::clicked,this,[]{QDesktopServices::openUrl(QUrl(QStringLiteral("https://dashboard.twitch.tv/")));});refreshTools();
 }
 void applyTheme(){QString bg,panel,ink,muted,edge,accent,active;if(theme=="light"){bg="#edf1f3";panel="#ffffff";ink="#18252b";muted="#526870";edge="#b7c8ce";accent="#26766c";active="#ccece6";}else if(theme=="blue"){bg="#111827";panel="#192437";ink="#e4edf9";muted="#94abc7";edge="#334761";accent="#71a6ef";active="#223e60";}else if(theme=="copper"){bg="#201711";panel="#2d211b";ink="#fff0e3";muted="#c8aa93";edge="#664a37";accent="#e5ad79";active="#593b2b";}else if(theme=="amethyst"){bg="#171525";panel="#252037";ink="#f2eaff";muted="#b9aacb";edge="#53446d";accent="#c5a3ff";active="#493365";}else if(theme=="neon"){bg="#091217";panel="#132127";ink="#efffe9";muted="#abc0bb";edge="#3b5550";accent="#c9f75b";active="#304525";}else{bg="#12191d";panel="#1a252a";ink="#e6edf0";muted="#9aafb6";edge="#35464c";accent="#81d3bf";active="#29443d";}
  setStyleSheet(QStringLiteral("QWidget{background:%1;color:%3;font-family:'Segoe UI';font-size:12px;} QWidget#clipdockHeader{background:%2;border:0;border-bottom:1px solid %5;border-radius:10px;} QLabel#bigTitle{font-size:19px;font-weight:700;color:%3;background:transparent;} QLabel#smallMuted{color:%4;font-size:11px;background:transparent;} QLabel#clipdockSignature{color:%4;font-size:10px;background:transparent;} QLabel#sectionTitle{color:%6;font-weight:700;font-size:13px;} QLabel{background:transparent;} QTabWidget::pane{border:1px solid %5;border-radius:7px;background:%1;} QTabBar::tab{background:%2;color:%4;padding:6px 8px;border:1px solid %5;border-radius:6px;min-width:45px;} QTabBar::tab:selected{background:%7;color:%3;font-weight:700;} QPushButton,QComboBox,QLineEdit{background:%2;color:%3;border:1px solid %5;border-radius:7px;padding:5px 8px;} QPushButton:hover{border-color:%6;background:%7;} QPushButton:disabled{color:%4;background:%1;} QPushButton#clipdockVk,QPushButton#clipdockVkSave,QPushButton#clipdockBoth{border:1px solid %6;color:%6;font-weight:700;} QComboBox QAbstractItemView{background:%2;color:%3;selection-background-color:%7;selection-color:%3;} QLabel#clipdockAnchorValue{color:%6;font-weight:700;font-size:12px;} QLabel#clipdockAnchorValue:disabled{color:%4;} QToolButton#clipdockHistoryToggle{background:%2;color:%6;border:1px solid %5;border-radius:7px;padding:5px 8px;font-weight:700;text-align:left;} QToolButton#clipdockHistoryToggle:hover{background:%7;border-color:%6;} QPushButton#clipdockAnchorReset{padding:2px 6px;} QListWidget{background:%2;border:1px solid %5;border-radius:6px;padding:4px;} QProgressBar{border:1px solid %5;border-radius:6px;text-align:center;background:%1;color:%3;} QProgressBar::chunk{background:%6;border-radius:5px;} QSlider::groove:horizontal{height:5px;border-radius:3px;background:%5;} QSlider::handle:horizontal{background:%6;width:13px;margin:-4px 0;border-radius:6px;} QScrollArea{border:0;} QCheckBox{color:%3;} QCheckBox::indicator:checked{background:%6;border:1px solid %5;border-radius:3px;} QCheckBox::indicator:unchecked{background:%1;border:1px solid %5;border-radius:3px;}").arg(bg,panel,ink,muted,edge,accent,active));setStyleSheet(styleSheet()+QStringLiteral("QComboBox::drop-down{background:%1;border-left:1px solid %2;border-top-right-radius:6px;border-bottom-right-radius:6px;width:24px;} QComboBox{padding:5px 32px 5px 9px;} QComboBox:disabled{color:%3;}").arg(theme=="light"?QStringLiteral("#26766c"):active,edge,muted));QPalette pal=previewDiagram->palette();pal.setColor(QPalette::Base,QColor(panel));pal.setColor(QPalette::Text,QColor(ink));previewDiagram->themeAccent=QColor(accent);previewDiagram->setPalette(pal);previewDiagram->update();for(auto* c:{localSeconds,vkSeconds,onlineSeconds,cropBox,themeBox,postRollBox,historyFilter,encoderBox,profileBox,soundBox})if(c)static_cast<ThemedCombo*>(c)->setPopupColors(panel,ink,muted,edge,active,accent);if(profileBox)profileBox->setMinimumWidth(115);}
 void refreshTools(){currentTools=ClipTools::discover(ffmpegPath);ffmpegDiagnostic->setVisible(!currentTools.valid());ffmpegLabel->setDisplay(QStringLiteral("Для экспорта MP4 нужны FFmpeg и ffprobe (5.1+). Автопоиск не нашёл их. Укажите ffmpeg.exe только здесь или добавьте его в PATH."),false);}
 int bufferSeconds()const{auto c=obs_frontend_get_profile_config();if(!c)return 0;auto m=str(config_get_string(c,"Output","Mode"));return int(config_get_int(c,m.compare("Advanced",Qt::CaseInsensitive)==0?"AdvOut":"SimpleOutput","RecRBTime"));}
 bool bufferEnabled()const{auto c=obs_frontend_get_profile_config();if(!c)return false;auto m=str(config_get_string(c,"Output","Mode"));return config_get_bool(c,m.compare("Advanced",Qt::CaseInsensitive)==0?"AdvOut":"SimpleOutput","RecRB");}
 void refreshBuffer(){if(shutting)return;bool active=obs_frontend_replay_buffer_active(),enabled=bufferEnabled();int sec=bufferSeconds();
 if(active&&!lastBufferActive){bufferClock.start();bufferStartKnown=false;lastConfirmedReplay=0.;}
 if(!active&&lastBufferActive){bufferClock.invalidate();bufferStartKnown=false;lastConfirmedReplay=0.;}
 lastBufferActive=active;
 QString count;int fill=0;bool showFill=active&&bufferStartKnown&&bufferClock.isValid()&&sec>0;
 if(!active)count=QStringLiteral("Накопление: буфер остановлен");
 else if(!bufferStartKnown)count=QStringLiteral("Буфер уже активен · время накопления неизвестно");
 else{int elapsed=int(qMax<qint64>(0,bufferClock.elapsed()/1000));int cap=sec>0?qMin(elapsed,sec):elapsed;count=sec>0?QStringLiteral("Накопление (оценка): до %1 / %2 с").arg(cap).arg(sec):QStringLiteral("Накопление (оценка): до %1 с").arg(cap);if(sec>0)fill=qBound(0,cap*100/sec,100);}
 if(active&&lastConfirmedReplay>0.)count+=QStringLiteral("\nПоследний сохранённый повтор: %1 с (факт)").arg(lastConfirmedReplay,0,'f',1);
 bufferEstimate->setText(count);bufferFill->setVisible(showFill);bufferFill->setValue(fill);bufferStatus->setText(active?QStringLiteral("● Буфер активен"):QStringLiteral("○ Буфер не запущен"));QString msg=sec>0?QStringLiteral("Настройка OBS: %1 с. ").arg(sec):QStringLiteral("Длительность OBS не определена. ");if(sec>0&&sec<localDuration)msg+=QStringLiteral("Меньше выбранного клипа; проверим фактическую длину. ");if(sec>0&&sec<175)msg+=QStringLiteral("Для 175 с увеличьте буфер в настройках OBS. ");if(!enabled&&!active)msg+=QStringLiteral("Включите «Буфер повтора» в OBS → Вывод.");bufferDetail->setText(msg);startButton->setEnabled(enabled&&!active&&!pending.active);bool can=active&&!pending.active&&!mediaTools.busy()&&queue.size()<8;vkButton->setEnabled(can);if(vkSaveButton)vkSaveButton->setEnabled(can);twButton->setEnabled(can);if(onlineButton)onlineButton->setEnabled(can);bothButton->setEnabled(can);cancelButton->setEnabled(exporter.busy()||mediaTools.busy()||pending.active||!queue.isEmpty());retryButton->setEnabled(haveFailed&&!exporter.busy()&&!mediaTools.busy());if(pending.active&&pending.waitingTail&&!exporter.busy())jobStatus->setText(QStringLiteral("Дозапись: %1 с · общая длительность %2 с").arg(qMax<qint64>(0,(pending.captureAt-activationClock.elapsed()+999)/1000)).arg(pending.seconds));if(vkBufferLabel)vkBufferLabel->setText(active?bufferStatus->text()+QStringLiteral(" · ")+bufferEstimate->text():bufferStatus->text());if(twitchBufferLabel)twitchBufferLabel->setText(active?bufferStatus->text()+QStringLiteral(" · ")+bufferEstimate->text():bufferStatus->text());if(vkJobLabel)vkJobLabel->setText(jobStatus->text());if(twitchJobLabel)twitchJobLabel->setText(jobStatus->text());refreshHistoryActions();}
 bool chooseFolder(){QString f=QFileDialog::getExistingDirectory(this,QStringLiteral("Папка для клипов ClipDock"),folder.isEmpty()?QStandardPaths::writableLocation(QStandardPaths::MoviesLocation):folder,QFileDialog::ShowDirsOnly);if(f.isEmpty())return false;QFileInfo info(f);QString canon=info.canonicalFilePath();if(canon.isEmpty()||!writable(canon)){QMessageBox::warning(this,QStringLiteral("ClipDock"),QStringLiteral("Выбранная папка недоступна для записи."));return false;}folder=canon;folderLabel->setDisplay(QDir::toNativeSeparators(folder),true);refreshPlatformHistory();saveConfig();return true;}
 static bool writable(QString p){QTemporaryFile test(QDir(p).filePath(QStringLiteral(".clipdock-write-XXXXXX")));return QFileInfo(p).isDir()&&test.open();}
 void requestLocal(int mode,int presetSeconds=0){
 if(shutting||pending.active||mediaTools.busy()){jobStatus->setText(QStringLiteral("Дождитесь текущего задания."));return;}
 if(!obs_frontend_replay_buffer_active()){jobStatus->setText(QStringLiteral("Сначала запустите буфер повтора в OBS."));return;}
 int jobs=(mode==2?2:1)+(extraPortrait&&mode!=0?1:0);if(queue.size()+jobs>8){jobStatus->setText(QStringLiteral("Очередь экспорта заполнена."));return;}
 if(folder.isEmpty()||!QFileInfo(folder).isDir()){if(!chooseFolder())return;}
 if(!writable(folder)){QString reason=QStringLiteral("Папка недоступна для записи. Выберите другую.");jobStatus->setText(reason);recordError(reason,QStringLiteral("Папка"));return;}
 if(!ensureTools())return;pending=Pending{};pending.active=true;pending.mode=mode;pending.seconds=ClipExporter::durationAllowed(presetSeconds)?presetSeconds:localDuration;pending.anchor=anchor;pending.fit=crop=="fit";pending.extra=extraPortrait;pending.folder=QFileInfo(folder).canonicalFilePath();pending.ticket=++sequence;pending.options=jobDefaults();pending.waitingTail=postRoll>0;pending.captureAt=activationClock.elapsed()+postRoll*1000;quint64 id=pending.ticket;
 if(pending.waitingTail){jobStatus->setText(QStringLiteral("Дозапись: %1 с · общая длительность %2 с").arg(postRoll).arg(pending.seconds));refreshBuffer();QTimer::singleShot(postRoll*1000,this,[this,id]{saveReplayNow(id);});}else saveReplayNow(id);
 }
 void saveReplayNow(quint64 id){
 if(shutting||!pending.active||pending.ticket!=id)return;
 if(!obs_frontend_replay_buffer_active()){pending.active=false;jobStatus->setText(QStringLiteral("Буфер остановлен до завершения дозаписи."));refreshBuffer();return;}
 pending.waitingTail=false;jobStatus->setText(QStringLiteral("Сохранение повтора OBS…"));refreshBuffer();obs_frontend_replay_buffer_save();
 QTimer::singleShot(60000,this,[this,id]{if(pending.active&&pending.ticket==id){pending.active=false;QString reason=QStringLiteral("OBS не подтвердил сохранение повтора. Повторите вручную.");jobStatus->setText(reason);recordError(reason,QStringLiteral("Буфер OBS"));refreshBuffer();}});
 }
 void handleReplay(){
 if(shutting||!pending.active||pending.waitingTail)return;Pending p=pending;pending.active=false;QString replay=QFileInfo(lastReplay()).canonicalFilePath();
 if(replay.isEmpty()||!QFileInfo(replay).isFile()){QString reason=QStringLiteral("OBS не вернул доступный файл повтора.");jobStatus->setText(reason);recordError(reason,QStringLiteral("Буфер OBS"));refreshBuffer();return;}
 if(replay==lastReplayHandled){jobStatus->setText(QStringLiteral("Повтор уже обработан; дождитесь нового файла OBS."));refreshBuffer();return;}lastReplayHandled=replay;
 auto make=[&](QString sub,QString prefix,bool portrait){QDir d(p.folder);if(!d.mkpath(sub)){QString reason=QStringLiteral("Не удалось создать подпапку клипов.");jobStatus->setText(reason);recordError(reason,QStringLiteral("Папка"));return;}QString dst=QFileInfo(d.filePath(sub)).canonicalFilePath();if(dst.isEmpty()||!writable(dst)||!dst.startsWith(QDir::cleanPath(p.folder)+QStringLiteral("/"),Qt::CaseInsensitive)){QString reason=QStringLiteral("Подпапка клипов недоступна.");jobStatus->setText(reason);recordError(reason,QStringLiteral("Папка"));return;}ClipJob job=p.options;job.input=replay;job.folder=dst;job.prefix=prefix;job.seconds=p.seconds;job.portrait=portrait;if(!portrait){job.stacked=false;job.targetFps=0;}job.fit=p.fit;job.anchor=p.anchor;queue.enqueue(job);};
 if(p.mode==0||p.mode==2)make("VK","VK_9x16",true);if(p.mode==1||p.mode==2){make("Twitch","Twitch_original",false);if(p.extra)make("Twitch","Twitch_9x16",true);}startNext();refreshBuffer();
 }
 void startNext(){if(shutting||exporter.busy()||mediaTools.busy()||queue.isEmpty())return;activeJob=queue.dequeue();if(!exporter.start(activeJob,currentTools)){lastFailed=activeJob;haveFailed=true;QString reason=QStringLiteral("Не удалось начать экспорт. Проверьте файл и папку.");jobStatus->setText(reason);recordError(reason,QStringLiteral("Запуск экспорта"));notifyTone(false);if(!queue.isEmpty())QTimer::singleShot(0,this,[this]{startNext();});}refreshBuffer();}
 void exportFinished(const ClipResult& r){
 if(shutting)return;
 if(r.ok){
  if(activeJob.trimStartSec<0&&obs_frontend_replay_buffer_active()&&r.inputSeconds>0.)lastConfirmedReplay=r.inputSeconds;
  QString tag=activeJob.prefix.startsWith("VK")?QStringLiteral("VK 9:16"):(r.height>r.width?QStringLiteral("Twitch 9:16"):QStringLiteral("Twitch оригинал"));if(activeJob.prefix.contains("_trim"))tag+=QStringLiteral(" · монтаж");if(activeJob.prefix.contains("_copy"))tag+=QStringLiteral(" · копия");
  QJsonObject e{{"path",r.output},{"tag",tag},{"seconds",r.actualSeconds},{"width",r.width},{"height",r.height},{"bytes",double(r.bytes)},{"title",activeJob.streamTitle.left(150)},{"created",QDateTime::currentDateTime().toString(Qt::ISODate)},{"favorite",false},{"encoder",r.encoder}};
  history.prepend(e);while(history.size()>40)history.removeLast();saveConfig();renderHistory();
  QString msg=r.shortBuffer?QStringLiteral("Буфер содержал %1 с. Сохранено %2 с вместо %3 с.").arg(r.inputSeconds,0,'f',1).arg(r.actualSeconds,0,'f',1).arg(r.requestedSeconds):QStringLiteral("Готово: %1 · %2 с · %3×%4").arg(tag).arg(r.actualSeconds,0,'f',1).arg(r.width).arg(r.height);
  msg+=r.encoder=="h264_nvenc"?QStringLiteral(" · NVENC"):QStringLiteral(" · ЦП x264");if(r.hardwareFallback)msg+=QStringLiteral(" (резерв после NVENC)");jobStatus->setText(msg);notifyTone(true);
  blog(LOG_INFO,"CLIPDOCK LOCAL COMPLETE secs=%.3f requested=%d size=%dx%d audio=%d short=%d encoder=%s fallback=%d name=%s",r.actualSeconds,r.requestedSeconds,r.width,r.height,r.audioStreams,r.shortBuffer,r.encoder.toUtf8().constData(),r.hardwareFallback,QFileInfo(r.output).fileName().toUtf8().constData());
 }else{lastFailed=activeJob;haveFailed=true;jobStatus->setText(r.error);recordError(r.error,QStringLiteral("Экспорт MP4"));saveConfig();notifyTone(false);blog(LOG_WARNING,"CLIPDOCK LOCAL EXPORT FAILED");}
 refreshBuffer();if(!queue.isEmpty())QTimer::singleShot(0,this,[this]{startNext();});
 }
 QString latestPlatformPath(const QString& platform)const{
  for(const auto& v:history){auto e=v.toObject();if(!e.value("tag").toString().startsWith(platform))continue;QString path=ownedHistoryPath(e.value("path").toString());if(!path.isEmpty())return path;}return {};
 }
 void refreshPlatformHistory(){
  if(!vkLastLabel||!twitchLastLabel||!twitchFolderLabel||!vkFolderLabel)return;auto setRecent=[this](QLabel* label,const QString& platform){QString text=QStringLiteral("Последний клип: пока нет");for(const auto& v:history){auto e=v.toObject();if(!e.value("tag").toString().startsWith(platform))continue;QString path=ownedHistoryPath(e.value("path").toString());if(path.isEmpty())continue;text=QStringLiteral("Последний клип: %1 с · %2×%3").arg(e.value("seconds").toDouble(),0,'f',1).arg(e.value("width").toInt()).arg(e.value("height").toInt());label->setToolTip(QFileInfo(path).fileName());break;}label->setText(text);};setRecent(vkLastLabel,"VK");setRecent(twitchLastLabel,"Twitch");
  QString display=folder.isEmpty()?QStringLiteral("Папка не выбрана"):QDir::toNativeSeparators(QDir(folder).filePath("Twitch"));twitchFolderLabel->setDisplay(display,!folder.isEmpty());vkFolderLabel->setDisplay(folder.isEmpty()?QStringLiteral("Папка не выбрана"):QDir::toNativeSeparators(QDir(folder).filePath("VK")),!folder.isEmpty());twitchLastButton->setEnabled(!latestPlatformPath("Twitch").isEmpty());vkLastButton->setEnabled(!latestPlatformPath("VK").isEmpty());
 }
 void renderHistory(){
 if(!historyList)return;refreshPlatformHistory();QString selected=selectedHistoryRaw(),filter=historyFilter?historyFilter->currentData().toString():QStringLiteral("all"),query=historySearch?historySearch->text().trimmed():QString();
 {QSignalBlocker block(historyList);historyList->clear();for(auto v:history){auto o=v.toObject();QString path=o.value("path").toString(),tag=o.value("tag").toString(),title=o.value("title").toString(),date=o.value("created").toString().left(10);if(path.isEmpty())continue;if(date.isEmpty())date=QFileInfo(path).lastModified().date().toString(Qt::ISODate);bool fav=o.value("favorite").toBool();if(filter=="fav"&&!fav)continue;if(filter=="vk"&&!tag.startsWith("VK"))continue;if(filter=="twitch"&&!tag.startsWith("Twitch"))continue;if(!query.isEmpty()&&!(tag+" "+title+" "+date+" "+QFileInfo(path).fileName()).contains(query,Qt::CaseInsensitive))continue;
  QString label=QStringLiteral("%1%2 · %3 с · %4×%5").arg(fav?QStringLiteral("★ "):QString(),tag).arg(o.value("seconds").toDouble(),0,'f',1).arg(o.value("width").toInt()).arg(o.value("height").toInt());if(!title.isEmpty())label+=QStringLiteral(" · ")+title;auto item=new QListWidgetItem(label,historyList);item->setData(Qt::UserRole,path);item->setToolTip(date+" · "+QDir::toNativeSeparators(path));if(path==selected)historyList->setCurrentItem(item);}
  if(historyList->count()>0&&!historyList->currentItem())historyList->setCurrentRow(0);}
 historyToggle->setText(historyList->count()==history.size()?QStringLiteral("История локальных клипов (%1)").arg(history.size()):QStringLiteral("История локальных клипов (%1/%2)").arg(historyList->count()).arg(history.size()));refreshHistoryActions();
 }
 void preview(){QString p=ownedHistoryPath(selectedHistoryRaw());if(!p.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(p));else jobStatus->setText(QStringLiteral("Файл перемещён, удалён или изменён."));}

};
QPointer<ClipDock> dock;
bool exiting=false;
void frontendEvent(obs_frontend_event e,void*){if(!dock)return;if(e==OBS_FRONTEND_EVENT_EXIT)exiting=true;dock->frontend(e);}
void saveCallback(obs_data_t*,bool saving,void*){if(saving&&dock)dock->persist();}
}
MODULE_EXPORT bool obs_module_load(void){auto* parent=static_cast<QWidget*>(obs_frontend_get_main_window());if(!parent){blog(LOG_ERROR,"CLIPDOCK main window unavailable");return false;}dock=new ClipDock;if(!obs_frontend_add_dock_by_id(DockId,"ClipDock",dock.data())){delete dock.data();return false;}obs_frontend_add_event_callback(frontendEvent,nullptr);obs_frontend_add_save_callback(saveCallback,nullptr);blog(LOG_INFO,"CLIPDOCK READY version=1.0.6 native replay dock");return true;}
MODULE_EXPORT void obs_module_unload(void){if(dock)dock->shutdown();if(!exiting){obs_frontend_remove_save_callback(saveCallback,nullptr);obs_frontend_remove_event_callback(frontendEvent,nullptr);obs_frontend_remove_dock(DockId);}dock.clear();}
