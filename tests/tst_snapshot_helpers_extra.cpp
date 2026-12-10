#include "tst_snapshot_helpers_extra.h"

#include "snapshotscene.h"

#include <QFile>
#include <QTemporaryDir>

#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief Snapshot path classifiers, skip reasons, focus cell, and loadCoreSnapshot miss path.
 **********************************************************************************************************************/
void SnapshotHelpersExtraTest::pathAndLoadBranches()
{
    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString layoutRoom = td.path() + QStringLiteral("/y.layout.room");
    const QString plainRoom = td.path() + QStringLiteral("/y.room");
    const QString gds = td.path() + QStringLiteral("/y.gds");
    const QString oas = td.path() + QStringLiteral("/y.oas");
    for (const QString &p : {layoutRoom, plainRoom, gds, oas}) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    QVERIFY(isRoomLayoutSnapshotPath(layoutRoom));
    QVERIFY(isRoomLayoutSnapshotPath(plainRoom));
    QVERIFY(!isRoomLayoutSnapshotPath(gds));
    QVERIFY(isForeignLayoutSnapshotPath(gds));
    QVERIFY(isForeignLayoutSnapshotPath(oas));
    QVERIFY(!isForeignLayoutSnapshotPath(plainRoom));

    QCOMPARE(foreignLayoutSnapshotSkipReason(gds, kMaxGdsSnapshotBytes + 1).isEmpty(), false);
    QCOMPARE(foreignLayoutSnapshotSkipReason(oas, kMaxOasisSnapshotBytes + 1).isEmpty(), false);
    QVERIFY(foreignLayoutSnapshotSkipReason(gds, 10).isEmpty());
    (void)foreignLayoutSnapshotSkipReason(QStringLiteral("C:/missing.gds"));

    QCOMPARE(layoutSnapshotFocusCell(true, QStringLiteral("CHILD"), QStringLiteral("TOP"), QStringLiteral("G")),
             QStringLiteral("CHILD"));
    QCOMPARE(layoutSnapshotFocusCell(false, QString(), QStringLiteral("TOP"), QStringLiteral("G")),
             QStringLiteral("TOP"));
    QCOMPARE(layoutSnapshotFocusCell(false, QString(), QString(), QStringLiteral("G")), QStringLiteral("G"));

    QCOMPARE(layoutSnapshotPathStem(QStringLiteral("C:/lib/foo.layout.room")), QStringLiteral("foo"));
    const QStringList attempts = layoutSubtreeLoadAttempts(QStringLiteral("CELL"),
                                                           QStringLiteral("C:/lib/foo.layout.room"));
    QVERIFY(attempts.contains(QStringLiteral("CELL")));
    QVERIFY(attempts.contains(QStringLiteral("foo")));

    QString top;
    QVERIFY(layoutRoomPathFromEmModel(QStringLiteral("C:/missing.emmodel.room"), &top).isEmpty());

    SnapshotScene empty = loadCoreSnapshot(QStringLiteral("C:/missing.room"), QStringLiteral("layout"),
                                           [](const QString &) { return QString(); });
    QVERIFY(empty.empty() || !empty.message.isEmpty());
}
