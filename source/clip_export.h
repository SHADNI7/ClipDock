#pragma once
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QString>
#include <QJsonObject>
#include <QRectF>
#include <functional>
#include <memory>
struct ClipTools { QString ffmpeg,ffprobe; bool valid() const; static ClipTools discover(const QString& chosen={}); };
enum class ClipEncodeMode { Auto, CPU, NVENC };
enum class ClipAudioMode { All, Game, Mic, GameAndMic, MixAll };
struct ClipJob {
 QString input,folder,prefix; int seconds=60; bool portrait=false,fit=false; int anchor=50;
 ClipEncodeMode encoderMode=ClipEncodeMode::Auto; ClipAudioMode audioMode=ClipAudioMode::All;
 int gameTrack=1,micTrack=2; bool stacked=false,webcamTop=true;
 QRectF gameROI{0,0,100,100},webcamROI{72,0,28,28}; int webcamHeightPercent=30,verticalHeight=1920,targetFps=0;
 double trimStartSec=-1,trimEndSec=-1; QString streamTitle; bool normalizeAudio=false;
};
struct ClipResult {
 bool ok=false,shortBuffer=false; QString output,error; double inputSeconds=0,actualSeconds=0; int requestedSeconds=0,width=0,height=0,audioStreams=0; qint64 bytes=0;
 QString encoder; bool hardwareFallback=false; double frameRate=0,requestedExactSeconds=0;
};
class ClipExporter final : public QObject {
public:
 explicit ClipExporter(QObject* parent=nullptr); ~ClipExporter() override;
 bool busy()const{return stage!=Idle;} bool start(const ClipJob&,const ClipTools&); void cancel();
 std::function<void(int,QString)> progress; std::function<void(const ClipResult&)> finished;
 static QStringList encodeArguments(const ClipJob&,double available,const QString& output,const QString& encoder=QStringLiteral("libx264"),int sourceAudio=0,double sourceFps=0);
 static bool durationAllowed(int seconds);static qint64 estimatedOutputSpace(const ClipJob&,double available,qint64 inputBytes,int width,int height,double fps);
private:
 enum Stage {Idle,Probe,Encode,Verify};Stage stage=Idle;QProcess proc;ClipTools tools;ClipJob job;ClipResult result;QByteArray stdoutData,stderrData,progressBuffer;std::unique_ptr<QTemporaryDir> tempDir;QString tempPath;bool cancelling=false;int sourceAudio=0,expectedAudio=0,sourceWidth=0,sourceHeight=0;double sourceFps=0;QString activeEncoder;
 void launch(Stage,const QString&,const QStringList&);void launchEncode();bool fallbackToCPU();void readStdout();void readStderr();void done(int,QProcess::ExitStatus);void finish(bool,const QString& error=QString());
 static bool inspect(const QByteArray&,double&,int&,int&,int&,QString* videoCodec=nullptr,double* fps=nullptr); static QString uniqueFile(const ClipJob&);
};
