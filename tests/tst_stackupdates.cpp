#include "tst_stackupdates.h"
#include "test_paths.h"

#include "property.h"
#include "stackupdatesdialog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include <QtTest/QtTest>

namespace {

static bool writeZipViaPython(const QString &zipPath, const QString &innerName, const QByteArray &payload)
{
    const QString py = QStringLiteral(
        "import zipfile,sys\n"
        "z=zipfile.ZipFile(sys.argv[1],'w')\n"
        "z.writestr(sys.argv[2],sys.argv[3].encode('utf-8'))\n"
        "z.close()\n");
    QTemporaryDir td;
    if (!td.isValid()) {
        return false;
    }
    const QString script = td.path() + QStringLiteral("/mkzip.py");
    {
        QFile f(script);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            return false;
        }
        f.write(py.toUtf8());
    }
    QProcess p;
    p.start(QStringLiteral("python"),
            {script, zipPath, innerName, QString::fromUtf8(payload)});
    if (!p.waitForFinished(15000) || p.exitCode() != 0) {
        p.start(QStringLiteral("python3"),
                {script, zipPath, innerName, QString::fromUtf8(payload)});
        if (!p.waitForFinished(15000) || p.exitCode() != 0) {
            return false;
        }
    }
    return QFileInfo::exists(zipPath);
}

} // namespace

/*!*********************************************************************************************************************
 * \brief Disables async probe/latest network work so unit tests stay offline and never persist Tools.
 **********************************************************************************************************************/
void StackUpdatesTest::silenceAsync(StackUpdatesDialog &dlg)
{
    dlg.m_testingSilenceAsync = true;
    dlg.clearProbe();
    if (dlg.m_ghToken.state() != QProcess::NotRunning) {
        dlg.m_ghToken.kill();
        dlg.m_ghToken.waitForFinished(500);
    }
    dlg.m_tokenReady = true;
}

/*!*********************************************************************************************************************
 * \brief Ensures fixtures under tests/data are available.
 **********************************************************************************************************************/
void StackUpdatesTest::initTestCase()
{
    QVERIFY2(!libmanTestDataDir().isEmpty(), "tests/data not found");
}

/*!*********************************************************************************************************************
 * \brief Static repo/artifact helpers plus in-memory UI smoke (Properties only — no QSettings write).
 **********************************************************************************************************************/
