#include "room_import_service.h"

#include "mainwindow.h"
#include "room/converter_paths.h"
#include "room/room_path_utils.h"

#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QProcess>
#include <QCoreApplication>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QTextStream>
namespace {

QString cellNameFromSource(const QString &sourcePath)
{
    return QFileInfo(sourcePath).completeBaseName().trimmed();
}

QString roomLockSidecarPath(const QString &filePath)
{
    const QFileInfo info(filePath);
    return info.dir().filePath(QLatin1Char('.') + info.fileName() + QStringLiteral(".room-lock"));
}

void removeRoomLockSidecar(const QString &filePath)
{
    QFile::remove(roomLockSidecarPath(filePath));
}

/*! Door #38: write converter output to a sibling temp file, then replace the
 *  destination only after success. Keeps an existing file as ``*.bak``. */
bool promoteConvertedTemp(const QString &tempPath,
                          const QString &destinationPath,
                          QString *errorMessage)
{
    const QFileInfo tempInfo(tempPath);
    if (!tempInfo.exists() || !tempInfo.isFile() || tempInfo.size() <= 0) {
        QFile::remove(tempPath);
        removeRoomLockSidecar(tempPath);
        if (errorMessage) {
            *errorMessage = QStringLiteral("Converter finished but output file is missing.");
        }
        return false;
    }

    const QString bakPath = destinationPath + QStringLiteral(".bak");
    const bool hadExisting = QFileInfo::exists(destinationPath);
    if (hadExisting) {
        QFile::remove(bakPath);
        if (!QFile::rename(destinationPath, bakPath)) {
            // Fall back to copy+remove when rename is blocked (Windows locks).
            if (!QFile::copy(destinationPath, bakPath) || !QFile::remove(destinationPath)) {
                QFile::remove(tempPath);
                removeRoomLockSidecar(tempPath);
                if (errorMessage) {
                    *errorMessage =
                        QStringLiteral("Failed to back up existing cell view:\n%1").arg(destinationPath);
                }
                return false;
            }
        }
    }

    if (!QFile::rename(tempPath, destinationPath)) {
        if (!QFile::copy(tempPath, destinationPath)) {
            QFile::remove(tempPath);
            removeRoomLockSidecar(tempPath);
            if (hadExisting) {
                QFile::rename(bakPath, destinationPath);
            }
            if (errorMessage) {
                *errorMessage =
                    QStringLiteral("Failed to install converted file:\n%1").arg(destinationPath);
            }
            return false;
        }
        QFile::remove(tempPath);
    }
    removeRoomLockSidecar(tempPath);
    return true;
}

QString viewNameForXschemSource(const QString &sourcePath)
{
    const QString suffix = QFileInfo(sourcePath).suffix().trimmed().toLower();
    if (suffix == QStringLiteral("sym")) {
        return QStringLiteral("symbol");
    }
    return QStringLiteral("schematic");
}

QString cellAndViewFromJsonSource(const QString &sourcePath, QString *viewOut)
{
    // cell.schematic.json / cell.symbol.json → completeBaseName is "cell.schematic"
    const QString stem = QFileInfo(sourcePath).completeBaseName().trimmed();
    if (stem.endsWith(QStringLiteral(".schematic"), Qt::CaseInsensitive)) {
        if (viewOut) {
            *viewOut = QStringLiteral("schematic");
        }
        return stem.left(stem.size() - QStringLiteral(".schematic").size());
    }
    if (stem.endsWith(QStringLiteral(".symbol"), Qt::CaseInsensitive)) {
        if (viewOut) {
            *viewOut = QStringLiteral("symbol");
        }
        return stem.left(stem.size() - QStringLiteral(".symbol").size());
    }
    if (viewOut) {
        *viewOut = QStringLiteral("schematic");
    }
    return stem;
}

} // namespace

CoreImportService::CoreImportService(MainWindow *mainWindow)
    : m_mainWindow(mainWindow)
{
}

QString CoreImportService::formatDisplayName(Format format)
{
    switch (format) {
    case Format::Gds:
        return QStringLiteral("GDS");
    case Format::Xschem:
        return QStringLiteral("Xschem");
    case Format::Qucs:
        return QStringLiteral("Qucs");
    case Format::Oas:
        return QStringLiteral("OAS");
    case Format::Json:
        return QStringLiteral("ROOM JSON");
    }
    return {};
}

