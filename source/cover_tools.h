#pragma once
#include "clip_export.h"
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QString>
#include <functional>
#include <memory>

struct CoverResult {
    bool ok=false;
    QString output,error;
};
class CoverTools final: public QObject {
public:
    explicit CoverTools(QObject* parent=nullptr);
    ~CoverTools() override;
    bool busy()const{return stage_!=Idle;}
    bool startCover(const QString& clip,const ClipTools& tools,double seconds);
    void cancel();
    std::function<void(const QString&)> progress;
    std::function<void(const CoverResult&)> finished;
private:
    enum Stage{Idle,Probe,ExtractCover};
    Stage stage_=Idle;
    bool cancelling_=false,timedOut_=false;
    double timestamp_=0,duration_=0;
    QProcess proc_;
    QTimer timeout_;
    ClipTools tools_;
    QString clip_,resultPath_;
    QByteArray stdout_,stderr_;
    std::unique_ptr<QTemporaryDir> temp_;
    bool prepare(const QString&,const ClipTools&);
    bool reject(const QString&);
    void launch(Stage,const QString&,const QStringList&,int);
    void collect(bool);
    void done(int,QProcess::ExitStatus);
    void finish(bool,const QString&);
    bool probe(QString&);
    static QString publish(const QString& temporary,const QString& clip,QString& error);
};
