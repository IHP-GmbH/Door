#include "libdefine_utils.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>

namespace libdefine {

namespace {

QString normalizedPattern(const QString &pattern)
{
    return QDir::fromNativeSeparators(pattern.trimmed());
}

QString absolutePath(const QString &projectDir, const QString &relativePath)
{
    if (QDir::isAbsolutePath(relativePath)) {
        return QDir::cleanPath(relativePath);
    }
    return QDir::cleanPath(QDir(projectDir).absoluteFilePath(relativePath));
}

bool isHiddenName(const QString &name)
{
    return name.startsWith(QLatin1Char('.'));
}

bool isEmSetupDirNameLocal(const QString &dirName)
{
    return dirName.compare(QStringLiteral("emsetup"), Qt::CaseInsensitive) == 0
        || dirName.endsWith(QStringLiteral(".emsetup"), Qt::CaseInsensitive);
}

bool pathIsInsideEmSetup(const QString &absolutePath)
{
    QFileInfo fi(absolutePath);
    QDir dir = fi.isDir() ? QDir(fi.absoluteFilePath()) : fi.absoluteDir();
    while (true) {
        if (isEmSetupDirNameLocal(dir.dirName())) {
            return true;
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return false;
}

bool isWildcardViewFile(const QFileInfo &fi)
{
    if (!fi.isFile() || isHiddenName(fi.fileName())) {
        return false;
    }

    const QString name = fi.fileName();
    if (name.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive)) {
        return true;
    }

    static const QSet<QString> suffixes = {
        QStringLiteral("gds"), QStringLiteral("gdsii"), QStringLiteral("gds2"),
        QStringLiteral("oas"), QStringLiteral("oasis"), QStringLiteral("lstr"),
        QStringLiteral("cdl"), QStringLiteral("spice"), QStringLiteral("spi"),
        QStringLiteral("cir"), QStringLiteral("sch"), QStringLiteral("sym"),
        QStringLiteral("v"), QStringLiteral("sv"), QStringLiteral("vhd"),
        QStringLiteral("vhdl"), QStringLiteral("verilog"),
    };
    return suffixes.contains(fi.suffix().trimmed().toLower());
}

QString cellNameFromViewPath(const QFileInfo &fi)
{
    if (fi.isDir()) {
        const QString dirName = fi.fileName();
        if (dirName.endsWith(QStringLiteral(".emsetup"), Qt::CaseInsensitive)) {
            return dirName.left(dirName.size() - QStringLiteral(".emsetup").size());
        }
        if (dirName.compare(QStringLiteral("emsetup"), Qt::CaseInsensitive) == 0) {
            return QFileInfo(fi.absolutePath()).fileName();
        }
        return QString();
    }

    const QString fileName = fi.fileName();
    if (fileName.endsWith(QStringLiteral(".room"), Qt::CaseInsensitive)) {
        const QString stem = fileName.left(fileName.size() - QStringLiteral(".room").size());
        const int dot = stem.lastIndexOf(QLatin1Char('.'));
        return (dot > 0 ? stem.left(dot) : stem).trimmed();
    }
    return fi.completeBaseName().trimmed();
}

bool scanDirLooksLikeCellFolder(const QString &scanRoot)
{
    const QFileInfo rootInfo(scanRoot);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        return false;
    }

    const QString cellName = rootInfo.fileName();
    if (cellName.isEmpty()) {
        return false;
    }

    const QDir dir(scanRoot);
    const QFileInfoList entries =
        dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &entry : entries) {
        if (isHiddenName(entry.fileName())) {
            continue;
        }
        if (entry.isDir()) {
            if (isEmSetupDirNameLocal(entry.fileName())
                && cellNameFromViewPath(entry).compare(cellName, Qt::CaseInsensitive) == 0) {
                return true;
            }
            continue;
        }
        if (!isWildcardViewFile(entry)) {
            continue;
        }
        if (cellNameFromViewPath(entry).compare(cellName, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

bool isWildcardDefinePath(const QString &path)
{
    const QString normalized = normalizedPattern(path);
    return normalized.endsWith(QStringLiteral("/*"));
}

QString wildcardPatternToRelative(const QString &pattern)
{
    return QDir::fromNativeSeparators(pattern.trimmed());
}

QString wildcardScanRoot(const QString &projectDir, const QString &pattern)
{
    if (!isWildcardDefinePath(pattern)) {
        return QString();
    }

    const QString normalized = normalizedPattern(pattern);
    const QString base = normalized.left(normalized.size() - 2);
    const QString absBase = absolutePath(projectDir, base);
    const QFileInfo baseInfo(absBase);
    if (!baseInfo.exists()) {
        return QString();
    }
    return baseInfo.isDir() ? baseInfo.absoluteFilePath() : baseInfo.absolutePath();
}

QString wildcardLibraryRoot(const QString &projectDir, const QString &pattern)
{
    if (!isWildcardDefinePath(pattern)) {
        return QString();
    }

    const QString scanRoot = wildcardScanRoot(projectDir, pattern);
    if (scanRoot.isEmpty()) {
        return QString();
    }

    // analogLib/MyDev/* is a cell folder. ../../data/bench-t623/* is a library folder
    // even though the relative pattern contains slashes.
    if (scanDirLooksLikeCellFolder(scanRoot)) {
        return QFileInfo(scanRoot).absolutePath();
    }

    return scanRoot;
}

QStringList expandWildcardDefinePath(const QString &projectDir, const QString &pattern)
{
    QStringList paths;
    if (!isWildcardDefinePath(pattern)) {
        return paths;
    }

    const QString scanRoot = wildcardScanRoot(projectDir, pattern);
    if (scanRoot.isEmpty()) {
        return paths;
    }

    const bool cellLevel = scanDirLooksLikeCellFolder(scanRoot);
    const QDirIterator::IteratorFlags flags =
        cellLevel ? QDirIterator::NoIteratorFlags : QDirIterator::Subdirectories;

    QDirIterator files(scanRoot, QDir::Files, flags);
    while (files.hasNext()) {
        const QFileInfo fi(files.next());
        if (!isWildcardViewFile(fi) || pathIsInsideEmSetup(fi.absoluteFilePath())) {
            continue;
        }
        paths.append(QDir::toNativeSeparators(fi.absoluteFilePath()));
    }

    QDirIterator dirs(scanRoot, QDir::Dirs | QDir::NoDotAndDotDot, flags);
    while (dirs.hasNext()) {
        const QFileInfo fi(dirs.next());
        if (!isEmSetupDirNameLocal(fi.fileName()) || pathIsInsideEmSetup(fi.absolutePath())) {
            continue;
        }
        paths.append(QDir::toNativeSeparators(fi.absoluteFilePath()));
    }

    paths.sort();
    paths.removeDuplicates();
    return paths;
}

bool isPathCoveredByWildcardDefine(const QString &projectDir,
                                   const QString &pattern,
                                   const QString &absoluteFilePath)
{
    const QString target = QDir::toNativeSeparators(QFileInfo(absoluteFilePath).absoluteFilePath());
    const QStringList expanded = expandWildcardDefinePath(projectDir, pattern);
    for (const QString &candidate : expanded) {
        if (QDir::toNativeSeparators(QFileInfo(candidate).absoluteFilePath()) == target) {
            return true;
        }
    }
    return false;
}

QString commonLibraryRootFromViewPaths(const QStringList &absoluteViewPaths)
{
    QString commonRoot;
    for (const QString &raw : absoluteViewPaths) {
        const QString path = QDir::cleanPath(raw.trimmed());
        if (path.isEmpty()) {
            continue;
        }

        const QFileInfo fi(path);
        // View file → cell dir; emsetup directory → itself is the view, parent is cell.
        const QString cellDir = fi.absolutePath();
        if (cellDir.isEmpty()) {
            return QString();
        }
        // Directory collapse is only valid for <lib>/<cell>/<cell>.<view>.
        // bench-t623/wafer.layout.room must stay a folder wildcard, or the view disappears.
        const QString cellFolder = QFileInfo(cellDir).fileName();
        const QString cellName = cellNameFromViewPath(fi);
        if (cellFolder.isEmpty() || cellName.isEmpty()
            || cellName.compare(cellFolder, Qt::CaseInsensitive) != 0) {
            return QString();
        }
        const QString libRoot = QFileInfo(cellDir).absolutePath();
        if (libRoot.isEmpty()) {
            return QString();
        }

        const QString normalized = QDir::cleanPath(libRoot);
        if (commonRoot.isEmpty()) {
            commonRoot = normalized;
            continue;
        }
        if (commonRoot.compare(normalized, Qt::CaseInsensitive) != 0) {
            return QString();
        }
    }

    return commonRoot;
}

QString commonFlatWildcardRootFromViewPaths(const QStringList &absoluteViewPaths)
{
    QString commonParent;
    for (const QString &raw : absoluteViewPaths) {
        const QString path = QDir::cleanPath(raw.trimmed());
        if (path.isEmpty()) {
            continue;
        }

        const QFileInfo fi(path);
        const QString parent = fi.absolutePath();
        const QString cellName = cellNameFromViewPath(fi);
        if (parent.isEmpty() || cellName.isEmpty()) {
            return QString();
        }
        // Cadence <lib>/<cell>/<cell>.<view> is collapsed to the library directory instead.
        if (QFileInfo(parent).fileName().compare(cellName, Qt::CaseInsensitive) == 0) {
            return QString();
        }

        const QString normalized = QDir::cleanPath(parent);
        if (commonParent.isEmpty()) {
            commonParent = normalized;
            continue;
        }
        if (commonParent.compare(normalized, Qt::CaseInsensitive) != 0) {
            return QString();
        }
    }

    return commonParent;
}

} // namespace libdefine
