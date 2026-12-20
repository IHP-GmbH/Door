#include "door_pdk_lock.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>

namespace {

QString sanitizePdkLockName(const QString &pdkName)
{
    QString safe = pdkName.trimmed();
    safe.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    return safe;
}

} // namespace

QString doorPdkLockFilePath(const QString &projectFile, const QString &pdkName)
{
    const QString safe = sanitizePdkLockName(pdkName);
    if (projectFile.trimmed().isEmpty() || safe.isEmpty()) {
        return QString();
    }
    return QFileInfo(projectFile).absoluteDir().filePath(safe + QStringLiteral(".pdk.lock"));
}

bool doorPdkIsLocked(const QString &projectFile, const QString &pdkName)
{
    const QString path = doorPdkLockFilePath(projectFile, pdkName);
    if (path.isEmpty()) {
        return true;
    }
    return !QFileInfo::exists(path);
}

bool doorPdkUnlock(const QString &projectFile, const QString &pdkName, QString *errorOut)
{
    const QString path = doorPdkLockFilePath(projectFile, pdkName);
    if (path.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot unlock PDK: project file or PDK name is empty.");
        }
        return false;
    }
    if (QFileInfo::exists(path)) {
        return true;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot create PDK unlock file:\n%1").arg(path);
        }
        return false;
    }
    QTextStream out(&f);
    out << QStringLiteral("unlocked=true\n");
    out << QStringLiteral("pdk=") << pdkName.trimmed() << QLatin1Char('\n');
    return true;
}

bool doorPdkLock(const QString &projectFile, const QString &pdkName, QString *errorOut)
{
    const QString path = doorPdkLockFilePath(projectFile, pdkName);
    if (path.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot lock PDK: project file or PDK name is empty.");
        }
        return false;
    }
    if (!QFileInfo::exists(path)) {
        return true;
    }
    if (!QFile::remove(path)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot remove PDK unlock file:\n%1").arg(path);
        }
        return false;
    }
    return true;
}