QStringList CoreImportService::sourceNameFilters(Format format)
{
    switch (format) {
    case Format::Gds:
        return {QStringLiteral("*.gds"), QStringLiteral("*.gds2")};
    case Format::Xschem:
        return {QStringLiteral("*.sch"), QStringLiteral("*.sym")};
    case Format::Qucs:
        return {QStringLiteral("*.sch")};
    case Format::Oas:
        return {QStringLiteral("*.oas"), QStringLiteral("*.oas.gz")};
    case Format::Json:
        return {QStringLiteral("*.schematic.json"), QStringLiteral("*.symbol.json"), QStringLiteral("*.json")};
    }
    return {};
}

QString CoreImportService::converterBaseName(Format format)
{
    switch (format) {
    case Format::Gds:
        return QStringLiteral("gds_to_room");
    case Format::Xschem:
        return QStringLiteral("xschem_to_room");
    case Format::Qucs:
        return QStringLiteral("qucs_to_room");
    case Format::Oas:
        return QStringLiteral("oas_to_room");
    case Format::Json:
        return QStringLiteral("json_to_room");
    }
    return {};
}

CoreImportService::SchematicKind CoreImportService::detectSchematicKind(const QString &sourcePath)
{
    const QString norm = QDir::fromNativeSeparators(sourcePath).toLower();
    const QString suffix = QFileInfo(sourcePath).suffix().trimmed().toLower();

    if (suffix == QLatin1String("qsch")) {
        return SchematicKind::Qucs;
    }

    const bool pathLooksQucs = norm.contains(QStringLiteral("/qucs"))
        || norm.contains(QStringLiteral("qucs-s"))
        || norm.contains(QStringLiteral("qucs-examples"));

    QFile file(sourcePath);
    if (file.open(QIODevice::ReadOnly)) {
        const QByteArray head = file.read(4096);
        const QString text = QString::fromUtf8(head);
        if (text.contains(QStringLiteral("<Qucs Schematic"), Qt::CaseInsensitive)
            || text.contains(QStringLiteral("Qucs Schematic"), Qt::CaseInsensitive)) {
            return SchematicKind::Qucs;
        }
        if (text.contains(QStringLiteral("xschem version"), Qt::CaseInsensitive)
            || text.contains(QStringLiteral("v {xschem"), Qt::CaseInsensitive)) {
            return SchematicKind::Xschem;
        }
        // Xschem symbols often start with the same header; bare pin/line records are weaker.
        if (suffix == QLatin1String("sym")
            && (text.contains(QLatin1Char('\n') + QStringLiteral("B "))
                || text.startsWith(QStringLiteral("v {")))) {
            return pathLooksQucs ? SchematicKind::Qucs : SchematicKind::Xschem;
        }
    }

    if (pathLooksQucs) {
        return SchematicKind::Qucs;
    }
    if (suffix == QLatin1String("sym")) {
        // Default .sym without Qucs path/header → Xschem device symbol.
        return SchematicKind::Xschem;
    }
    // Bare .sch with no header/path hint — ask the user.
    return SchematicKind::Unknown;
}

QVector<CoreImportService::ImportItemResult> CoreImportService::importFiles(Format format,
                                                                              const QString &libraryName,
                                                                              const QStringList &sourceFiles,
                                                                              bool overwriteExisting,
                                                                              const LogCallback &logCallback,
                                                                              const QString &preferredCellName) const
{
    QVector<ImportItemResult> results;
    results.reserve(sourceFiles.size());

    for (const QString &sourcePath : sourceFiles) {
        if (logCallback) {
            logCallback(QStringLiteral("Converting %1...").arg(QFileInfo(sourcePath).fileName()));
        }

        ImportItemResult result =
            importOne(format, libraryName, sourcePath, overwriteExisting, logCallback, preferredCellName);
        results.push_back(result);

        if (logCallback) {
            const QString sourceName = QFileInfo(result.sourcePath).fileName();
            if (result.success) {
                logCallback(QStringLiteral("[OK] %1 — %2").arg(sourceName, result.message));
            } else {
                logCallback(QStringLiteral("[FAIL] %1 — %2").arg(sourceName, result.message));
            }
        }
    }

    return results;
}

