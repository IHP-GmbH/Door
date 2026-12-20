#ifndef LIBDEFINE_UTILS_H
#define LIBDEFINE_UTILS_H

#include <QString>
#include <QStringList>

namespace libdefine {

bool isWildcardDefinePath(const QString &path);

QString wildcardPatternToRelative(const QString &pattern);

QString wildcardScanRoot(const QString &projectDir, const QString &pattern);

QString wildcardLibraryRoot(const QString &projectDir, const QString &pattern);

QStringList expandWildcardDefinePath(const QString &projectDir, const QString &pattern);

bool isPathCoveredByWildcardDefine(const QString &projectDir,
                                   const QString &pattern,
                                   const QString &absoluteFilePath);

/*!
 * \brief Cadence-style library root: parent of every cell folder for the given views.
 *
 * Expects paths like `<lib>/<cell>/<cell>.schematic.room` (or `*.emsetup` dirs).
 * Returns empty if paths disagree or the list is empty.
 */
QString commonLibraryRootFromViewPaths(const QStringList &absoluteViewPaths);

/*!
 * \brief Shared parent folder for flat view files such as `bench-t623/wafer.layout.room`.
 *
 * Returns empty when any path uses the Cadence `<cell>/<cell>.<view>` layout.
 */
QString commonFlatWildcardRootFromViewPaths(const QStringList &absoluteViewPaths);

} // namespace libdefine

#endif // LIBDEFINE_UTILS_H
