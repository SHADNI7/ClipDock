#include "trim_dialog.h"
#include "clip_export.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>
#include <cmath>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace ClipTrim {
QStringList probeArguments(const QString& path){return {QStringLiteral("-v"),QStringLiteral("error"),QStringLiteral("-protocol_whitelist"),QStringLiteral("file,pipe"),QStringLiteral("-show_entries"),QStringLiteral("format=duration:stream=codec_type,width,height"),QStringLiteral("-of"),QStringLiteral("json"),path};}
QStringList frameArguments(const QString& path,double timestamp){return {QStringLiteral("-nostdin"),QStringLiteral("-v"),QStringLiteral("error"),QStringLiteral("-protocol_whitelist"),QStringLiteral("file,pipe"),QStringLiteral("-threads"),QStringLiteral("1"),QStringLiteral("-ss"),QString::number(timestamp,'f',3),QStringLiteral("-i"),path,QStringLiteral("-map"),QStringLiteral("0:v:0"),QStringLiteral("-frames:v"),QStringLiteral("1"),QStringLiteral("-an"),QStringLiteral("-sn"),QStringLiteral("-dn"),QStringLiteral("-vf"),QStringLiteral("scale=480:270:force_original_aspect_ratio=decrease:force_divisible_by=2"),QStringLiteral("-threads"),QStringLiteral("1"),QStringLiteral("-f"),QStringLiteral("image2pipe"),QStringLiteral("-c:v"),QStringLiteral("png"),QStringLiteral("pipe:1")};}
bool parseProbe(const QByteArray& data,double& duration){QJsonParseError err;auto root=QJsonDocument::fromJson(data,&err).object();if(err.error!=QJsonParseError::NoError)return false;const auto value=root.value(QStringLiteral("format")).toObject().value(QStringLiteral("duration"));bool ok=false;double d=value.isString()?value.toString().toDouble(&ok):value.toDouble(-1);if(value.isDouble())ok=true;bool video=false;for(auto v:root.value(QStringLiteral("streams")).toArray()){auto s=v.toObject();if(s.value(QStringLiteral("codec_type")).toString()==QStringLiteral("video")&&s.value(QStringLiteral("width")).toInt()>0&&s.value(QStringLiteral("height")).toInt()>0)video=true;}if(!ok||!video||!std::isfinite(d)||d<MinimumSeconds||d>=86400)return false;duration=std::floor(d*1000)/1000.;return duration>=MinimumSeconds;}
bool validRange(double start,double end,double duration){return std::isfinite(start)&&std::isfinite(end)&&std::isfinite(duration)&&duration>=MinimumSeconds&&start>=0&&end<=duration+1e-8&&end-start>=MinimumSeconds-1e-8;}
}
namespace {
class Dialog final:public QDialog{
 const QString path;const ClipTools tools;double duration=0;QProcess proc;QTimer timeout;QByteArray out;bool overflow=false;enum Task{Idle,Probe,Frame} task=Idle;
 QLabel *meta,*status,*frame;QDoubleSpinBox *begin,*finish;QPushButton *showBegin,*showEnd,*save;QDialogButtonBox* buttons;
public:
 Dialog(QWidget* parent,QString file,ClipTools t):QDialog(parent),path(std::move(file)),tools(std::move(t)){
 setObjectName(QStringLiteral("clipTrimDialog"));setWindowTitle(QStringLiteral("Обрезать клип"));setModal(true);resize(500,400);setMinimumWidth(420);
 auto* layout=new QVBoxLayout(this);layout->setSpacing(9);
 auto* title=new QLabel(QFileInfo(path).fileName(),this);title->setWordWrap(true);title->setTextFormat(Qt::PlainText);layout->addWidget(title);
 meta=new QLabel(QStringLiteral("Проверка фактической длительности…"),this);meta->setObjectName(QStringLiteral("trimDuration"));layout->addWidget(meta);
 auto* form=new QFormLayout;begin=new QDoubleSpinBox(this);finish=new QDoubleSpinBox(this);begin->setObjectName(QStringLiteral("trimBegin"));finish->setObjectName(QStringLiteral("trimEnd"));for(auto* box:{begin,finish}){box->setDecimals(3);box->setSuffix(QStringLiteral(" с"));box->setRange(0,0);box->setSingleStep(.25);box->setKeyboardTracking(false);box->setEnabled(false);}form->addRow(QStringLiteral("Начало"),begin);form->addRow(QStringLiteral("Конец"),finish);layout->addLayout(form);
 auto* row=new QHBoxLayout;showBegin=new QPushButton(QStringLiteral("Кадр начала"),this);showEnd=new QPushButton(QStringLiteral("Кадр конца"),this);showBegin->setObjectName(QStringLiteral("trimPreviewStart"));showEnd->setObjectName(QStringLiteral("trimPreviewEnd"));row->addWidget(showBegin);row->addWidget(showEnd);layout->addLayout(row);
 frame=new QLabel(QStringLiteral("Предпросмотр по запросу"),this);frame->setObjectName(QStringLiteral("trimFrame"));frame->setAlignment(Qt::AlignCenter);frame->setMinimumSize(320,180);frame->setStyleSheet(QStringLiteral("QLabel{background:#12181e;border:1px solid #35424c;border-radius:8px;color:#a9b5c1;}"));layout->addWidget(frame,1);
 status=new QLabel(QStringLiteral("Исходный MP4 не изменится. Будет сохранена новая копия."),this);status->setObjectName(QStringLiteral("trimStatus"));status->setWordWrap(true);layout->addWidget(status);
 buttons=new QDialogButtonBox(QDialogButtonBox::Cancel,this);save=buttons->addButton(QStringLiteral("Сохранить копию"),QDialogButtonBox::AcceptRole);save->setObjectName(QStringLiteral("trimSave"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Отмена"));layout->addWidget(buttons);
 connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);connect(save,&QPushButton::clicked,this,[this]{if(ClipTrim::validRange(begin->value(),finish->value(),duration)&&task==Idle)accept();});
 for(auto* box:{begin,finish})connect(box,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this]{updateButtons();});
 connect(showBegin,&QPushButton::clicked,this,[this]{preview(begin->value());});connect(showEnd,&QPushButton::clicked,this,[this]{preview(finish->value());});
 proc.setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_WIN
 proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a){a->flags|=CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS;});
#endif
 connect(&proc,&QProcess::readyReadStandardOutput,this,[this]{read();});connect(&proc,&QProcess::readyReadStandardError,this,[this]{proc.readAllStandardError();});
 connect(&proc,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int ec,QProcess::ExitStatus st){complete(ec==0&&st==QProcess::NormalExit);});
 connect(&proc,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart)complete(false);});timeout.setSingleShot(true);connect(&timeout,&QTimer::timeout,this,[this]{overflow=true;proc.kill();});
 updateButtons();QTimer::singleShot(0,this,[this]{launch(Probe,tools.ffprobe,ClipTrim::probeArguments(path));});
 }
 ~Dialog() override {timeout.stop();proc.disconnect(this);if(proc.state()!=QProcess::NotRunning){proc.kill();proc.waitForFinished(1000);}}
 double from()const{return begin->value();}double to()const{return finish->value();}