QString CoreImportService::libraryRootPath(const QString &libraryName) const
{
    if (!m_mainWindow) {
        return {};
    }
    return m_mainWindow->getLibraryPath(libraryName);
}

QString CoreImportService::destinationCorePath(const QString &libraryRoot,
                                               const QString &cellName,
                                               const QString &viewName) const
{
    const QString cellDirPath = QDir(libraryRoot).filePath(cellName);
    return roomViewFilePath(cellDirPath, cellName, viewName);
}

QString CoreImportService::ensureLayoutRoomFromNative(const QString &libraryName,
                                                      const QString &cellName,
                                                      const QString &nativeSourcePath,
                                                      Format format,
                                                      bool overwriteIfStale,
                                                      QString *errorMessage) const
{
    if (!m_mainWindow) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Internal error: main window is not available.");
        }
        return {};
    }
    if (libraryName.trimmed().isEmpty() || cellName.trimmed().isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Library and cell name are required.");
        }
        return {};
    }
    if (format != Format::Gds && format != Format::Oas) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("ensureLayoutRoomFromNative supports GDS/OAS only.");
        }
        return {};
    }

    const QFileInfo sourceInfo(nativeSourcePath);
    if (!sourceInfo.exists() || !sourceInfo.isFile()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Source layout does not exist:\n%1").arg(nativeSourcePath);
        }
        return {};
    }

    QString libraryRoot = libraryRootPath(libraryName);
    if (libraryRoot.isEmpty()) {
        if (m_mainWindow->getCurrentProjectFile().isEmpty()) {
            if (errorMessage) {
                *errorMessage =
                    QStringLiteral("Failed to resolve library path for '%1'.").arg(libraryName);
            }
            return {};
        }
        libraryRoot = QFileInfo(m_mainWindow->getCurrentProjectFile()).absoluteDir().absolutePath();
        m_mainWindow->setLibraryRootDirectory(libraryName, libraryRoot);
    }

    const QString cellDirPath = QDir(libraryRoot).filePath(cellName);
    if (!QDir().mkpath(cellDirPath)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to create cell directory '%1'.").arg(cellDirPath);
        }
        return {};
    }

    const QString destinationPath = destinationCorePath(libraryRoot, cellName, QStringLiteral("layout"));
    const QFileInfo destInfo(destinationPath);
    if (destInfo.exists() && destInfo.isFile() && destInfo.size() > 0) {
        if (!overwriteIfStale || destInfo.lastModified() >= sourceInfo.lastModified()) {
            return destInfo.absoluteFilePath();
        }
    }

    const QString converterPath = findCoreConverterExecutable(converterBaseName(format));
    if (converterPath.isEmpty()) {
        if (errorMessage) {
            *errorMessage =
                QStringLiteral(
                    "Converter '%1' was not found next to DOOR.\n"
                    "EM setup needs a *.layout.room for Palace (gds2palace); OAS has no oas2palace.")
                    .arg(converterBaseName(format));
        }
        return {};
    }

    // Door #38: convert to a temp sibling; never delete the existing layout.room first.
    const QString tempPath = destinationPath + QStringLiteral(".part");
    QFile::remove(tempPath);

    QStringList arguments;
    if (format == Format::Gds) {
        arguments << QStringLiteral("--all-cells")
                  << QDir::toNativeSeparators(sourceInfo.absoluteFilePath())
                  << QDir::toNativeSeparators(tempPath);
    } else {
        arguments << QDir::toNativeSeparators(sourceInfo.absoluteFilePath())
                  << QDir::toNativeSeparators(tempPath);
    }

    QString conversionError;
    if (!runConverter(converterPath, arguments, &conversionError)) {
        QFile::remove(tempPath);
        if (errorMessage) {
            *errorMessage = conversionError;
        }
        return {};
    }
    if (!promoteConvertedTemp(tempPath, destinationPath, &conversionError)) {
        if (errorMessage) {
            *errorMessage = conversionError;
        }
        return {};
    }

    if (!m_mainWindow->registerCellViewAtPath(libraryName, cellName, QStringLiteral("layout"),
                                             destinationPath)) {
        // Leave the converted file on disk; registration can be retried after refresh.
        if (errorMessage) {
            *errorMessage =
                QStringLiteral("Conversion succeeded but registration in the project failed:\n%1")
                    .arg(destinationPath);
        }
        return {};
    }

    return QFileInfo(destinationPath).absoluteFilePath();
}

