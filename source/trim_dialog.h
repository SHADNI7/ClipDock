#pragma once
#include <QString>
#include <QStringList>
#include <QByteArray>
struct ClipTools;
class QWidget;
namespace ClipTrim {
constexpr double MinimumSeconds=.10;
bool parseProbe(const QByteArray& json,double& duration);
bool validRange(double start,double end,double duration);
QStringList probeArguments(const QString& path);
QStringList frameArguments(const QString& path,double timestamp);
}
// Caller first verifies source is an existing plugin-owned clip and supplies its path.
// This dialog only reads that local file; export remains a separate explicit action.
bool chooseTrim(QWidget* parent,const QString& path,const ClipTools& tools,double& start,double& end);