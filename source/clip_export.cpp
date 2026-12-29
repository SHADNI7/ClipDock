#include "clip_export.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStorageInfo>
#include <limits>
#include <QCoreApplication>
#include <QStringList>
#include <QDateTime>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonArray>
#include <QTimer>
#include <QRegularExpression>
#include <QtMath>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
bool ClipTools::valid()const{return QFileInfo(ffmpeg).isFile()&&QFileInfo(ffprobe).isFile()&&QFileInfo(ffmpeg).isAbsolute()&&QFileInfo(ffprobe).isAbsolute();}
ClipTools ClipTools::discover(const QString& chosen){
 auto validate=[](const QString& path)->ClipTools{
  if(path.isEmpty())return {};
  QFileInfo a(path);if(!a.isAbsolute()||!a.isFile())return {};
  if(a.fileName().compare(QStringLiteral("ffmpeg.exe"),Qt::CaseInsensitive)!=0&&a.fileName().compare(QStringLiteral("ffmpeg"),Qt::CaseInsensitive)!=0)return {};
  QFileInfo b(a.dir().filePath(QStringLiteral("ffprobe.exe")));if(!b.isFile())b=QFileInfo(a.dir().filePath(QStringLiteral("ffprobe")));
  if(!b.isFile()){const QDir canonical=QFileInfo(a.canonicalFilePath()).dir();b=QFileInfo(canonical.filePath(QStringLiteral("ffprobe.exe")));if(!b.isFile())b=QFileInfo(canonical.filePath(QStringLiteral("ffprobe")));}
  if(!b.isFile())return {};return {a.canonicalFilePath(),b.canonicalFilePath()};
 };
 if(!chosen.isEmpty()){auto t=validate(chosen);if(t.valid())return t;}
 // Only trusted explicit, PATH, or limited standard/install-relative candidates; no recursive drive scan,
 // automatic download, package install, current-working-directory lookup or shell command.
 QStringList candidates;for(const QString& dir:qEnvironmentVariable("PATH").split(QDir::listSeparator(),Qt::SkipEmptyParts)){QString clean=dir.trimmed();if(clean.startsWith('"')&&clean.endsWith('"'))clean=clean.mid(1,clean.size()-2);QDir d(clean);if(d.isAbsolute()){candidates<<d.filePath(QStringLiteral("ffmpeg.exe"))<<d.filePath(QStringLiteral("ffmpeg"));}}
 const QDir app(QCoreApplication::applicationDirPath());
 candidates<<app.filePath(QStringLiteral("ffmpeg.exe"))<<app.filePath(QStringLiteral("ffmpeg/bin/ffmpeg.exe"))<<app.filePath(QStringLiteral("../../data/obs-plugins/clip-dock/bin/ffmpeg.exe"));
 for(const QString& root:{qEnvironmentVariable("ProgramFiles"),qEnvironmentVariable("LOCALAPPDATA"),qEnvironmentVariable("ProgramData"),qEnvironmentVariable("SystemDrive")+QStringLiteral("/")}){
  if(root.isEmpty()||root=="/"||!QDir(root).isAbsolute())continue;QDir d(root);candidates<<d.filePath(QStringLiteral("ffmpeg/bin/ffmpeg.exe"))<<d.filePath(QStringLiteral("Microsoft/WinGet/Links/ffmpeg.exe"));
 }
 candidates.removeDuplicates();for(const auto& path:candidates){auto t=validate(QDir::cleanPath(path));if(t.valid())return t;}return {};
}
ClipExporter::ClipExporter(QObject* parent):QObject(parent){
 proc.setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_WIN
 proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a){a->flags|=CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS;});