CoreImportService::ImportItemResult CoreImportService::importOne(Format format,
                                                                 const QString &libraryName,
                                                                 const QString &sourcePath,
                                                                 bool overwriteExisting,
                                                                 const LogCallback &logCallback,
                                                                 const QString &preferredCellName) const
{
    ImportItemResult result;
    result.sourcePath = sourcePath;

    if (!m_mainWindow) {
        result.message = QStringLiteral("Internal error: main window is not available.");
        return result;
    }

    if (libraryName.trimmed().isEmpty()) {
        result.message = QStringLiteral("Select a target library.");
        return result;
    }

    const QFileInfo sourceInfo(sourcePath);
    if (!sourceInfo.exists() || !sourceInfo.isFile()) {
        result.message = QStringLiteral("Source file does not exist.");
        return result;
    }

    QString libraryRoot = libraryRootPath(libraryName);
    if (libraryRoot.isEmpty()) {
        if (m_mainWindow->getCurrentProjectFile().isEmpty()) {
            result.message = QStringLiteral("Failed to resolve library path for '%1'.").arg(libraryName);
            return result;
        }
        libraryRoot = QFileInfo(m_mainWindow->getCurrentProjectFile()).absoluteDir().absolutePath();
        m_mainWindow->setLibraryRootDirectory(libraryName, libraryRoot);
    }

    QString cellName;
    QString viewName;
    if (format == Format::Json) {
        cellName = cellAndViewFromJsonSource(sourcePath, &viewName);
    } else {
        cellName = cellNameFromSource(sourcePath);
        switch (format) {
        case Format::Gds:
        case Format::Oas:
            viewName = QStringLiteral("layout");
            break;
        case Format::Xschem:
            viewName = viewNameForXschemSource(sourcePath);
            break;
        case Format::Qucs:
            viewName = (sourceInfo.suffix().compare(QStringLiteral("sym"), Qt::CaseInsensitive) == 0)
                ? QStringLiteral("symbol")
                : QStringLiteral("schematic");
            break;
        case Format::Json:
            break;
        }
    }
    if (!preferredCellName.trimmed().isEmpty()) {
        cellName = preferredCellName.trimmed();
    }
    if (cellName.isEmpty()) {
        result.message = QStringLiteral("Failed to determine cell name from '%1'.").arg(sourcePath);
        return result;
    }

    if (format == Format::Oas) {
        const QString converterPath = findCoreConverterExecutable(converterBaseName(format));
        if (converterPath.isEmpty()) {
            if (m_mainWindow->importCellViewFile(libraryName, sourcePath)) {
                result.success = true;
                result.message = QStringLiteral("Imported as native OAS layout view.");
            } else {
                result.message = QStringLiteral("Failed to import OAS layout file.");
            }
            return result;
        }
    }

    const QString cellDirPath = QDir(libraryRoot).filePath(cellName);
    if (!QDir().mkpath(cellDirPath)) {
        result.message = QStringLiteral("Failed to create cell directory '%1'.").arg(cellDirPath);
        return result;
    }

    const QString destinationPath = destinationCorePath(libraryRoot, cellName, viewName);
    if (QFileInfo::exists(destinationPath)) {
        if (!overwriteExisting) {
            result.destinationPath = destinationPath;
            result.message = QStringLiteral("Cell view already exists.");
            return result;
        }
        // Door #38: keep the existing file until the converter succeeds (temp + promote).
    }

    const QString converterPath = findCoreConverterExecutable(converterBaseName(format));
    if (converterPath.isEmpty()) {
        result.message = QStringLiteral("Converter '%1' was not found next to DOOR.")
                             .arg(converterBaseName(format));
        return result;
    }

    // Door #38: convert into a sibling .part file, then atomically replace.
    const QString tempPath = destinationPath + QStringLiteral(".part");
    QFile::remove(tempPath);

    QStringList arguments;
    QString conversionError;
    switch (format) {
    case Format::Gds:
        // Do not request a text dump: gds_to_room used to also mirror it to stdout,
        // and ImportDialog would append ~10^5 lines and freeze the UI.
        arguments << QStringLiteral("--all-cells")
                  << QDir::toNativeSeparators(sourceInfo.absoluteFilePath())
                  << QDir::toNativeSeparators(tempPath);
        break;
    case Format::Xschem:
    case Format::Qucs:
    case Format::Oas:
    case Format::Json:
        arguments << QDir::toNativeSeparators(sourceInfo.absoluteFilePath())
                  << QDir::toNativeSeparators(tempPath);
        break;
    }

    if (!runConverter(converterPath, arguments, &conversionError, logCallback)) {
        QFile::remove(tempPath);
        result.message = conversionError;
        return result;
    }

    if (!promoteConvertedTemp(tempPath, destinationPath, &conversionError)) {
        result.destinationPath = destinationPath;
        result.message = conversionError;
        return result;
    }

    if (!m_mainWindow->registerCellViewAtPath(libraryName, cellName, viewName, destinationPath)) {
        result.destinationPath = destinationPath;
        result.message = QStringLiteral("Conversion succeeded but registration in the project failed.");
        return result;
    }

    result.destinationPath = destinationPath;
    result.success = true;
    result.message = QStringLiteral("Imported as %1/%2/%3.")
                         .arg(libraryName, cellName, viewName);
    return result;
}

