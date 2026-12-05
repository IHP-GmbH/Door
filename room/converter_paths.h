#ifndef CONVERTER_PATHS_H
#define CONVERTER_PATHS_H

#include <QString>
#include <QStringList>

QString findCoreConverterExecutable(const QString &baseName);
QStringList coreImportConverterNames();
QStringList coreExportConverterNames();

/*! Seed / upgrade EMStudio Preferences ROOM_TO_GDS (+ empty ROOM_PATH) to Door's converter.
 *  Replaces empty or legacy …/Room/build|CommonDB/build paths only. */
void syncEmStudioRoomConverterPreferences(const QString &roomPath = QString());

#endif // CONVERTER_PATHS_H