#endif
 connect(&proc,&QProcess::readyReadStandardOutput,this,[this]{readStdout();});connect(&proc,&QProcess::readyReadStandardError,this,[this]{readStderr();});
 connect(&proc,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this](int ec,QProcess::ExitStatus st){done(ec,st);});
 connect(&proc,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart&&busy())finish(false,QStringLiteral("Не удалось запустить FFmpeg/FFprobe."));});
}
ClipExporter::~ClipExporter(){finished={};progress={};if(proc.state()!=QProcess::NotRunning){proc.kill();proc.waitForFinished(1500);}tempDir.reset();}
bool ClipExporter::durationAllowed(int seconds){return seconds==15||seconds==30||seconds==45||seconds==60||seconds==90||seconds==120||seconds==150||seconds==175;}
static QStringList probeArgs(const QString& path){return {QStringLiteral("-v"),QStringLiteral("error"),QStringLiteral("-show_entries"),QStringLiteral("format=duration:stream=codec_type,codec_name,width,height,duration,avg_frame_rate,r_frame_rate"),QStringLiteral("-of"),QStringLiteral("json"),path};}
bool ClipExporter::start(const ClipJob& j,const ClipTools& t){
 if(busy()||((j.trimStartSec==-1&&j.trimEndSec==-1)&&!durationAllowed(j.seconds))||!t.valid()||!QFileInfo(j.input).isFile()||!QFileInfo(j.folder).isDir())return false;
 job=j;tools=t;result={};result.requestedSeconds=j.seconds;cancelling=false;sourceAudio=expectedAudio=sourceWidth=sourceHeight=0;sourceFps=0;activeEncoder=(j.encoderMode==ClipEncodeMode::CPU)?QStringLiteral("libx264"):QStringLiteral("h264_nvenc");
 tempDir=std::make_unique<QTemporaryDir>(QDir(j.folder).filePath(QStringLiteral(".clipdock-export-XXXXXX")));if(!tempDir->isValid()){tempDir.reset();return false;}
 tempPath=QDir(tempDir->path()).filePath(QStringLiteral("clip.mp4"));launch(Probe,tools.ffprobe,probeArgs(job.input));return true;
}
void ClipExporter::launch(Stage s,const QString& exe,const QStringList& args){stage=s;stdoutData.clear();stderrData.clear();progressBuffer.clear();if(progress)progress(s==Probe?0:s==Verify?97:1,s==Probe?QStringLiteral("Анализ буфера…"):s==Verify?QStringLiteral("Проверка MP4…"):QStringLiteral("Экспорт MP4…"));proc.start(exe,args,QIODevice::ReadOnly);}
void ClipExporter::readStdout(){QByteArray b=proc.readAllStandardOutput();if(stage==Encode){progressBuffer+=b;while(true){auto n=progressBuffer.indexOf('\n');if(n<0)break;auto l=progressBuffer.left(n).trimmed();progressBuffer.remove(0,n+1);if(l.startsWith("out_time_us=")){bool ok=false;double us=l.mid(12).toDouble(&ok);if(ok&&progress){double dur=result.requestedExactSeconds;progress(qBound(1,int(95*us/1000000.0/qMax(dur,.01)),95),QStringLiteral("Экспорт MP4…"));}}}if(progressBuffer.size()>4096)progressBuffer.clear();}else{stdoutData+=b;if(stdoutData.size()>1024*1024){proc.kill();}}}
void ClipExporter::readStderr(){stderrData+=proc.readAllStandardError();if(stderrData.size()>4096)stderrData=stderrData.right(4096);}
namespace {
bool hasTrim(const ClipJob& j){return j.trimStartSec!=-1||j.trimEndSec!=-1;}
bool validTrim(const ClipJob& j,double available){return !hasTrim(j)||(qIsFinite(j.trimStartSec)&&qIsFinite(j.trimEndSec)&&j.trimStartSec>=0&&j.trimEndSec>j.trimStartSec&&j.trimEndSec<=available+.0001);}
double clipStart(const ClipJob& j,double available){return hasTrim(j)?j.trimStartSec:qMax(0.,available-j.seconds);}
double clipLength(const ClipJob& j,double available){return hasTrim(j)?j.trimEndSec-j.trimStartSec:qMin(available,double(j.seconds));}
int actualWidth(const ClipJob& j){return j.verticalHeight==1280?720:1080;}
int actualHeight(const ClipJob& j){return j.verticalHeight==1280?1280:1920;}
bool validROI(const QRectF& r,int w,int h){return qIsFinite(r.x())&&qIsFinite(r.y())&&qIsFinite(r.width())&&qIsFinite(r.height())&&r.x()>=0&&r.y()>=0&&r.width()>=1&&r.height()>=1&&r.x()+r.width()<=100.0001&&r.y()+r.height()<=100.0001&&w*r.width()/100>=2&&h*r.height()/100>=2;}
QString num(double n){return QString::number(n,'f',6);}
QString roiFilter(const QRectF& r){return QStringLiteral("crop=trunc(iw*%1/2)*2:trunc(ih*%2/2)*2:trunc(iw*%3/2)*2:trunc(ih*%4/2)*2").arg(num(r.width()/100),num(r.height()/100),num(r.x()/100),num(r.y()/100));}
QString scaleFilter(int w,int h,bool fit,int anchor){const QString sz=QStringLiteral("%1:%2").arg(w).arg(h);if(fit)return QStringLiteral("scale=%1:force_original_aspect_ratio=decrease:force_divisible_by=2,pad=%1:(ow-iw)/2:(oh-ih)/2:color=black,setsar=1").arg(sz);return QStringLiteral("scale=%1:force_original_aspect_ratio=increase:force_divisible_by=2,crop=%1:(iw-ow)*%2:(ih-oh)/2,setsar=1").arg(sz,QString::number(qBound(0,anchor,100)/100.0,'f',3));}
QString fpsFilter(const ClipJob& j,double fps){return (j.targetFps==30||j.targetFps==60)&&fps>j.targetFps+.05?QStringLiteral(",fps=%1").arg(j.targetFps):QString();}
int audioCount(const ClipJob& j,int n){auto ok=[&](int a){return a>=1&&a<=n;};switch(j.audioMode){case ClipAudioMode::All:return n;case ClipAudioMode::Game:return ok(j.gameTrack)?1:-1;case ClipAudioMode::Mic:return ok(j.micTrack)?1:-1;case ClipAudioMode::GameAndMic:return ok(j.gameTrack)&&ok(j.micTrack)&&j.gameTrack!=j.micTrack?2:-1;case ClipAudioMode::MixAll:return n>0?1:-1;}return -1;}
double parseRate(const QJsonValue& val){const auto s=val.toString();const auto parts=s.split('/');bool ok=false;double a=parts.value(0).toDouble(&ok),b=parts.size()==2?parts.value(1).toDouble():1.;return ok&&qIsFinite(a)&&qIsFinite(b)&&a>0&&b>0?a/b:0.;}
}
qint64 ClipExporter::estimatedOutputSpace(const ClipJob& j,double available,qint64 inputBytes,int width,int height,double fps){
 // This is a conservative planning bound, not a promise of final compressed bitrate.
 if(!qIsFinite(available)||available<=0||width<=0||height<=0||inputBytes<0||!validTrim(j,available))return 0;
 const double length=clipLength(j,available);const double outPixels=j.portrait?double(actualWidth(j))*actualHeight(j):double(width)*height,srcPixels=double(width)*height;
 const double sourceEstimate=double(inputBytes)/available*length*qBound(.35,outPixels/srcPixels,4.0)*2.1;
 double effectiveFPS=fps>0?qBound(1.,fps,120.):60.;if(j.targetFps==30||j.targetFps==60)effectiveFPS=qMin(effectiveFPS,double(j.targetFps));
 const double planningRate=25e6/8.0*qBound(.15,(outPixels/(1920.*1080.))*(effectiveFPS/60.),8.0);
 const double required=qMax(sourceEstimate,length*planningRate)+64.*1024*1024;
 return qint64(qMin(required,double(std::numeric_limits<qint64>::max()/2)));
}
bool ClipExporter::inspect(const QByteArray& json,double& seconds,int& w,int& h,int& aud,QString* videoCodec,double* fps){
 QJsonParseError err;auto root=QJsonDocument::fromJson(json,&err).object();if(err.error!=QJsonParseError::NoError)return false;bool ok=false;seconds=root.value(QStringLiteral("format")).toObject().value(QStringLiteral("duration")).toString().toDouble(&ok);if(!ok)seconds=root.value(QStringLiteral("format")).toObject().value(QStringLiteral("duration")).toDouble();w=h=aud=0;if(fps)*fps=0;
 for(auto v:root.value(QStringLiteral("streams")).toArray()){auto s=v.toObject();auto type=s.value(QStringLiteral("codec_type")).toString();if(type==QStringLiteral("video")&&w==0){w=s.value(QStringLiteral("width")).toInt();h=s.value(QStringLiteral("height")).toInt();if(videoCodec)*videoCodec=s.value(QStringLiteral("codec_name")).toString();if(fps){*fps=parseRate(s.value(QStringLiteral("avg_frame_rate")));if(*fps<=0)*fps=parseRate(s.value(QStringLiteral("r_frame_rate")));}}else if(type==QStringLiteral("audio"))++aud;}
 return qIsFinite(seconds)&&seconds>0&&seconds<86400&&w>0&&h>0;
}
QStringList ClipExporter::encodeArguments(const ClipJob& j,double available,const QString& output,const QString& encoder,int sourceAudio,double sourceFps){
 if(!validTrim(j,available))return {};
 const double length=clipLength(j,available),start=clipStart(j,available);const int w=actualWidth(j),h=actualHeight(j);
 QString vf=QStringLiteral("scale=trunc(iw/2)*2:trunc(ih/2)*2,setsar=1");if(j.portrait)vf=scaleFilter(w,h,j.fit,j.anchor);vf+=fpsFilter(j,sourceFps);
 QStringList graphs,maps;const bool stack=j.portrait&&j.stacked;
 if(stack){const int camH=qBound(2,int(h*qBound(15,j.webcamHeightPercent,50)/100.0/2)*2,h-2),gameH=h-camH;
  graphs<<QStringLiteral("[0:v:0]split=2[gsrc][csrc]")<<QStringLiteral("[gsrc]%1,%2[g]").arg(roiFilter(j.gameROI),scaleFilter(w,gameH,j.fit,j.anchor))<<QStringLiteral("[csrc]%1,%2[c]").arg(roiFilter(j.webcamROI),scaleFilter(w,camH,false,50))<<QStringLiteral("%1vstack=inputs=2%2[vout]").arg(j.webcamTop?QStringLiteral("[c][g]"):QStringLiteral("[g][c]"),fpsFilter(j,sourceFps));maps<<QStringLiteral("-map")<<QStringLiteral("[vout]");
 }else maps<<QStringLiteral("-map")<<QStringLiteral("0:v:0");
 const QString normalization=QStringLiteral("loudnorm=I=-16:TP=-1.5:LRA=11,aresample=48000,alimiter=limit=0.84:level=false:latency=true");
 const auto selected=[&](int a){maps<<QStringLiteral("-map")<<QStringLiteral("0:a:%1").arg(a-1);};
 switch(j.audioMode){case ClipAudioMode::All:maps<<QStringLiteral("-map")<<QStringLiteral("0:a?");break;case ClipAudioMode::Game:selected(j.gameTrack);break;case ClipAudioMode::Mic:selected(j.micTrack);break;case ClipAudioMode::GameAndMic:selected(j.gameTrack);selected(j.micTrack);break;case ClipAudioMode::MixAll:{if(sourceAudio<=1){selected(1);break;}QString ins;for(int a=0;a<sourceAudio;++a)ins+=QStringLiteral("[0:a:%1]").arg(a);graphs<<ins+QStringLiteral("amix=inputs=%1:duration=longest:normalize=1").arg(sourceAudio)+(j.normalizeAudio?QStringLiteral(",")+normalization:QString())+QStringLiteral("[aout]");maps<<QStringLiteral("-map")<<QStringLiteral("[aout]");break;}}
 QStringList args{QStringLiteral("-hide_banner"),QStringLiteral("-nostdin"),QStringLiteral("-loglevel"),QStringLiteral("error"),QStringLiteral("-n"),QStringLiteral("-ss"),num(start),QStringLiteral("-threads"),QStringLiteral("2"),QStringLiteral("-i"),j.input,QStringLiteral("-t"),num(length)};
 if(!graphs.isEmpty())args<<QStringLiteral("-filter_complex_threads")<<QStringLiteral("2")<<QStringLiteral("-filter_complex")<<graphs.join(';');args<<maps;
 if(!stack)args<<QStringLiteral("-vf")<<vf<<QStringLiteral("-filter_threads")<<QStringLiteral("2");if(j.normalizeAudio&&sourceAudio>0&&!(j.audioMode==ClipAudioMode::MixAll&&sourceAudio>1))args<<QStringLiteral("-af")<<normalization;args<<QStringLiteral("-c:v");
 if(encoder==QStringLiteral("h264_nvenc"))args<<QStringLiteral("h264_nvenc")<<QStringLiteral("-preset")<<QStringLiteral("p4")<<QStringLiteral("-tune")<<QStringLiteral("hq")<<QStringLiteral("-rc")<<QStringLiteral("vbr")<<QStringLiteral("-cq")<<QStringLiteral("20")<<QStringLiteral("-b:v")<<QStringLiteral("0");
 else args<<QStringLiteral("libx264")<<QStringLiteral("-preset")<<QStringLiteral("veryfast")<<QStringLiteral("-crf")<<QStringLiteral("20")<<QStringLiteral("-threads")<<QStringLiteral("4");
 args<<QStringLiteral("-pix_fmt")<<QStringLiteral("yuv420p")<<QStringLiteral("-fps_mode")<<QStringLiteral("passthrough")<<QStringLiteral("-c:a")<<QStringLiteral("aac")<<QStringLiteral("-b:a")<<QStringLiteral("160k")<<QStringLiteral("-movflags")<<QStringLiteral("+faststart")<<QStringLiteral("-progress")<<QStringLiteral("pipe:1")<<QStringLiteral("-nostats")<<output;return args;
}
void ClipExporter::launchEncode(){
 result.encoder=activeEncoder;
 launch(Encode,tools.ffmpeg,encodeArguments(job,result.inputSeconds,tempPath,activeEncoder,sourceAudio,sourceFps));
 if(progress)progress(1,result.hardwareFallback?QStringLiteral("NVENC недоступен. Экспорт на ЦП:"):activeEncoder==QStringLiteral("h264_nvenc")?QStringLiteral("Экспорт MP4 · NVIDIA NVENC:"):QStringLiteral("Экспорт MP4 · ЦП:"));
}
bool ClipExporter::fallbackToCPU(){
 // Only one retry and only for failed hardware encoding/verification; user cancellation never retries.
 if(cancelling||activeEncoder!=QStringLiteral("h264_nvenc")||result.hardwareFallback)return false;
 if(QFileInfo::exists(tempPath)&&!QFile::remove(tempPath))return false;
 result.hardwareFallback=true;activeEncoder=QStringLiteral("libx264");launchEncode();return true;
}
QString ClipExporter::uniqueFile(const ClipJob& j){
 QString prefix=j.prefix;prefix.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")));prefix=prefix.left(24);if(prefix.isEmpty())prefix=QStringLiteral("ClipDock");
 QString title=j.streamTitle.normalized(QString::NormalizationForm_C); title.replace(QRegularExpression(QStringLiteral("[\\x{0000}-\\x{001F}\\x{007F}<>:\"/\\\\|?*]")),QStringLiteral("_"));title=title.trimmed();title.remove(QRegularExpression(QStringLiteral("[ .]+$")));title=title.left(72);if(!title.isEmpty()&&title.at(title.size()-1).isHighSurrogate())title.chop(1);title=title.trimmed();title.remove(QRegularExpression(QStringLiteral("[ .]+$")));if(QRegularExpression(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\.|$)"),QRegularExpression::CaseInsensitiveOption).match(title).hasMatch())title.prepend('_');
 for(int i=0;i<32;++i){auto n=prefix+QStringLiteral("_")+QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"))+(title.isEmpty()?QString():QStringLiteral("_")+title)+QStringLiteral("_")+QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)+QStringLiteral(".mp4");auto p=QDir(j.folder).filePath(n);if(!QFileInfo::exists(p))return p;}return {};
}
void ClipExporter::done(int ec,QProcess::ExitStatus st){if(stage==Idle)return;readStdout();readStderr();if(cancelling){finish(false,QStringLiteral("Экспорт отменён."));return;}if(ec!=0||st!=QProcess::NormalExit){if((stage==Encode||stage==Verify)&&fallbackToCPU())return;finish(false,QStringLiteral("FFmpeg/FFprobe завершился с ошибкой. Проверьте буфер и FFmpeg."));return;}
 if(stage==Probe){int w,h,a;double s,fps=0;if(!inspect(stdoutData,s,w,h,a,nullptr,&fps)){finish(false,QStringLiteral("Replay Buffer не содержит доступного видео."));return;}
  if(!validTrim(job,s)){finish(false,QStringLiteral("Неверные границы обрезки: выберите диапазон внутри исходной записи."));return;}
  if(job.targetFps!=0&&job.targetFps!=30&&job.targetFps!=60){finish(false,QStringLiteral("Допустимая частота кадров: исходная, 30 или 60."));return;}
  if(job.portrait&&(job.verticalHeight!=1920&&job.verticalHeight!=1280)){finish(false,QStringLiteral("Допустимые вертикальные размеры: 1080×1920 или 720×1280."));return;}
  if(job.portrait&&job.stacked&&(!validROI(job.gameROI,w,h)||!validROI(job.webcamROI,w,h)||job.webcamHeightPercent<15||job.webcamHeightPercent>50)){finish(false,QStringLiteral("Проверьте области игры/камеры и долю камеры (15–50%)."));return;}
  sourceAudio=a;expectedAudio=audioCount(job,a);if(expectedAudio<0){finish(false,QStringLiteral("Выбранные аудиодорожки недоступны в записи. Проверьте номера дорожек OBS."));return;}
  const qint64 required=estimatedOutputSpace(job,s,QFileInfo(job.input).size(),w,h,fps);QStorageInfo storage(job.folder);storage.refresh();if(required<=0||!storage.isValid()||!storage.isReady()||storage.bytesAvailable()<0){finish(false,QStringLiteral("Не удалось проверить свободное место в папке сохранения."));return;}if(storage.bytesAvailable()<required){finish(false,QStringLiteral("Недостаточно места в папке сохранения. Для экспорта рекомендуется не менее %1 МБ свободного места.").arg((required+1048575)/1048576));return;}result.inputSeconds=s;sourceWidth=w;sourceHeight=h;sourceFps=fps;result.requestedExactSeconds=clipLength(job,s);result.shortBuffer=!hasTrim(job)&&s+0.25<job.seconds;launchEncode();return;}
 if(stage==Encode){if(!QFileInfo(tempPath).isFile()){if(fallbackToCPU())return;finish(false,QStringLiteral("Файл MP4 не создан."));return;}launch(Verify,tools.ffprobe,probeArgs(tempPath));return;}
 if(stage==Verify){double s,fps=0;int w,h,a;QString videoCodec;const int ew=job.portrait?actualWidth(job):sourceWidth/2*2,eh=job.portrait?actualHeight(job):sourceHeight/2*2;
  if(!inspect(stdoutData,s,w,h,a,&videoCodec,&fps)||videoCodec!=QStringLiteral("h264")||a!=expectedAudio||w!=ew||h!=eh||qAbs(s-result.requestedExactSeconds)>0.75||(job.targetFps>0&&fps>job.targetFps+1.0)||(sourceFps>0&&fps>sourceFps+1.0)){if(fallbackToCPU())return;finish(false,QStringLiteral("Проверка длительности, размеров, кадров или аудиодорожек MP4 не пройдена."));return;}
  result.actualSeconds=s;result.width=w;result.height=h;result.audioStreams=a;result.frameRate=fps;auto target=uniqueFile(job);if(target.isEmpty()||!QFile::rename(tempPath,target)){finish(false,QStringLiteral("Не удалось безопасно сохранить MP4 в выбранную папку."));return;}result.output=QFileInfo(target).absoluteFilePath();result.bytes=QFileInfo(target).size();finish(true);}
}
void ClipExporter::finish(bool ok,const QString& error){if(stage==Idle)return;stage=Idle;result.ok=ok;result.error=error;tempDir.reset();tempPath.clear();auto r=result;if(progress)progress(ok?100:0,ok?QStringLiteral("Готово"):error);if(finished)finished(r);}
void ClipExporter::cancel(){if(!busy())return;cancelling=true;if(proc.state()!=QProcess::NotRunning)proc.kill();else finish(false,QStringLiteral("Экспорт отменён."));}