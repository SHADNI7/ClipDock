#include "clip_export.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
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
