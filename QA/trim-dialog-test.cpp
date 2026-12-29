#include "trim_dialog.h"
#include "clip_export.h"
#include <QApplication>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFile>
#include <QCryptographicHash>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QDebug>
#include <cmath>
#include <cstdio>
#include <limits>
int checks=0;
void ck(bool b,const char* why){if(!b)qFatal("FAIL %s",why);++checks;std::printf("PASS %s\n",why);std::fflush(stdout);}
QByteArray digest(const QString& path){QFile f(path);ck(f.open(QIODevice::ReadOnly),"fixture read");QCryptographicHash h(QCryptographicHash::Sha256);h.addData(&f);return h.result();}
int main(int argc,char** argv){QApplication a(argc,argv);ck(argc==3,"arguments");const QString p=QString::fromLocal8Bit(argv[1]);ClipTools t=ClipTools::discover(QString::fromLocal8Bit(argv[2]));ck(t.valid(),"tools");double d=0;ck(ClipTrim::parseProbe(R"({"format":{"duration":"4.123456"},"streams":[{"codec_type":"video","width":320,"height":180}]})",d)&&std::abs(d-4.123)<.0001,"actual duration floor ms");for(auto x:{"{}","not json",R"({"format":{"duration":"nan"},"streams":[{"codec_type":"video","width":320,"height":180}]})",R"({"format":{"duration":"4"},"streams":[{"codec_type":"audio"}]})"})ck(!ClipTrim::parseProbe(x,d),"invalid probe rejected");ck(ClipTrim::validRange(0,4.123,4.123),"valid range");ck(!ClipTrim::validRange(3,2,4.123),"reversed rejected");ck(!ClipTrim::validRange(-.1,1,4.123),"negative rejected");ck(!ClipTrim::validRange(0,4.124,4.123),"beyond clip rejected");ck(!ClipTrim::validRange(0,.099,4.123),"tiny rejected");ck(!ClipTrim::validRange(std::numeric_limits<double>::quiet_NaN(),1,4.123),"NaN rejected");ck(ClipTrim::frameArguments(p,.75).contains(p)&&ClipTrim::frameArguments(p,.75).contains("file,pipe"),"fixed local argv");auto before=digest(p);QTimer timer;timer.setInterval(50);int phase=0,ticks=0;QObject::connect(&timer,&QTimer::timeout,&a,[&]{++ticks;if(ticks>250)qFatal("dialog timed out");auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!modal)return;auto* b=modal->findChild<QDoubleSpinBox*>("trimBegin");auto* e=modal->findChild<QDoubleSpinBox*>("trimEnd");auto* save=modal->findChild<QPushButton*>("trimSave");auto* preview=modal->findChild<QPushButton*>("trimPreviewStart");auto* frame=modal->findChild<QLabel*>("trimFrame");if(!b||!e||!save||!preview||!frame)return;if(phase==0&&save->isEnabled()){ck(e->value()>2.9&&e->value()<3.1,"real ffprobe duration");b->setValue(2.5);e->setValue(1.0);ck(!save->isEnabled(),"UI reversed range disabled");b->setValue(.75);e->setValue(2.25);ck(save->isEnabled(),"UI valid range enabled");preview->click();phase=1;}else if(phase==1&&save->isEnabled()){ck(!frame->pixmap().isNull(),"actual extracted local frame");save->click();phase=2;}});timer.start();double b=999,e=999;ck(chooseTrim(nullptr,p,t,b,e),"modal accepted");timer.stop();ck(phase==2&&std::abs(b-.75)<.0001&&std::abs(e-2.25)<.0001,"accepted chosen range");ck(before==digest(p),"source unchanged");ck(!chooseTrim(nullptr,QStringLiteral("https://example.invalid/clip.mp4"),t,b,e),"URL rejected");std::printf("PASS checks=%d\n",checks);std::fflush(stdout);return 0;}