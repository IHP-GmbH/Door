#ifndef ROOM_IMPORT_SERVICE_H
#define ROOM_IMPORT_SERVICE_H

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
class MainWindow;

class CoreImportService
{
public:
    enum class Format {
        Gds,
        Xschem,
        Qucs,
        Oas,
        Json,
    };

    /*! Result of sniffing a native schematic/symbol file (not GDS/OAS/ROOM). */
    enum class SchematicKind {
        Qucs,
        Xschem,
        Unknown,
    };

    struct ImportItemResult {
        QString sourcePath;
        QString destinationPath;
        bool    success = false;
        QString message;
    };

    explicit CoreImportService(MainWindow *mainWindow);

    using LogCallback = std::function<void(const QString &)>;

    static QString formatDisplayName(Format format);
    static QStringList sourceNameFilters(Format format);
    static QString converterBaseName(Format format);

    /*! Path hints + file header sniff for .sch/.sym/.qsch (Unknown → ask Qucs vs Xschem). */
    static SchematicKind detectSchematicKind(const QString &sourcePath);

    QVector<ImportItemResult> importFiles(Format format,
                                          const QString &libraryName,
                                          const QStringList &sourceFiles,
                                          bool overwriteExisting = false,
                                          const LogCallback &logCallback = {},
                                          const QString &preferredCellName = {}) const;

    /*! Convert a native GDS/OAS file into ``<cell>.layout.room`` and register it.
     *
     * Used by EM setup (Door #17): Palace/gds2palace needs GDS, and there is no
     * oas2palace — ROOM is the interchange, then EMStudio runs ``room_to_gds``.
     * Returns the absolute ``*.layout.room`` path, or empty on failure.
     * When \p overwriteIfStale is true and the ROOM file exists but is older than
     * \p nativeSourcePath, the converter is run again.
     * Door #38: conversion writes a temp ``*.part`` first; a failed convert leaves
     * an existing ``*.layout.room`` intact (replaced file is kept as ``*.bak``). */
    QString ensureLayoutRoomFromNative(const QString &libraryName,
                                       const QString &cellName,
                                       const QString &nativeSourcePath,
                                       Format format,
                                       bool overwriteIfStale = true,
                                       QString *errorMessage = nullptr) const;

private:
    ImportItemResult importOne(Format format,
                                 const QString &libraryName,
                                 const QString &sourcePath,
                                 bool overwriteExisting,
                                 const LogCallback &logCallback = {},
                                 const QString &preferredCellName = {}) const;

    bool runConverter(const QString &program,
                      const QStringList &arguments,
                      QString *errorMessage,
                      const LogCallback &logCallback = {}) const;

    QString libraryRootPath(const QString &libraryName) const;
    QString destinationCorePath(const QString &libraryRoot,
                                const QString &cellName,
                                const QString &viewName) const;

    MainWindow *m_mainWindow = nullptr;
};

#endif // ROOM_IMPORT_SERVICE_H
