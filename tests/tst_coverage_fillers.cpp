#include "tst_coverage_fillers.h"

#include "assistant/assistantagent.h"
#include "assistant/assistantchatpanel.h"
#include "assistant/assistantmcp.h"
#include "assistant/roommcpclient.h"
#include "assistant/securestore.h"
#include "exportdialog.h"
#include "importdialog.h"
#include "keybindings.h"
#include "mainwindow.h"
#include "property.h"
#include "room/converter_paths.h"
#include "room/roomKlayoutBridge.h"
#include "room/roomcellreader.h"
#include "snapshotscene.h"
#include "snapshotview.h"
#include "toolpickerdialog.h"
#include "view_tools.h"
#include "viewtoolstablewidget.h"

#include <QColor>
#include <QDialogButtonBox>
#include <QFile>
#include <QPointF>
#include <QRectF>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QVector>

#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief Properties API + load/save/resolve view tools (in-memory only).
 **********************************************************************************************************************/
void CoverageFillersTest::propertiesAndViewTools()
{
    Properties props;
    props.setDefault(QStringLiteral("Editor"), QStringLiteral("nedit"));
    props.set(QStringLiteral("Layout"), QStringLiteral("C:/tools/klayout.exe"));
    props.set(QStringLiteral("Schematic"), QStringLiteral("C:/tools/qucs-s.exe"));
    props.add(QStringLiteral("Layout"), QStringLiteral("alt"));
    QVERIFY(props.exists(QStringLiteral("Layout")));
    QVERIFY(!props.exists(QStringLiteral("Missing")));
    QVERIFY(props.isModified(QStringLiteral("Layout")));
    QVERIFY(!props.isModified(QStringLiteral("Editor")));
    QCOMPARE(props.get<QString>(QStringLiteral("Layout")), QStringLiteral("C:/tools/klayout.exe"));
    QCOMPARE(props.getVariant(QStringLiteral("Schematic")).toString(),
             QStringLiteral("C:/tools/qucs-s.exe"));
    QVERIFY(props.getValueCount(QStringLiteral("Layout")) >= 1);
    QVERIFY(props.count() >= 2);
    QVERIFY(!props.getList<QString>(QStringLiteral("Layout")).isEmpty());
    QVERIFY(!props.getMap().isEmpty());
    props.remove(QStringLiteral("Editor"));
    QVERIFY(!props.exists(QStringLiteral("Editor")));

    ViewToolEntry a;
    a.name = QStringLiteral("klayout");
    a.path = QStringLiteral("C:/klayout.exe");
    a.isDefault = true;
    ViewToolEntry b;
    b.name = QString();
    b.path = QStringLiteral("C:/other.exe");
    b.isDefault = false;
    ViewToolEntry emptyPath;
    emptyPath.name = QStringLiteral("skip");
    emptyPath.path = QString();

    saveViewTools(&props, QStringLiteral("Layout"), {a, b, emptyPath});
    QVERIFY(props.exists(viewToolsPropertyKey(QStringLiteral("Layout"))));
    const QVector<ViewToolEntry> loaded = loadViewTools(&props, QStringLiteral("Layout"));
    QVERIFY(loaded.size() >= 2);
    QCOMPARE(resolveViewToolPath(loaded, nullptr), QStringLiteral("C:/klayout.exe")); // single default
    QCOMPARE(resolveViewToolPath({}, nullptr), QString());
    QCOMPARE(resolveViewToolPath({a}, nullptr), a.path);
    (void)resolveToolLaunchPath(QString());
    (void)resolveToolLaunchPath(QStringLiteral("C:/plain.exe"));
    saveViewTools(&props, QStringLiteral("Layout"), {});
    // Legacy migration path
    Properties legacy;
    legacy.set(QStringLiteral("Schematic"), QStringLiteral("C:/qucs.exe"));
    QVERIFY(!loadViewTools(&legacy, QStringLiteral("Schematic")).isEmpty());
    QVERIFY(loadViewTools(nullptr, QStringLiteral("Layout")).isEmpty());
    saveViewTools(nullptr, QStringLiteral("Layout"), {a});

    ViewToolsTableWidget table;
    table.setAttribute(Qt::WA_DontShowOnScreen, true);
    table.setEntries({a, b});
    QVERIFY(table.entries().size() >= 1);
}