bool CoreImportService::runConverter(const QString &program,
                                     const QStringList &arguments,
                                     QString *errorMessage,
                                     const LogCallback &logCallback) const
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start();

    if (!process.waitForStarted(10000)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to start converter: %1").arg(process.errorString());
        }
        return false;
    }

    QByteArray outputBuffer;
    QString capturedOutput;
    QElapsedTimer timer;
    timer.start();
    constexpr qint64 kTimeoutMs = 600000;
    constexpr int kMaxLogLines = 200;
    int loggedLines = 0;
    bool logTruncated = false;

    auto drainOutput = [&]() {
        const QByteArray chunk = process.readAllStandardOutput();
        if (chunk.isEmpty()) {
            return;
        }
        capturedOutput += QString::fromUtf8(chunk);
        if (!logCallback || loggedLines >= kMaxLogLines) {
            if (logCallback && !logTruncated && loggedLines >= kMaxLogLines) {
                logCallback(QStringLiteral("… converter log truncated (keeping first %1 lines).")
                                .arg(kMaxLogLines));
                logTruncated = true;
            }
            return;
        }
        outputBuffer += chunk;
        // emitConverterOutput consumes complete lines; stop once the cap is hit.
        int newlineIndex = outputBuffer.indexOf('\n');
        while (newlineIndex >= 0 && loggedLines < kMaxLogLines) {
            const QString line = QString::fromUtf8(outputBuffer.left(newlineIndex)).trimmed();
            outputBuffer.remove(0, newlineIndex + 1);
            if (!line.isEmpty()) {
                logCallback(line);
                ++loggedLines;
            }
            newlineIndex = outputBuffer.indexOf('\n');
        }
        if (loggedLines >= kMaxLogLines && !logTruncated) {
            logCallback(QStringLiteral("… converter log truncated (keeping first %1 lines).")
                            .arg(kMaxLogLines));
            logTruncated = true;
            outputBuffer.clear();
        }
    };

    while (!process.waitForFinished(100)) {
        drainOutput();
        QCoreApplication::processEvents(QEventLoop::AllEvents);

        if (timer.elapsed() > kTimeoutMs) {
            process.kill();
            if (errorMessage) {
                *errorMessage = QStringLiteral("Converter timed out.");
            }
            return false;
        }
    }

    drainOutput();
    if (!outputBuffer.trimmed().isEmpty() && logCallback && loggedLines < kMaxLogLines) {
        logCallback(QString::fromUtf8(outputBuffer).trimmed());
    }

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (errorMessage) {
            const QString details = capturedOutput.trimmed();
            if (details.isEmpty()) {
                *errorMessage = QStringLiteral("Converter failed with exit code %1.").arg(process.exitCode());
            } else {
                *errorMessage = QStringLiteral("Converter failed: %1").arg(details);
            }
        }
        return false;
    }

    return true;
}
