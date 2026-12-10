#include "tst_core_import_export.h"

#include "mainwindow.h"
#include "room_export_service.h"
#include "room_import_service.h"

#include <QFile>
#include <QTemporaryDir>

#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief Covers format display names, filters, converter base names, and schematic kind sniffing.
 **********************************************************************************************************************/
void CoreImportExportTest::staticApis()
{
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Gds).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Xschem).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Qucs).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Oas).isEmpty(), false);
    QCOMPARE(CoreImportService::formatDisplayName(CoreImportService::Format::Json).isEmpty(), false);
    QVERIFY(!CoreImportService::sourceNameFilters(CoreImportService::Format::Gds).isEmpty());
    QVERIFY(!CoreImportService::sourceNameFilters(CoreImportService::Format::Xschem).isEmpty());
    QVERIFY(!CoreImportService::sourceNameFilters(CoreImportService::Format::Qucs).isEmpty());
    QVERIFY(!CoreImportService::sourceNameFilters(CoreImportService::Format::Oas).isEmpty());
    QVERIFY(!CoreImportService::sourceNameFilters(CoreImportService::Format::Json).isEmpty());
    QVERIFY(!CoreImportService::converterBaseName(CoreImportService::Format::Gds).isEmpty());
    QVERIFY(!CoreImportService::converterBaseName(CoreImportService::Format::Json).isEmpty());
    (void)CoreImportService::detectSchematicKind(QStringLiteral("C:/missing.sch"));
    (void)CoreImportService::detectSchematicKind(QStringLiteral("C:/qucs-examples/x.sch"));
    (void)CoreImportService::detectSchematicKind(QStringLiteral("C:/x.qsch"));
    (void)CoreImportService::detectSchematicKind(QStringLiteral("C:/x.sym"));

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
    {
        QFile f(td.path() + QStringLiteral("/c.sym"));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("v {xschem version=1.0}\nB 1 0 0 10 10 {}\n");
    }
    QCOMPARE(CoreImportService::detectSchematicKind(td.path() + QStringLiteral("/c.sym")),
             CoreImportService::SchematicKind::Xschem);

    QCOMPARE(CoreExportService::formatDisplayName(CoreExportService::Format::Gds).isEmpty(), false);
    QCOMPARE(CoreExportService::formatDisplayName(CoreExportService::Format::Xschem).isEmpty(), false);
    QCOMPARE(CoreExportService::formatDisplayName(CoreExportService::Format::Qucs).isEmpty(), false);
    QCOMPARE(CoreExportService::formatDisplayName(CoreExportService::Format::Json).isEmpty(), false);
    QVERIFY(!CoreExportService::sourceNameFilters().isEmpty());
    QVERIFY(!CoreExportService::converterBaseName(CoreExportService::Format::Gds).isEmpty());
    QVERIFY(!CoreExportService::converterBaseName(CoreExportService::Format::Xschem).isEmpty());
    QVERIFY(CoreExportService::coreViewMatchesFormat(CoreExportService::Format::Gds,
                                                     QStringLiteral("layout")));
    QVERIFY(CoreExportService::coreViewMatchesFormat(CoreExportService::Format::Xschem,
                                                     QStringLiteral("schematic")));
    QVERIFY(CoreExportService::coreViewMatchesFormat(CoreExportService::Format::Qucs,
                                                     QStringLiteral("schematic")));
    QVERIFY(CoreExportService::coreViewMatchesFormat(CoreExportService::Format::Json,
                                                     QStringLiteral("symbol")));
    QVERIFY(!CoreExportService::coreViewMatchesFormat(CoreExportService::Format::Gds,
                                                      QStringLiteral("schematic")));
}

/*!*********************************************************************************************************************
 * \brief Hits import/export early-fail paths (missing lib / missing converter) without rewriting Tools settings.
 **********************************************************************************************************************/
void CoreImportExportTest::importExportEarlyFail()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString gds = td.path() + QStringLiteral("/cell.gds");
    {
        QFile f(gds);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("GDS");
    }
    const QString room = td.path() + QStringLiteral("/cell.layout.room");
    {
        QFile f(room);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("room");
    }

    CoreImportService importer(&w);
    const auto importResults = importer.importFiles(
        CoreImportService::Format::Gds, QStringLiteral("missing_lib"), {gds}, false,
        [](const QString &) {});
    QVERIFY(!importResults.isEmpty());
    QVERIFY(!importResults.first().success);

    const auto importMissingSrc = importer.importFiles(
        CoreImportService::Format::Oas, QStringLiteral("missing_lib"),
        {td.path() + QStringLiteral("/nope.oas")}, false);
    QVERIFY(!importMissingSrc.isEmpty());

    CoreExportService exporter(&w);
    const auto exportResults = exporter.exportFiles(
        CoreExportService::Format::Gds, td.path() + QStringLiteral("/out"), {room});
    QVERIFY(!exportResults.isEmpty());
    // Converter may be present or missing; either way the call must not crash / write Tools.
    (void)exportResults.first().success;

    const auto exportBad = exporter.exportFiles(
        CoreExportService::Format::Json, td.path() + QStringLiteral("/out2"),
        {td.path() + QStringLiteral("/missing.room")});
    QVERIFY(!exportBad.isEmpty());
}