/*!*********************************************************************************************************************
 * \brief ToolPickerDialog accept path and SnapshotView paint branches (empty + strokes/labels).
 **********************************************************************************************************************/
void CoverageFillersTest::toolPickerAndSnapshotView()
{
    ViewToolEntry e1;
    e1.name = QStringLiteral("A");
    e1.path = QStringLiteral("C:/a.exe");
    ViewToolEntry e2;
    e2.name = QString();
    e2.path = QStringLiteral("C:/b/tool.exe");
    ToolPickerDialog dlg({e1, e2});
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    QTimer::singleShot(0, &dlg, [&dlg]() {
        // Must go through QDialogButtonBox::accepted so selectedIndex is set.
        if (auto *box = dlg.findChild<QDialogButtonBox *>()) {
            box->accepted();
        } else {
            dlg.accept();
        }
    });
    QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
    QVERIFY(!dlg.selectedPath().isEmpty());

    ToolPickerDialog empty({});
    empty.setAttribute(Qt::WA_DontShowOnScreen, true);
    QCOMPARE(empty.selectedPath(), QString());

    SnapshotView view;
    view.setAttribute(Qt::WA_DontShowOnScreen, true);
    view.resize(200, 160);
    view.show();
    QTest::qWait(20);
    view.clearScene(QStringLiteral("nothing"));
    QTest::qWait(10);

    SnapshotScene scene;
    scene.bounds = QRectF(0, 0, 0.5, 0.5); // forces min width/height in paint
    scene.yUp = true;
    SnapshotStroke poly;
    poly.filled = true;
    poly.color = QColor(Qt::red);
    poly.points << QPointF(0, 0) << QPointF(10, 0) << QPointF(10, 10);
    SnapshotStroke line;
    line.filled = false;
    line.color = QColor(Qt::blue);
    line.points << QPointF(0, 0) << QPointF(5, 5);
    SnapshotStroke dot;
    dot.filled = true;
    dot.color = QColor(Qt::green);
    dot.points << QPointF(1, 1);
    SnapshotStroke blank;
    scene.strokes = QVector<SnapshotStroke>{blank, poly, line, dot};
    SnapshotLabel lab;
    lab.text = QStringLiteral("N1");
    lab.pos = QPointF(2, 2);
    lab.color = QColor(Qt::black);
    SnapshotLabel emptyLab;
    emptyLab.text = QString();
    scene.labels = QVector<SnapshotLabel>{lab, emptyLab};
    view.setScene(scene);
    QTest::qWait(20);

    scene.yUp = false;
    view.setScene(scene);
    QTest::qWait(20);
}

/*!*********************************************************************************************************************
 * \brief SecureStore DPAPI round-trip and KeyBindings load/save into a temp Ini file (not DOOR).
 **********************************************************************************************************************/
void CoverageFillersTest::secureStoreAndKeyBindings()
{
    QVERIFY(SecureStore::protect(QByteArray()).isEmpty());
    QVERIFY(SecureStore::unprotect(QByteArray()).isEmpty());
    QVERIFY(SecureStore::unprotectFromBase64(QString()).isEmpty());

    const QString secret = QStringLiteral("door-test-secret");
    const QString b64 = SecureStore::protectToBase64(secret);
    QVERIFY(!b64.isEmpty());
    QCOMPARE(SecureStore::unprotectFromBase64(b64), secret);
    QVERIFY(SecureStore::protect(QByteArrayLiteral("x")).size() > 0);

    QVERIFY(!KeyBindings::catalog().isEmpty());
    QVERIFY(!KeyBindings::defaults().isEmpty());

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString ini = td.path() + QStringLiteral("/kb.ini");
    {
        QSettings s(ini, QSettings::IniFormat);
        QMap<QString, QKeySequence> map = KeyBindings::defaults();
        map.insert(QStringLiteral("reload"), QKeySequence());
        KeyBindings::save(s, map);
    }
    {
        QSettings s(ini, QSettings::IniFormat);
        const QMap<QString, QKeySequence> loaded = KeyBindings::load(s);
        QVERIFY(loaded.contains(QStringLiteral("reload")));
    }
}

/*!*********************************************************************************************************************
 * \brief converter_paths lookups and LIBMAN_NO_ROOM RoomCellReader / klayout bridge stubs.
 **********************************************************************************************************************/
