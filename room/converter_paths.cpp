#include "room/converter_paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace {

QString converterFileName(const QString &baseName)
{
    QString name = baseName.trimmed();
#ifdef Q_OS_WIN
    if (!name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
        name += QStringLiteral(".exe");
    }
#endif
    return name;
}

} // namespace

QStringList coreImportConverterNames()
{
    return {
        QStringLiteral("gds_to_room"),
        QStringLiteral("xschem_to_room"),
        QStringLiteral("qucs_to_room"),
        QStringLiteral("oas_to_room"),
        QStringLiteral("json_to_room"),
    };
}

QStringList coreExportConverterNames()
{
    return {
        QStringLiteral("room_to_gds"),
        QStringLiteral("room_to_xschem"),
        QStringLiteral("room_to_qucs"),
        QStringLiteral("room_to_json"),
    };
}

QString findCoreConverterExecutable(const QString &baseName)
{
    if (baseName.trimmed().isEmpty()) {
        return {};
    }

    QStringList searchDirs;
    const QString envDir = qEnvironmentVariable("LIBMAN_CONVERTER_DIR").trimmed();
    if (!envDir.isEmpty()) {
        searchDirs << QDir(envDir).absolutePath();
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    searchDirs << appDir;
    searchDirs << QDir(appDir).filePath(QStringLiteral("tools"));
    searchDirs << QDir(appDir).filePath(QStringLiteral("converters"));

    const QString fileName = converterFileName(baseName);
    for (const QString &dirPath : searchDirs) {
        const QString candidate = QDir(dirPath).filePath(fileName);
        if (QFileInfo::exists(candidate)) {
            return QFileInfo(candidate).absoluteFilePath();
        }
    }

    return {};
}

namespace {

bool isLegacyRoomToGdsPath(const QString &path)
{
    const QString p = QDir::fromNativeSeparators(path).toLower();
    return p.contains(QStringLiteral("/room/build/room_to_gds"))
        || p.contains(QStringLiteral("/commondb/build/room_to_gds"));
}

} // namespace

void syncEmStudioRoomConverterPreferences(const QString &roomPath)
{
    const QString roomToGds = findCoreConverterExecutable(QStringLiteral("room_to_gds"));
    const QString roomPathTrimmed = roomPath.trimmed();
    if (roomToGds.isEmpty() && roomPathTrimmed.isEmpty()) {
        return;
    }

    QSettings em(QStringLiteral("EMStudio"), QStringLiteral("EMStudioApp"));
    em.beginGroup(QStringLiteral("Preferences"));

    if (!roomToGds.isEmpty()) {
        const QString cur = em.value(QStringLiteral("ROOM_TO_GDS")).toString().trimmed();
        if (cur.isEmpty() || isLegacyRoomToGdsPath(cur)) {
            em.setValue(QStringLiteral("ROOM_TO_GDS"), QDir::toNativeSeparators(roomToGds));
        }
    }

    if (!roomPathTrimmed.isEmpty()) {
        const QString curRoom = em.value(QStringLiteral("ROOM_PATH")).toString().trimmed();
        if (curRoom.isEmpty()) {
            em.setValue(QStringLiteral("ROOM_PATH"), QDir::toNativeSeparators(roomPathTrimmed));
        }
    }

    em.endGroup();
}