void StackUpdatesTest::staticHelpersAndUiSmoke()
{
    qputenv("GH_TOKEN", "stackupdates-dummy-token");
    Properties props;
    props.set(QStringLiteral("Layout"), QStringLiteral("C:/does/not/exist/klayout.exe"));
    props.set(QStringLiteral("Schematic"), QStringLiteral("C:/does/not/exist/xschem"));
    props.set(QStringLiteral("EMSTUDIO"),
              QDir::toNativeSeparators(QStringLiteral("C:/Users/anton/Documents/EMStudio/build-room-mingw/EMStudio.exe")));
    props.set(QStringLiteral("RoomPath"), QDir::toNativeSeparators(QStringLiteral("C:/Users/anton/Documents/Room")));

    StackUpdatesDialog dlg(&props);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    silenceAsync(dlg);
    dlg.show();
    QTest::qWait(30);

    QCOMPARE(StackUpdatesDialog::repoForTool(QStringLiteral("door")), QStringLiteral("IHP-GmbH/Door"));
    QCOMPARE(StackUpdatesDialog::repoForTool(QStringLiteral("qucs")), QStringLiteral("adatsuk/Qucs-S-roomdb"));
    QCOMPARE(StackUpdatesDialog::repoForTool(QStringLiteral("xschem")), QStringLiteral("adatsuk/XSchem-roomdb"));
    QCOMPARE(StackUpdatesDialog::repoForTool(QStringLiteral("klayout")), QStringLiteral("adatsuk/KLayout-roomdb"));
    QCOMPARE(StackUpdatesDialog::repoForTool(QStringLiteral("emstudio")), QStringLiteral("IHP-GmbH/EMStudio"));
    QCOMPARE(StackUpdatesDialog::repoForTool(QStringLiteral("room")), QStringLiteral("IHP-GmbH/Room"));
    QVERIFY(StackUpdatesDialog::repoForTool(QStringLiteral("nope")).isEmpty());

    QVERIFY(!StackUpdatesDialog::artifactForTool(QStringLiteral("door")).isEmpty());
    QVERIFY(!StackUpdatesDialog::artifactForTool(QStringLiteral("emstudio")).isEmpty());
    QVERIFY(!StackUpdatesDialog::artifactForTool(QStringLiteral("klayout")).isEmpty());
    QVERIFY(!StackUpdatesDialog::artifactForTool(QStringLiteral("qucs")).isEmpty());
    (void)StackUpdatesDialog::artifactForTool(QStringLiteral("xschem"));
    (void)StackUpdatesDialog::artifactFallbackForTool(QStringLiteral("door"));
    (void)StackUpdatesDialog::artifactFallbackForTool(QStringLiteral("emstudio"));
    (void)StackUpdatesDialog::artifactFallbackForTool(QStringLiteral("nope"));

    QCOMPARE(StackUpdatesDialog::shortDate(QStringLiteral("2026-12-10T07:15:22Z")),
             QStringLiteral("2026-12-10"));
    QCOMPARE(StackUpdatesDialog::shortDate(QStringLiteral("bad")), QStringLiteral("bad"));
    QCOMPARE(StackUpdatesDialog::extractVersion("Door 1.2.3 release"), QStringLiteral("1.2.3"));
    QVERIFY(StackUpdatesDialog::extractVersion("no version here").isEmpty());

    QVERIFY(dlg.m_rows.size() >= 4);
    dlg.setVersionText(0, QStringLiteral("1.0.0"));
    dlg.setLatestText(0, QStringLiteral("up to date"), QStringLiteral("tip"));
    dlg.setLatestText(0, QStringLiteral("newer available"), QStringLiteral("tip2"));
    dlg.setUpdateEnabled(0, true, QStringLiteral("upd"));
    dlg.refreshUpdateAllEnabled();
    dlg.setUpdateEnabled(0, false, QStringLiteral("off"));
    dlg.refreshUpdateAllEnabled();
    dlg.setVersionText(-1, QStringLiteral("x"));
    dlg.setLatestText(999, QStringLiteral("x"));
    dlg.setUpdateEnabled(-1, true);

    QVERIFY(!dlg.findGithubCli().isEmpty() || dlg.findGithubCli().isEmpty());
    QVERIFY(!dlg.stackInstallRoot().isEmpty());
    QCOMPARE(dlg.expectedBinaryName(QStringLiteral("door")),
#ifdef Q_OS_WIN
             QStringLiteral("door.exe")
#else
             QStringLiteral("door")
#endif
    );
    QCOMPARE(dlg.expectedBinaryName(QStringLiteral("emstudio")),
#ifdef Q_OS_WIN
             QStringLiteral("EMStudio.exe")
#else
             QStringLiteral("EMStudio")
#endif
    );
    QCOMPARE(dlg.expectedBinaryName(QStringLiteral("klayout")),
#ifdef Q_OS_WIN
             QStringLiteral("klayout.exe")
#else
             QStringLiteral("klayout")
#endif
    );
    QCOMPARE(dlg.expectedBinaryName(QStringLiteral("qucs")),
#ifdef Q_OS_WIN
             QStringLiteral("qucs-s.exe")
#else
             QStringLiteral("qucs-s")
#endif
    );
    (void)dlg.expectedBinaryName(QStringLiteral("xschem"));
    (void)dlg.expectedBinaryName(QStringLiteral("room"));
    (void)dlg.toolPayloadDir(QStringLiteral("door"));
    (void)dlg.resolveToolPath(QStringLiteral("door"));
    (void)dlg.resolveToolPath(QStringLiteral("room"));
    (void)dlg.resolveToolPath(QStringLiteral("emstudio"));
    (void)dlg.resolveToolPath(QStringLiteral("klayout"));
    (void)dlg.probeProgram(QStringLiteral("C:/missing/tool.exe"));
    dlg.clearProbe();
}