void CoverageFillersTest::converterPathsAndNoRoomStubs()
{
    QVERIFY(!coreImportConverterNames().isEmpty());
    QVERIFY(!coreExportConverterNames().isEmpty());
    (void)findCoreConverterExecutable(QStringLiteral("gds_to_room"));
    (void)findCoreConverterExecutable(QStringLiteral("no_such_converter_zzzz"));
    // Do NOT call syncEmStudioRoomConverterPreferences — it can write EMStudio Preferences.

#ifdef LIBMAN_NO_ROOM
    RoomCellReader reader(QStringLiteral("C:/missing.room"));
    reader.coreCreate(QStringLiteral("c"), QStringLiteral("layout"), false);
    RoomCellReader::CoreHierarchy hier;
    QVERIFY(!reader.readHierarchy(hier));
    QVERIFY(!reader.getErrors().isEmpty());

    QStringList errs;
    QVERIFY(roomLayoutPathForKLayout(QStringLiteral("C:/missing.room"), &errs).isEmpty());
    QVERIFY(!errs.isEmpty());
    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString f = td.path() + QStringLiteral("/x.room");
    {
        QFile out(f);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write("x");
    }
    QVERIFY(!roomLayoutPathForKLayout(f, nullptr).isEmpty());
#else
    QSKIP("LIBMAN_NO_ROOM stubs not linked in this build");
#endif
}

/*!*********************************************************************************************************************
 * \brief AssistantChatPanel agent signal slots + RoomMcpClient construct/stop (no server start).
 **********************************************************************************************************************/
void CoverageFillersTest::assistantPanelAndRoomMcp()
{
    AssistantMcp mcp;
    mcp.registerTool(
        QStringLiteral("list_tools"), QStringLiteral("list"), QJsonObject(),
        [](const QJsonObject &) { return AssistantMcp::okResult(); });

    AssistantAgent agent;
    agent.setMcp(&mcp);
    agent.configure(QStringLiteral("k"), QStringLiteral("http://127.0.0.1:9/v1"),
                    QStringLiteral("m"));

    AssistantChatPanel panel;
    panel.setAttribute(Qt::WA_DontShowOnScreen, true);
    panel.setMcp(&mcp);
    panel.setAgent(&agent);
    panel.refreshModeUi();
    panel.show();
    QTest::qWait(20);

    QMetaObject::invokeMethod(&panel, "onAgentStatus", Qt::DirectConnection,
                              Q_ARG(QString, QStringLiteral("Calling model…")));
    QMetaObject::invokeMethod(&panel, "onThinkingTick", Qt::DirectConnection);
    QMetaObject::invokeMethod(&panel, "onAgentFinished", Qt::DirectConnection,
                              Q_ARG(QString, QStringLiteral("done")));
    QMetaObject::invokeMethod(&panel, "onAgentFailed", Qt::DirectConnection,
                              Q_ARG(QString, QStringLiteral("err")));
    QMetaObject::invokeMethod(&panel, "finishHeuristicReply", Qt::DirectConnection);
    QMetaObject::invokeMethod(&panel, "onStop", Qt::DirectConnection);
    panel.clearChat();
    // Never showTips() under offscreen.

    RoomMcpClient client;
    QVERIFY(!client.isReady());
    client.stop();
}

/*!*********************************************************************************************************************
 * \brief Extra Import/Export dialog slots without persisting DOOR Import/Export settings.
 **********************************************************************************************************************/
void CoverageFillersTest::importExportDialogBranches()
{
    MainWindow w(QString(), QString(), nullptr);
    w.setAttribute(Qt::WA_DontShowOnScreen, true);

    ImportDialog idlg(&w);
    idlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    QMetaObject::invokeMethod(&idlg, "on_radioFolder_toggled", Qt::DirectConnection, Q_ARG(bool, true));
    QMetaObject::invokeMethod(&idlg, "on_radioSingleFile_toggled", Qt::DirectConnection, Q_ARG(bool, true));
    QMetaObject::invokeMethod(&idlg, "on_btnClose_clicked", Qt::DirectConnection);

    ExportDialog edlg(&w);
    edlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    QMetaObject::invokeMethod(&edlg, "on_radioFolder_toggled", Qt::DirectConnection, Q_ARG(bool, true));
    QMetaObject::invokeMethod(&edlg, "on_radioSingleFile_toggled", Qt::DirectConnection, Q_ARG(bool, true));
    QMetaObject::invokeMethod(&edlg, "on_btnClose_clicked", Qt::DirectConnection);
}
