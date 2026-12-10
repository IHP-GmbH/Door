#include "tst_core_import_export.h"
#include "room_export_service.h"
#include "room_import_service.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>

void CoreImportExportTest::staticApis()
{
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Gds).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Xschem).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Qucs).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Oas).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Json).isEmpty(), false);
    QVERIFY(!CoreImportService::sourceNameFilters(CoreImportService::Format::Gds).isEmpty());
    QVERIFY(!CoreImportService::converterBaseName(CoreImportService::Format::Gds).isEmpty());
    (void)CoreImportService::detectSchematicKind(QStringLiteral("C:/missing.sch"));

    QTemporaryDir td;
    QVERIFY(td.isValid());
    {
        QFile f(td.path() + QStringLiteral("/a.sch"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("Qucs Schematic 0.0.19\n");
    }
    QCOMPARE(CoreImportService::detectSchematicKind(td.path() + QStringLiteral("/a.sch")),
             CoreImportService::SchematicKind::Qucs);
    {
        QFile f(td.path() + QStringLiteral("/b.sch"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("v {xschem version=1.0}\n");
    }
    QCOMPARE(CoreImportService::detectSchematicKind(td.path() + QStringLiteral("/b.sch")),
             CoreImportService::SchematicKind::Xschem);

    QCOMPARE(CoreExportService::formatDisplayName(CoreExportService::Format::Gds).isEmpty(), false);
    QCOMPARE(CoreExportService::formatDisplayName(CoreExportService::Format::Json).isEmpty(), false);
    QVERIFY(!CoreExportService::sourceNameFilters().isEmpty());
    QVERIFY(!CoreExportService::converterBaseName(CoreExportService::Format::Gds).isEmpty());
    QVERIFY(CoreExportService::coreViewMatchesFormat(CoreExportService::Format::Gds,
                                                     QStringLiteral("layout")));
    QVERIFY(CoreExportService::coreViewMatchesFormat(CoreExportService::Format::Xschem,
                                                     QStringLiteral("schematic")));
}