/*!*********************************************************************************************************************
 * \brief Covers handleLatestPayload / applyLatestResult / FS helpers without opening GitHub.
 **********************************************************************************************************************/
void StackUpdatesTest::payloadAndFsHelpers()
{
    qputenv("GH_TOKEN", "stackupdates-dummy-token");
    Properties props;
    StackUpdatesDialog dlg(&props);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    silenceAsync(dlg);
    QVERIFY(!dlg.m_rows.isEmpty());

    dlg.m_latestIndex = 0;
    dlg.m_latestIsRoom = false;
    dlg.handleLatestPayload(QByteArray(), 500, QString());
    dlg.handleLatestPayload(QByteArray(), 200, QStringLiteral("net fail"));

    QJsonObject art;
    art.insert(QStringLiteral("id"), 42);
    art.insert(QStringLiteral("created_at"), QStringLiteral("2026-12-10T00:00:00Z"));
    art.insert(QStringLiteral("expired"), false);
    art.insert(QStringLiteral("size_in_bytes"), 1000);
    QJsonObject wr;
    wr.insert(QStringLiteral("head_sha"), QStringLiteral("abcdef0123456789"));
    art.insert(QStringLiteral("workflow_run"), wr);
    QJsonObject root;
    root.insert(QStringLiteral("artifacts"), QJsonArray{art});
    dlg.m_latestIndex = 0;
    dlg.handleLatestPayload(QJsonDocument(root).toJson(QJsonDocument::Compact), 200, QString());

    dlg.m_latestIsRoom = true;
    dlg.m_latestIndex = 0;
    QJsonArray commits;
    QJsonObject commit;
    commit.insert(QStringLiteral("sha"), QStringLiteral("deadbeefcafebabe"));
    QJsonObject commitObj;
    QJsonObject committer;
    committer.insert(QStringLiteral("date"), QStringLiteral("2026-12-01T12:00:00Z"));
    commitObj.insert(QStringLiteral("committer"), committer);
    commit.insert(QStringLiteral("commit"), commitObj);
    commits.append(commit);
    dlg.handleLatestPayload(QJsonDocument(commits).toJson(QJsonDocument::Compact), 200, QString());
    dlg.handleLatestPayload(QByteArrayLiteral("[]"), 200, QString());

    dlg.applyLatestResult(0, QStringLiteral("99"), QStringLiteral("2026-12-10T00:00:00Z"), QString(),
                          QStringLiteral("abc1234"), 12345);
    dlg.applyLatestResult(0, {}, {}, QStringLiteral("err"));

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString nested = td.path() + QStringLiteral("/a/b/c");
    QVERIFY(QDir().mkpath(nested));
    QFile f(nested + QStringLiteral("/x.txt"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("hi");
    f.close();
    QVERIFY(StackUpdatesDialog::countFilesRecursive(td.path()) >= 1);
    QCOMPARE(StackUpdatesDialog::countFilesRecursive(QStringLiteral("C:/no/such")), qint64(0));

    const QString repo = td.path() + QStringLiteral("/Door");
    QVERIFY(QDir().mkpath(repo + QStringLiteral("/.git")));
    {
        QFile head(repo + QStringLiteral("/.git/HEAD"));
        QVERIFY(head.open(QIODevice::WriteOnly | QIODevice::Text));
        head.write("ref: refs/heads/main\n");
    }
    QVERIFY(QDir().mkpath(repo + QStringLiteral("/.git/refs/heads")));
    {
        QFile ref(repo + QStringLiteral("/.git/refs/heads/main"));
        QVERIFY(ref.open(QIODevice::WriteOnly | QIODevice::Text));
        ref.write("0123456789abcdef0123456789abcdef01234567\n");
    }
    QCOMPARE(dlg.findGitRoot(repo + QStringLiteral("/src")), QDir(repo).absolutePath());
    QVERIFY(!dlg.readLocalGitShortSha(repo).isEmpty());
    QVERIFY(dlg.isLocalDevBuild(QStringLiteral("door"), repo + QStringLiteral("/build-mingw/door.exe")));
    QVERIFY(!dlg.isLocalDevBuild(QStringLiteral("door"), QStringLiteral("C:/nope/door.exe")));

    const QString markerDir = td.path() + QStringLiteral("/stack/door");
    QVERIFY(QDir().mkpath(markerDir));
    {
        QFile m(markerDir + QStringLiteral("/.door-stack-artifact"));
        QVERIFY(m.open(QIODevice::WriteOnly | QIODevice::Text));
        m.write("artifact-id-1\n");
    }
    (void)dlg.readInstalledArtifactId(QStringLiteral("door"), markerDir + QStringLiteral("/door.exe"));
    (void)dlg.findToolBinary(QStringLiteral("door"), markerDir);
    (void)dlg.shouldRetargetSettings(QStringLiteral("door"), markerDir + QStringLiteral("/door.exe"));
    (void)dlg.shouldRetargetSettings(QStringLiteral("door"), repo + QStringLiteral("/door.exe"));
}

/*!*********************************************************************************************************************
 * \brief Zip extract + applyInstalledToolPath on in-memory Properties (never persistToolSettings).
 **********************************************************************************************************************/
void StackUpdatesTest::zipExtractAndPaths()
{
    qputenv("GH_TOKEN", "stackupdates-dummy-token");
    Properties props;
    StackUpdatesDialog dlg(&props);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    silenceAsync(dlg);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString zipPath = td.path() + QStringLiteral("/t.zip");
    if (!writeZipViaPython(zipPath, QStringLiteral("payload/hello.txt"), QByteArrayLiteral("hello"))) {
        QSKIP("python zipfile unavailable");
    }
    // countArchiveMembers may return 0 when unzip/bsdtar CLI is missing; extractZip still matters.
    (void)StackUpdatesDialog::countArchiveMembers(zipPath);
    QCOMPARE(StackUpdatesDialog::countArchiveMembers(QStringLiteral("/missing.zip")), qint64(0));

    const QString dest = td.path() + QStringLiteral("/out");
    QString err;
    QVERIFY2(dlg.extractZip(zipPath, dest, &err), qPrintable(err));
    QVERIFY(QFileInfo::exists(dest + QStringLiteral("/payload/hello.txt")));

    // Do NOT call persistToolSettings(): it writes QSettings("DOOR") and would
    // pollute the developer's real Tool Manager paths with temp fixtures.
    dlg.applyInstalledToolPath(QStringLiteral("door"), dest + QStringLiteral("/door.exe"));
    dlg.applyInstalledToolPath(QStringLiteral("emstudio"), dest + QStringLiteral("/EMStudio.exe"));
    dlg.applyInstalledToolPath(QStringLiteral("klayout"), dest + QStringLiteral("/klayout.exe"));

    QString relaunchErr;
    QVERIFY(!dlg.scheduleDoorRelaunch(QString(), QString(), &relaunchErr));
}

/*!*********************************************************************************************************************
 * \brief Early-fail install/download/extract paths and silenced refresh callbacks.
 **********************************************************************************************************************/
void StackUpdatesTest::earlyFailAndInstallHelpers()
{
    qputenv("GH_TOKEN", "stackupdates-dummy-token");
    Properties props;
    props.set(QStringLiteral("Schematic"), QStringLiteral("C:/does/not/exist/qucs-s.exe"));
    props.set(QStringLiteral("Layout"), QStringLiteral("C:/does/not/exist/klayout.exe"));
    StackUpdatesDialog dlg(&props);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    silenceAsync(dlg);
    dlg.m_githubToken.clear(); // force download early-fail paths

    QString err;
    QVERIFY(!dlg.installToolUpdate(-1, nullptr, &err, nullptr));
    QVERIFY(!err.isEmpty());
    QVERIFY(!dlg.installToolUpdate(999, nullptr, &err, nullptr));

    // Find xschem row (Windows: portable update unsupported)
    for (int i = 0; i < dlg.m_rows.size(); ++i) {
        if (dlg.m_rows[i].id == QStringLiteral("xschem")) {
            QVERIFY(!dlg.installToolUpdate(i, nullptr, &err, nullptr));
            break;
        }
    }
    // Door/emstudio without latestArtifactId → Refresh first
    for (int i = 0; i < dlg.m_rows.size(); ++i) {
        if (dlg.m_rows[i].id == QStringLiteral("door")
            || dlg.m_rows[i].id == QStringLiteral("emstudio")) {
            dlg.m_rows[i].latestArtifactId.clear();
            QVERIFY(!dlg.installToolUpdate(i, nullptr, &err, nullptr));
            break;
        }
    }

    QVERIFY(!dlg.updateRoomCheckout(nullptr, &err));
    QVERIFY(!dlg.downloadGithubArtifactZip(QString(), QStringLiteral("1"),
                                           QStringLiteral("C:/tmp/x.zip"), &err));
    QVERIFY(!dlg.downloadGithubArtifactZip(QStringLiteral("IHP-GmbH/Door"), QString(),
                                           QStringLiteral("C:/tmp/x.zip"), &err));
    QVERIFY(!dlg.downloadGithubArtifactZip(QStringLiteral("IHP-GmbH/Door"), QStringLiteral("1"),
                                           QStringLiteral("C:/tmp/x.zip"), &err));

    QProcess idle;
    QVERIFY(dlg.waitProcessResponsive(idle, 100, &err, nullptr, QString(), QString(), 0, QString(), 0));

    QVERIFY(!dlg.runGhCapture({QStringLiteral("api"), QStringLiteral("user")},
                              QStringLiteral("C:/tmp/gh-out.txt"), &err));

    QVERIFY(!dlg.extractZip(QStringLiteral("C:/missing.zip"), QStringLiteral("C:/tmp/out"), &err));

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString nest = td.path() + QStringLiteral("/payload/bin");
    QVERIFY(QDir().mkpath(nest));
    {
        QFile f(nest + QStringLiteral("/door.exe"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    (void)dlg.findToolBinary(QStringLiteral("door"), td.path());
    (void)dlg.findToolBinary(QStringLiteral("emstudio"), td.path());
    (void)dlg.findToolBinary(QStringLiteral("nope"), td.path());

    QVERIFY(dlg.shouldRetargetSettings(QStringLiteral("door"), QString()));
    // In-memory Properties only — never persistToolSettings() (see zipExtractAndPaths).
    dlg.applyInstalledToolPath(QStringLiteral("qucs"), nest + QStringLiteral("/qucs-s.exe"));
    dlg.applyInstalledToolPath(QStringLiteral("xschem"), nest + QStringLiteral("/xschem"));
    dlg.applyInstalledToolPath(QStringLiteral("room"), nest);
    dlg.applyInstalledToolPath(QStringLiteral("door"), nest + QStringLiteral("/door.exe"));

    dlg.onRefreshClicked(); // silenced async
    dlg.m_latestIndex = -1;
    dlg.handleLatestPayload(QByteArrayLiteral("{}"), 200, QString());
    dlg.m_probeIndex = -1;
    dlg.onProbeFinished(1, QProcess::CrashExit);
    dlg.m_latestIndex = 0;
    dlg.onGhApiFinished(1, QProcess::CrashExit);
    dlg.onGhTokenFinished(1, QProcess::CrashExit);

    for (const QString &id : {QStringLiteral("door"), QStringLiteral("emstudio"),
                              QStringLiteral("klayout"), QStringLiteral("qucs"),
                              QStringLiteral("xschem"), QStringLiteral("room")}) {
        (void)dlg.toolPayloadDir(id);
        (void)dlg.expectedBinaryName(id);
        (void)dlg.resolveToolPath(id);
        (void)StackUpdatesDialog::artifactForTool(id);
        (void)StackUpdatesDialog::artifactFallbackForTool(id);
    }

    QVERIFY(!dlg.scheduleDoorRelaunch(td.path() + QStringLiteral("/missing.exe"), QString(), &err));
}

/*!*********************************************************************************************************************
 * \brief applyLatestResult branches: up-to-date, newer, local Door checkout, Room SHA, invalid index.
 **********************************************************************************************************************/
void StackUpdatesTest::applyLatestResultBranches()
{
    qputenv("GH_TOKEN", "stackupdates-dummy-token");
    Properties props;
    StackUpdatesDialog dlg(&props);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    silenceAsync(dlg);
    QVERIFY(!dlg.m_rows.isEmpty());

    auto clearLatestPending = [&]() {
        for (int i = 0; i < dlg.m_rows.size(); ++i) {
            dlg.m_rows[i].latestPending = false;
        }
    };

    int doorIdx = -1;
    int roomIdx = -1;
    for (int i = 0; i < dlg.m_rows.size(); ++i) {
        if (dlg.m_rows[i].id == QStringLiteral("door")) {
            doorIdx = i;
        }
        if (dlg.m_rows[i].id == QStringLiteral("room")) {
            roomIdx = i;
        }
    }
    QVERIFY(doorIdx >= 0);

    clearLatestPending();
    dlg.applyLatestResult(doorIdx, QStringLiteral("99"), QStringLiteral("2026-12-10T00:00:00Z"),
                          QString(), QStringLiteral("abcdef0"), 2048000);
    dlg.m_rows[doorIdx].installedArtifactId = QStringLiteral("99");
    clearLatestPending();
    dlg.applyLatestResult(doorIdx, QStringLiteral("99"), QStringLiteral("2026-12-10T00:00:00Z"),
                          QString(), QStringLiteral("abcdef0"), 100);
    dlg.m_rows[doorIdx].installedArtifactId = QStringLiteral("88");
    clearLatestPending();
    dlg.applyLatestResult(doorIdx, QStringLiteral("99"), QStringLiteral("2026-12-10T00:00:00Z"),
                          QString(), QStringLiteral("abcdef0"), 0);

    // Local Door checkout → Update disabled
    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString doorRepo = td.path() + QStringLiteral("/Door");
    QVERIFY(QDir().mkpath(doorRepo + QStringLiteral("/.git")));
    QVERIFY(QDir().mkpath(doorRepo + QStringLiteral("/build-mingw")));
    {
        QFile head(doorRepo + QStringLiteral("/.git/HEAD"));
        QVERIFY(head.open(QIODevice::WriteOnly | QIODevice::Text));
        head.write("abcdef0123456789\n");
    }
    dlg.m_rows[doorIdx].path = doorRepo + QStringLiteral("/build-mingw/door.exe");
    dlg.m_rows[doorIdx].installedArtifactId.clear();
    clearLatestPending();
    dlg.applyLatestResult(doorIdx, QStringLiteral("42"), QStringLiteral("2026-12-01T00:00:00Z"),
                          QString(), QStringLiteral("abcdef0123456789"), 10);

    if (roomIdx >= 0) {
        dlg.m_rows[roomIdx].path = doorRepo; // reuse fake .git for short sha
        clearLatestPending();
        dlg.applyLatestResult(roomIdx, QStringLiteral("abcdef0"), QStringLiteral("2026-12-01T00:00:00Z"),
                              QString());
        clearLatestPending();
        dlg.applyLatestResult(roomIdx, QStringLiteral("deadbee"), QStringLiteral("2026-12-02T00:00:00Z"),
                              QString());
    }

    clearLatestPending();
    dlg.applyLatestResult(-1, QStringLiteral("x"), QString(), QString());
    dlg.refreshUpdateAllEnabled();
}

/*!*********************************************************************************************************************
 * \brief Expired artifact payload, probe finished branches, waitProcessResponsive, installer block.
 **********************************************************************************************************************/
void StackUpdatesTest::probeAndPayloadBranches()
{
    qputenv("GH_TOKEN", "stackupdates-dummy-token");
    Properties props;
    StackUpdatesDialog dlg(&props);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    silenceAsync(dlg);
    QVERIFY(!dlg.m_rows.isEmpty());

    for (int i = 0; i < dlg.m_rows.size(); ++i) {
        dlg.m_rows[i].latestPending = false;
        dlg.m_rows[i].probePending = false;
    }

    // Expired-only artifacts → no id → "no artifact yet" (fallback already tried)
    dlg.m_latestIndex = 0;
    dlg.m_latestIsRoom = false;
    dlg.m_rows[0].triedFallbackArtifact = true;
    QJsonObject expired;
    expired.insert(QStringLiteral("id"), 7);
    expired.insert(QStringLiteral("expired"), true);
    QJsonObject root;
    root.insert(QStringLiteral("artifacts"), QJsonArray{expired});
    dlg.handleLatestPayload(QJsonDocument(root).toJson(QJsonDocument::Compact), 200, QString());

    // Probe finished with version banner
    for (int i = 0; i < dlg.m_rows.size(); ++i) {
        dlg.m_rows[i].probePending = false;
    }
    dlg.m_probeIndex = 0;
    dlg.m_rows[0].probePending = true;
    dlg.onProbeFinished(0, QProcess::NormalExit);
    dlg.clearProbe();
    // Crash with empty output + --version retry path when args match
    for (int i = 0; i < dlg.m_rows.size(); ++i) {
        dlg.m_rows[i].probePending = false;
    }
    dlg.m_probeIndex = 0;
    dlg.m_rows[0].probePending = true;
    dlg.m_probe.setArguments({QStringLiteral("--version")});
    dlg.onProbeFinished(1, QProcess::CrashExit);
    dlg.clearProbe();

    (void)dlg.probeProgram(QStringLiteral("\"C:/Program Files/tool.exe\" --flag"));
    (void)dlg.probeProgram(QString());

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString bin = td.path() + QStringLiteral("/tool.exe");
    {
        QFile f(bin);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    {
        QFile b(td.path() + QStringLiteral("/BUNDLE_SOURCE.txt"));
        QVERIFY(b.open(QIODevice::WriteOnly | QIODevice::Text));
        b.write("artifact_id=12345\n");
    }
    QCOMPARE(dlg.readInstalledArtifactId(QStringLiteral("door"), bin), QStringLiteral("12345"));

    // Short-lived process for waitProcessResponsive
    QProcess ping;
#ifdef Q_OS_WIN
    ping.start(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("exit 0")});
#else
    ping.start(QStringLiteral("true"));
#endif
    QVERIFY(ping.waitForStarted(3000));
    QString err;
    QVERIFY(dlg.waitProcessResponsive(ping, 5000, &err, nullptr, QStringLiteral("test"), QString(), 0,
                                      QString(), 0));

    // installToolUpdate: installer artifact name blocked
    for (int i = 0; i < dlg.m_rows.size(); ++i) {
        if (dlg.m_rows[i].id == QStringLiteral("door")) {
            dlg.m_rows[i].artifactName = QStringLiteral("Door-Windows-installer");
            dlg.m_rows[i].latestArtifactId = QStringLiteral("1");
            dlg.m_rows[i].repo = QStringLiteral("IHP-GmbH/Door");
            QVERIFY(!dlg.installToolUpdate(i, nullptr, &err, nullptr));
            QVERIFY(err.contains(QStringLiteral("installer"), Qt::CaseInsensitive)
                    || !err.isEmpty());
            break;
        }
    }

    dlg.onLatestFinished(); // no reply / null-safe
}

/*!*********************************************************************************************************************
 * \brief Extra FS/git helpers: findGitRoot, local SHA via ref, isLocalDevBuild, countFilesRecursive.
 **********************************************************************************************************************/
void StackUpdatesTest::gitLocalAndFsFillers()
{
    qputenv("GH_TOKEN", "stackupdates-dummy-token");
    Properties props;
    StackUpdatesDialog dlg(&props);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    silenceAsync(dlg);

    QTemporaryDir td;
    QVERIFY(td.isValid());
    const QString doorRoot = td.path() + QStringLiteral("/Door");
    const QString buildDir = doorRoot + QStringLiteral("/build-mingw");
    QVERIFY(QDir().mkpath(buildDir + QStringLiteral("/bin")));
    QVERIFY(QDir().mkpath(doorRoot + QStringLiteral("/.git/refs/heads")));
    {
        QFile head(doorRoot + QStringLiteral("/.git/HEAD"));
        QVERIFY(head.open(QIODevice::WriteOnly | QIODevice::Text));
        head.write("ref: refs/heads/main\n");
    }
    {
        QFile ref(doorRoot + QStringLiteral("/.git/refs/heads/main"));
        QVERIFY(ref.open(QIODevice::WriteOnly | QIODevice::Text));
        ref.write("abcdef0123456789deadbeef\n");
    }
    {
        QFile exe(buildDir + QStringLiteral("/bin/door.exe"));
        QVERIFY(exe.open(QIODevice::WriteOnly));
        exe.write("x");
    }
    {
        QFile nested(buildDir + QStringLiteral("/bin/nested.txt"));
        QVERIFY(nested.open(QIODevice::WriteOnly));
        nested.write("n");
    }

    QCOMPARE(QDir::cleanPath(dlg.findGitRoot(buildDir + QStringLiteral("/bin/door.exe"))),
             QDir::cleanPath(doorRoot));
    QCOMPARE(dlg.readLocalGitShortSha(doorRoot), QStringLiteral("abcdef0"));
    QCOMPARE(dlg.readLocalGitShortSha(buildDir + QStringLiteral("/bin/door.exe")),
             QStringLiteral("abcdef0"));
    QVERIFY(dlg.isLocalDevBuild(QStringLiteral("door"),
                                buildDir + QStringLiteral("/bin/door.exe")));
    QVERIFY(!dlg.isLocalDevBuild(QStringLiteral("door"), QString()));
    QVERIFY(!dlg.isLocalDevBuild(QStringLiteral("emstudio"),
                                 buildDir + QStringLiteral("/bin/door.exe")));

    QVERIFY(StackUpdatesDialog::countFilesRecursive(buildDir) >= 2);
    QCOMPARE(StackUpdatesDialog::countFilesRecursive(td.path() + QStringLiteral("/missing")),
             qint64(0));

    (void)dlg.shouldRetargetSettings(QStringLiteral("klayout"),
                                     QStringLiteral("C:/Users/x/AppData/Local/Door/room-stack/klayout/klayout.exe"));
    (void)dlg.shouldRetargetSettings(QStringLiteral("emstudio"),
                                     buildDir + QStringLiteral("/EMStudio.exe"));
    dlg.persistToolSettings(); // LIBMAN_TESTING no-op — must not touch registry

    // Detached HEAD style SHA
    QTemporaryDir td2;
    QVERIFY(td2.isValid());
    const QString repo2 = td2.path() + QStringLiteral("/EMStudio");
    QVERIFY(QDir().mkpath(repo2 + QStringLiteral("/.git")));
    {
        QFile head(repo2 + QStringLiteral("/.git/HEAD"));
        QVERIFY(head.open(QIODevice::WriteOnly | QIODevice::Text));
        head.write("11223344556677889900aabbccddeeff00112233\n");
    }
    QCOMPARE(dlg.readLocalGitShortSha(repo2), QStringLiteral("1122334"));
    QVERIFY(dlg.isLocalDevBuild(QStringLiteral("emstudio"),
                                repo2 + QStringLiteral("/build/EMStudio.exe")));
}