private:
 void updateButtons(){const bool available=duration>=ClipTrim::MinimumSeconds;const bool idle=task==Idle;begin->setEnabled(available&&idle);finish->setEnabled(available&&idle);showBegin->setEnabled(available&&idle);showEnd->setEnabled(available&&idle);save->setEnabled(available&&idle&&ClipTrim::validRange(begin->value(),finish->value(),duration));if(available&&idle){if(save->isEnabled())status->setText(QStringLiteral("Длительность копии: %1 с. Исходный MP4 останется без изменений.").arg(finish->value()-begin->value(),0,'f',3));else status->setText(QStringLiteral("Конец должен быть позже начала минимум на 0,1 с."));}}
 void launch(Task next,const QString& program,const QStringList& args){if(task!=Idle)return;task=next;out.clear();overflow=false;updateButtons();timeout.start(next==Probe?12000:15000);proc.start(program,args,QIODevice::ReadOnly);}
 void read(){auto data=proc.readAllStandardOutput();const qsizetype limit=task==Frame?4*1024*1024:256*1024;if(out.size()+data.size()>limit){overflow=true;proc.kill();return;}out+=data;}
 void preview(double t){if(task!=Idle||duration<=0)return;const double requested=qBound(0.,t,qMax(0.,duration-.050));frame->setPixmap(QPixmap());frame->setText(QStringLiteral("Получение кадра…"));launch(Frame,tools.ffmpeg,ClipTrim::frameArguments(path,requested));}
 void complete(bool ok){if(task==Idle)return;read();timeout.stop();const Task previous=task;task=Idle;ok=ok&&!overflow;if(previous==Probe){if(!ok||!ClipTrim::parseProbe(out,duration)){duration=0;meta->setText(QStringLiteral("Не удалось определить длительность MP4."));status->setText(QStringLiteral("Проверьте файл и настройки FFmpeg."));}else{begin->setRange(0,duration);finish->setRange(0,duration);begin->setValue(0);finish->setValue(duration);meta->setText(QStringLiteral("Файл: %1 с").arg(duration,0,'f',3));}}else if(previous==Frame){QImage image=ok?QImage::fromData(out,"PNG"):QImage();if(image.isNull()||image.width()>480||image.height()>270){frame->setText(QStringLiteral("Кадр недоступен. Выберите другое время."));}else{frame->setPixmap(QPixmap::fromImage(image).scaled(frame->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));}}
 out.clear();updateButtons();}
};
}
bool chooseTrim(QWidget* parent,const QString& path,const ClipTools& tools,double& start,double& end){QFileInfo file(path);if(!tools.valid()||!file.isAbsolute()||!file.isFile()||file.isSymLink()||file.suffix().compare(QStringLiteral("mp4"),Qt::CaseInsensitive)!=0||file.canonicalFilePath().isEmpty())return false;Dialog dialog(parent,file.canonicalFilePath(),tools);if(dialog.exec()!=QDialog::Accepted)return false;start=dialog.from();end=dialog.to();return true;}