#include "tst_libdefine_utils.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>

#include "libdefine_utils.h"

namespace
{

bool writeTextFile(const QString &path, const QString &text)
{
    QFileInfo info(path);
    QDir().mkpath(info.absolutePath());

    QFile file(path);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return false;
    }

    QTextStream out(&file);
    out << text;
    return true;
}

} // namespace

void LibDefineUtilsTest::wildcardDefine_expandsLibraryPattern()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString projectDir = dir.path();
    QVERIFY(writeTextFile(projectDir + "/analogLib/R/R.symbol.room", "core"));
    QVERIFY(writeTextFile(projectDir + "/analogLib/C/C.symbol.room", "core"));
    QVERIFY(writeTextFile(projectDir + "/analogLib/notes.txt", "skip"));

    const QStringList expanded =
        libdefine::expandWildcardDefinePath(projectDir, QStringLiteral("analogLib/*"));
    QCOMPARE(expanded.size(), 2);

    const auto normalizedPath = [](const QString &path) {
        return QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());
    };
    QStringList normalized;
    for (const QString &path : expanded) {
        normalized << normalizedPath(path);
    }

    QVERIFY(normalized.contains(normalizedPath(projectDir + QStringLiteral("/analogLib/C/C.symbol.room"))));
    QVERIFY(normalized.contains(normalizedPath(projectDir + QStringLiteral("/analogLib/R/R.symbol.room"))));
}

void LibDefineUtilsTest::wildcardDefine_expandsCellPattern()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString projectDir = dir.path();
    QVERIFY(writeTextFile(projectDir + "/analogLib/MyDev/MyDev.symbol.room", "core"));
    QVERIFY(writeTextFile(projectDir + "/analogLib/MyDev/MyDev.schematic.room", "core"));

    const QStringList expanded =
        libdefine::expandWildcardDefinePath(projectDir, QStringLiteral("analogLib/MyDev/*"));
    QCOMPARE(expanded.size(), 2);
}

void LibDefineUtilsTest::wildcardDefine_libraryRootUsesTopLevelDirectory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString projectDir = dir.path();
    QDir().mkpath(projectDir + "/analogLib/MyDev");

    const QString root =
        libdefine::wildcardLibraryRoot(projectDir, QStringLiteral("analogLib/*"));
    QCOMPARE(QDir::fromNativeSeparators(root),
             QDir::fromNativeSeparators(projectDir + "/analogLib"));
}

void LibDefineUtilsTest::wildcardDefine_libraryRootUsesParentForCellPattern()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString projectDir = dir.path();
    QDir().mkpath(projectDir + "/analogLib/MyDev");

    const QString root =
        libdefine::wildcardLibraryRoot(projectDir, QStringLiteral("analogLib/MyDev/*"));
    QCOMPARE(QDir::fromNativeSeparators(root),
             QDir::fromNativeSeparators(projectDir + "/analogLib"));
}

void LibDefineUtilsTest::wildcardDefine_coversExpandedFiles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString projectDir = dir.path();
    const QString corePath = projectDir + "/analogLib/R/R.symbol.room";
    QVERIFY(writeTextFile(corePath, "core"));

    QVERIFY(libdefine::isPathCoveredByWildcardDefine(projectDir,
                                                     QStringLiteral("analogLib/*"),
                                                     corePath));
    QVERIFY(libdefine::isPathCoveredByWildcardDefine(projectDir,
                                                     QStringLiteral("analogLib/R/*"),
                                                     corePath));
    QVERIFY(!libdefine::isPathCoveredByWildcardDefine(projectDir,
                                                      QStringLiteral("analogLib/C/*"),
                                                      corePath));
}

void LibDefineUtilsTest::commonLibraryRoot_fromCadenceStyleViews()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString designs = dir.path() + QStringLiteral("/designs");
    QVERIFY(QDir().mkpath(designs + QStringLiteral("/adc_tb")));
    QVERIFY(QDir().mkpath(designs + QStringLiteral("/bootstrap_switch")));

    const QStringList views{
        designs + QStringLiteral("/adc_tb/adc_tb.schematic.room"),
        designs + QStringLiteral("/bootstrap_switch/bootstrap_switch.schematic.room"),
        designs + QStringLiteral("/bootstrap_switch/bootstrap_switch.symbol.room"),
    };
    for (const QString &p : views) {
        QVERIFY(writeTextFile(p, QStringLiteral("room")));
    }

    const QString root = libdefine::commonLibraryRootFromViewPaths(views);
    QCOMPARE(QDir::fromNativeSeparators(root), QDir::fromNativeSeparators(designs));

    // Disagreeing roots → empty.
    QCOMPARE(libdefine::commonLibraryRootFromViewPaths(
                 QStringList{views.first(), dir.path() + QStringLiteral("/other/c/c.schematic.room")}),
             QString());
}
