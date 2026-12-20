#ifndef DOOR_PDK_LOCK_H
#define DOOR_PDK_LOCK_H

#include <QString>

/*! Sidecar next to the .projects file: <pdkName>.pdk.lock
 *  Missing file means the PDK is locked. Unlock creates the file. */
QString doorPdkLockFilePath(const QString &projectFile, const QString &pdkName);

/*! True when the PDK must stay read-only (no file, empty project, or empty name). */
bool doorPdkIsLocked(const QString &projectFile, const QString &pdkName);

/*! Create the unlock sidecar. No-op success if it already exists. */
bool doorPdkUnlock(const QString &projectFile, const QString &pdkName, QString *errorOut = nullptr);

/*! Remove the unlock sidecar so the PDK is locked again. Missing file is success. */
bool doorPdkLock(const QString &projectFile, const QString &pdkName, QString *errorOut = nullptr);

#endif // DOOR_PDK_LOCK_H
