#include "cover_tools.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QImageReader>
#include <cmath>
#include <algorithm>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {
constexpr int MaxLog=65536;
constexpr double MaxClipSeconds=300.0;
QString canonicalExisting(const QString& path){
    QFileInfo f(path);
    if(!f.isAbsolute()||!f.isFile()||!f.isReadable()||f.symLinkTarget().startsWith("//"))return {};
    const QString p=f.canonicalFilePath();
    if(p.isEmpty()||p.startsWith("//")||p.startsWith("\\\\"))return {};
    return p;
}
void appendBounded(QByteArray& target,QByteArray bytes){
    target+=bytes;
    if(target.size()>MaxLog)target=target.right(MaxLog);
}

}
CoverTools::CoverTools(QObject* parent):QObject(parent){
#ifdef Q_OS_WIN
    proc_.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a){
        a->flags|=CREATE_NO_WINDOW|BELOW_NORMAL_PRIORITY_CLASS;
    });
#endif
    timeout_.setSingleShot(true);
    connect(&timeout_,&QTimer::timeout,this,[this]{if(!busy())return;timedOut_=true;proc_.kill();});
    connect(&proc_,&QProcess::readyReadStandardOutput,this,[this]{collect(true);});
    connect(&proc_,&QProcess::readyReadStandardError,this,[this]{collect(false);});
    connect(&proc_,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,&CoverTools::done);
    connect(&proc_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){
        if(!busy())return;
        if(e==QProcess::FailedToStart)finish(false,QStringLiteral("Не удалось запустить локальный инструмент. Проверьте путь и права доступа."));
    });
}
CoverTools::~CoverTools(){
    finished={};progress={};timeout_.stop();disconnect(&proc_,nullptr,this,nullptr);
    if(proc_.state()!=QProcess::NotRunning){proc_.kill();proc_.waitForFinished(3000);}
    temp_.reset();
}
bool CoverTools::reject(const QString& reason){
    if(finished)finished(CoverResult{false,{},reason});
    return false;
}
bool CoverTools::prepare(const QString& clip,const ClipTools& tools){
    if(busy())return false;
    cancelling_=timedOut_=false;
    clip_=canonicalExisting(clip);
    if(clip_.isEmpty())return reject(QStringLiteral("Выберите существующий локальный клип ClipDock из истории."));
    const auto ext=QFileInfo(clip_).suffix().toLower();
    if(ext!="mp4"&&ext!="mkv"&&ext!="mov")return reject(QStringLiteral("Поддерживаются только локальные клипы MP4, MKV и MOV."));
    tools_=tools;
    if(!tools_.valid())return reject(QStringLiteral("Укажите локальный FFmpeg и FFprobe в настройках."));
    temp_=std::make_unique<QTemporaryDir>(QFileInfo(clip_).dir().filePath(".clipdock-job-XXXXXX"));
    if(!temp_->isValid()){temp_.reset();return reject(QStringLiteral("Нет доступа к папке выбранного клипа."));}
    resultPath_=temp_->filePath("result.png");
    duration_=0;
    return true;
}
bool CoverTools::startCover(const QString& clip,const ClipTools& tools,double seconds){
    if(busy())return false;
    if(!std::isfinite(seconds)||seconds<0)return reject(QStringLiteral("Укажите корректное время кадра."));
    timestamp_=seconds;
    if(!prepare(clip,tools))return false;
    launch(Probe,tools_.ffprobe,{"-v","error","-protocol_whitelist","file,pipe","-show_entries","format=duration:stream=codec_type,width,height","-of","json",clip_},15000);
    return true;
}
void CoverTools::launch(Stage s,const QString& binary,const QStringList& args,int time){
    stage_=s;stdout_.clear();stderr_.clear();
    QString msg;
    if(s==Probe)msg=QStringLiteral("Проверка выбранного клипа…");
    else msg=QStringLiteral("Создание обложки из кадра…");
    proc_.setProgram(binary);proc_.setArguments(args);
    proc_.setWorkingDirectory(QFileInfo(binary).absolutePath());
    timeout_.start(time);proc_.start();
    if(progress)progress(msg);
}
void CoverTools::collect(bool standard){
    if(standard)appendBounded(stdout_,proc_.readAllStandardOutput());
    else{
        const QByteArray b=proc_.readAllStandardError();appendBounded(stderr_,b);

    }
}
void CoverTools::cancel(){
    if(!busy())return;
    cancelling_=true;proc_.kill();
    if(proc_.state()==QProcess::NotRunning)finish(false,QStringLiteral("Операция отменена."));
}
bool CoverTools::probe(QString& error){
    const auto doc=QJsonDocument::fromJson(stdout_);
    if(!doc.isObject()){error=QStringLiteral("Не удалось прочитать параметры клипа.");return false;}
    const auto o=doc.object();
    const auto v=o.value("format").toObject().value("duration");
    bool ok=false;duration_=v.isDouble()?v.toDouble():v.toString().toDouble(&ok);
    if(v.isDouble())ok=true;
    if(!ok||!std::isfinite(duration_)||duration_<=0||duration_>MaxClipSeconds){
        error=QStringLiteral("Не удалось определить длительность или клип длиннее 5 минут.");return false;
    }
    int vid=0;
    for(const auto& stream:o.value("streams").toArray()){
        const auto s=stream.toObject();const auto k=s.value("codec_type").toString();
        if(k=="video"){++vid;if(s.value("width").toInt()>8192||s.value("height").toInt()>8192){error=QStringLiteral("Слишком большое разрешение исходника.");return false;}}
    }
    if(!vid){error=QStringLiteral("В выбранном файле нет видеодорожки.");return false;}
    if(timestamp_>=duration_){error=QStringLiteral("Время кадра выходит за пределы клипа (%1 с).").arg(duration_,0,'f',2);return false;}
    return true;
}
void CoverTools::done(int code,QProcess::ExitStatus status){
    if(!busy())return;
    timeout_.stop();collect(true);collect(false);
    if(cancelling_){finish(false,QStringLiteral("Операция отменена."));return;}
    if(timedOut_){finish(false,QStringLiteral("Локальная операция превысила допустимое время. Попробуйте более короткий клип."));return;}
    if(code!=0||status!=QProcess::NormalExit){
        const auto message=QStringLiteral("FFmpeg/FFprobe не смог обработать выбранный клип.");
        finish(false,message);return;
    }
    if(stage_==Probe){
        QString error;if(!probe(error)){finish(false,error);return;}
            launch(ExtractCover,tools_.ffmpeg,{"-nostdin","-hide_banner","-loglevel","error","-y","-protocol_whitelist","file,pipe","-threads","2","-i",clip_,"-ss",QString::number(timestamp_,'f',3),"-map","0:v:0","-frames:v","1","-an","-sn","-dn","-vf","scale=w='min(4096,iw)':h='min(4096,ih)':force_original_aspect_ratio=decrease","-c:v","png","-threads","2","-compression_level","3","-pix_fmt","rgb24","-update","1",resultPath_},45000);
        return;
    }
    if(stage_==ExtractCover){
        QFileInfo f(resultPath_);bool valid=false;
        {QImageReader reader(resultPath_,"png");QSize sz=reader.size();valid=reader.canRead()&&!sz.isEmpty()&&sz.width()<=4096&&sz.height()<=4096;}
        if(!f.isFile()||f.size()<=8||f.size()>64*1024*1024||!valid){
            finish(false,QStringLiteral("Кадр отсутствует или получено некорректное изображение."));return;
        }
        finish(true,{});return;
    }
}
QString CoverTools::publish(const QString& temporary,const QString& clip,QString& error){
    QFileInfo fi(clip);const QString base=fi.completeBaseName()+QStringLiteral("-cover");
    const QString ext=".png";
    for(int i=1;i<=200;++i){
        QString dest=fi.dir().filePath(base+(i==1?QString():QStringLiteral(" (%1)").arg(i))+ext);
        // QFile::rename refuses to overwrite an existing destination, including in a race.
        if(QFileInfo::exists(dest))continue;
        if(QFile::rename(temporary,dest))return dest;
        if(!QFileInfo::exists(dest))break;
    }
    error=QStringLiteral("Не удалось сохранить новый файл рядом с клипом. Проверьте доступ и свободное место.");
    return {};
}
void CoverTools::finish(bool ok,const QString& e){
    if(!busy())return;
    timeout_.stop();
    CoverResult result;result.ok=ok;result.error=e;
    if(ok){
        result.output=publish(resultPath_,clip_,result.error);
        result.ok=!result.output.isEmpty();
    }
    temp_.reset();resultPath_.clear();stdout_.clear();stderr_.clear();
    stage_=Idle;cancelling_=timedOut_=false;
    if(finished)finished(result);
}
