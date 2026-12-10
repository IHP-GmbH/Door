#include "stackupdatesdialog.h"
#include "ui_stackupdatesdialog.h"

#include "property.h"
#include "view_tools.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkRequest>
#include <QProcessEnvironment>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

StackUpdatesDialog::StackUpdatesDialog(Properties *properties, QWidget *parent)
    : QDialog(parent)
    , m_ui(new Ui::StackUpdatesDialog)
    , m_properties(properties)
{
    m_ui->setupUi(this);
    setWindowTitle(tr("Check for updates"));

    connect(m_ui->btnRefresh, &QPushButton::clicked, this, &StackUpdatesDialog::onRefreshClicked);
    connect(m_ui->btnUpdateAll, &QPushButton::clicked, this, &StackUpdatesDialog::onUpdateAllClicked);
    connect(&m_probe, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &StackUpdatesDialog::onProbeFinished);
    connect(&m_ghToken, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &StackUpdatesDialog::onGhTokenFinished);
    connect(&m_ghApi, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            &StackUpdatesDialog::onGhApiFinished);

    m_ghExe = findGithubCli();

    buildRows();
    refreshUpdateAllEnabled();
    ensureGithubToken();
    QTimer::singleShot(0, this, &StackUpdatesDialog::startProbes);
}

StackUpdatesDialog::~StackUpdatesDialog()
{
    clearProbe();
    if (m_ghApi.state() != QProcess::NotRunning) {
        m_ghApi.kill();
        m_ghApi.waitForFinished(500);
    }
    if (m_latestReply) {
        m_latestReply->abort();
        m_latestReply->deleteLater();
        m_latestReply = nullptr;
    }
    delete m_ui;
}

QString StackUpdatesDialog::repoForTool(const QString &toolId)
{
    if (toolId == QLatin1String("door")) {
        return QStringLiteral("IHP-GmbH/Door");
    }
    if (toolId == QLatin1String("qucs")) {
        return QStringLiteral("adatsuk/Qucs-S-roomdb");
    }
    if (toolId == QLatin1String("xschem")) {
        return QStringLiteral("adatsuk/XSchem-roomdb");
    }
    if (toolId == QLatin1String("klayout")) {
        return QStringLiteral("adatsuk/KLayout-roomdb");
    }
    if (toolId == QLatin1String("emstudio")) {
        return QStringLiteral("IHP-GmbH/EMStudio");
    }
    if (toolId == QLatin1String("room")) {
        return QStringLiteral("IHP-GmbH/Room");
    }
    return {};
}

QString StackUpdatesDialog::artifactFallbackForTool(const QString &toolId)
{
#ifdef Q_OS_WIN
    // Portable zip may not exist yet on CI; installer artifact still proves Latest works.
    if (toolId == QLatin1String("door")) {
        return QStringLiteral("door-windows-installer");
    }
    if (toolId == QLatin1String("emstudio")) {
        return QStringLiteral("emstudio-windows-installer");
    }
#else
    Q_UNUSED(toolId);
#endif
    return {};
}

QString StackUpdatesDialog::artifactForTool(const QString &toolId)
{
#ifdef Q_OS_WIN
    if (toolId == QLatin1String("door")) {
        return QStringLiteral("door-windows");
    }
    if (toolId == QLatin1String("qucs")) {
        return QStringLiteral("qucs-s-windows");
    }
    if (toolId == QLatin1String("klayout")) {
        return QStringLiteral("klayout-windows");
    }
    if (toolId == QLatin1String("emstudio")) {
        return QStringLiteral("emstudio-windows");
    }
    if (toolId == QLatin1String("xschem")) {
        return {}; // no native Windows portable yet
    }
#else
    // Prefer Rocky 8 portable names (glibc 2.28); Door updater can refine later.
    if (toolId == QLatin1String("door")) {
        return QStringLiteral("door-rhel8");
    }
    if (toolId == QLatin1String("qucs")) {
        return QStringLiteral("qucs-s-rocky8");
    }
    if (toolId == QLatin1String("xschem")) {
        return QStringLiteral("xschem-rocky8");
    }
    if (toolId == QLatin1String("klayout")) {
        return QStringLiteral("klayout-rocky8");
    }
    if (toolId == QLatin1String("emstudio")) {
        return QStringLiteral("emstudio-linux-rocky8");
    }
#endif
    return {};
}

QString StackUpdatesDialog::shortDate(const QString &isoUtc)
{
    // 2026-11-26T13:11:10Z → 2026-11-26
    if (isoUtc.size() >= 10) {
        return isoUtc.left(10);
    }
    return isoUtc;
}

void StackUpdatesDialog::buildRows()
{
    QGridLayout *grid = m_ui->toolsGrid;
    while (QLayoutItem *item = grid->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }
    m_rows.clear();

    const QStringList ids = {QStringLiteral("door"), QStringLiteral("qucs"), QStringLiteral("xschem"),
                             QStringLiteral("klayout"), QStringLiteral("emstudio"),
                             QStringLiteral("room")};
    const QStringList names = {QStringLiteral("Door"), QStringLiteral("Qucs-S"),
                               QStringLiteral("Xschem"), QStringLiteral("KLayout"),
                               QStringLiteral("EMStudio"), QStringLiteral("Room")};

    int row = 0;
    auto *hdrName = new QLabel(tr("Tool"), this);
    auto *hdrPath = new QLabel(tr("Path"), this);
    auto *hdrVer = new QLabel(tr("Installed"), this);
    auto *hdrLatest = new QLabel(tr("Latest"), this);
    QFont bold = hdrName->font();
    bold.setBold(true);
    for (QLabel *h : {hdrName, hdrPath, hdrVer, hdrLatest}) {
        h->setFont(bold);
    }
    grid->addWidget(hdrName, row, 0);
    grid->addWidget(hdrPath, row, 1);
    grid->addWidget(hdrVer, row, 2);
    grid->addWidget(hdrLatest, row, 3);
    ++row;

    for (int i = 0; i < ids.size(); ++i) {
        ToolRow entry;
        entry.id = ids.at(i);
        entry.displayName = names.at(i);
        entry.path = resolveToolPath(entry.id);
        entry.repo = repoForTool(entry.id);
        entry.artifactName = artifactForTool(entry.id);
        entry.installedArtifactId = readInstalledArtifactId(entry.id, entry.path);

        auto *nameLbl = new QLabel(entry.displayName, this);
        entry.pathLabel = new QLabel(this);
        entry.pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        entry.pathLabel->setWordWrap(true);
        if (entry.path.isEmpty()) {
            entry.pathLabel->setText(
#ifdef Q_OS_WIN
                entry.id == QStringLiteral("xschem")
                    ? tr("(not set — Windows: use WSL / not bundled yet)")
                    : tr("(not set)")
#else
                tr("(not set)")
#endif
            );
            entry.pathLabel->setStyleSheet(QStringLiteral("color: gray;"));
        } else {
            entry.pathLabel->setText(QDir::toNativeSeparators(entry.path));
            entry.pathLabel->setToolTip(entry.pathLabel->text());
        }

        entry.versionLabel = new QLabel(entry.path.isEmpty() ? tr("—") : tr("loading…"), this);
        entry.latestLabel = new QLabel(tr("…"), this);
        entry.latestLabel->setStyleSheet(QStringLiteral("color: gray;"));

        entry.updateButton = new QPushButton(tr("Update"), this);
        entry.updateButton->setProperty("toolIndex", i);
        entry.updateButton->setEnabled(false);
        entry.updateButton->setToolTip(tr("Checking for updates…"));
        connect(entry.updateButton, &QPushButton::clicked, this, &StackUpdatesDialog::onRowUpdateClicked);

        grid->addWidget(nameLbl, row, 0);
        grid->addWidget(entry.pathLabel, row, 1);
        grid->addWidget(entry.versionLabel, row, 2);
        grid->addWidget(entry.latestLabel, row, 3);
        grid->addWidget(entry.updateButton, row, 4);
        m_rows.append(entry);
        ++row;
    }

    grid->setColumnStretch(1, 1);
}

QString StackUpdatesDialog::findGitRoot(const QString &path) const
{
    if (path.isEmpty()) {
        return {};
    }
    QFileInfo fi(path);
    QDir dir = fi.isDir() ? QDir(fi.absoluteFilePath()) : fi.absoluteDir();
    for (int i = 0; i < 8; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral(".git")))) {
            return dir.absolutePath();
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return {};
}

QString StackUpdatesDialog::readLocalGitShortSha(const QString &repoPath) const
{
    const QString root = QFileInfo(repoPath).isDir() && QFileInfo::exists(QDir(repoPath).filePath(QStringLiteral(".git")))
                             ? repoPath
                             : findGitRoot(repoPath);
    if (root.isEmpty()) {
        return {};
    }
    QFile head(QDir(root).filePath(QStringLiteral(".git/HEAD")));
    if (!head.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    const QByteArray line = head.readLine().trimmed();
    head.close();
    if (line.startsWith("ref: ")) {
        QFile ref(QDir(root).filePath(QStringLiteral(".git/") + QString::fromUtf8(line.mid(5))));
        if (!ref.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return {};
        }
        return QString::fromUtf8(ref.readLine().trimmed()).left(7);
    }
    return QString::fromUtf8(line).left(7);
}

bool StackUpdatesDialog::isLocalDevBuild(const QString &toolId, const QString &path) const
{
    if (path.isEmpty()) {
        return false;
    }
    const QString root = findGitRoot(path);
    if (root.isEmpty()) {
        return false;
    }
    const QString rootName = QFileInfo(root).fileName().toLower();
    // Match checkout folder to tool (Door, EMStudio, Qucs-S-roomdb, …).
    if (toolId == QLatin1String("door") && !rootName.contains(QLatin1String("door"))) {
        return false;
    }
    if (toolId == QLatin1String("emstudio") && !rootName.contains(QLatin1String("emstudio"))) {
        return false;
    }
    if (toolId == QLatin1String("qucs")
        && !rootName.contains(QLatin1String("qucs"))) {
        return false;
    }
    if (toolId == QLatin1String("klayout")
        && !rootName.contains(QLatin1String("klayout"))) {
        return false;
    }
    // Binary lives under a source checkout (build-mingw, build-local-*, release, …).
    const QString norm = QDir::fromNativeSeparators(path).toLower();
    return norm.contains(QLatin1String("/build"))
           || norm.contains(QLatin1String("/release"))
           || norm.contains(QLatin1String("/debug"))
           || norm.contains(QLatin1String("/bin-release"));
}

QString StackUpdatesDialog::readInstalledArtifactId(const QString &toolId, const QString &path) const
{
    Q_UNUSED(toolId);
    if (path.isEmpty()) {
        return {};
    }

    QStringList candidates;
    const QFileInfo fi(path);
    if (fi.isDir()) {
        candidates << QDir(path).filePath(QStringLiteral("BUNDLE_SOURCE.txt"));
    } else {
        const QDir dir = fi.absoluteDir();
        candidates << dir.filePath(QStringLiteral("BUNDLE_SOURCE.txt"));
        candidates << dir.filePath(QStringLiteral("../BUNDLE_SOURCE.txt"));
        // Linux room-stack layout: …/lib/room-stack/<tool>/…/BUNDLE_SOURCE.txt
        QDir climb = dir;
        for (int i = 0; i < 5; ++i) {
            candidates << climb.filePath(QStringLiteral("BUNDLE_SOURCE.txt"));
            if (!climb.cdUp()) {
                break;
            }
        }
    }

    for (const QString &c : candidates) {
        QFile f(c);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        while (!f.atEnd()) {
            const QByteArray line = f.readLine().trimmed();
            if (line.startsWith("artifact_id=")) {
                return QString::fromUtf8(line.mid(12)).trimmed();
            }
        }
    }
    return {};
}

QString StackUpdatesDialog::resolveToolPath(const QString &toolId) const
{
    if (!m_properties) {
        return {};
    }

    if (toolId == QStringLiteral("door")) {
        return QCoreApplication::applicationFilePath();
    }
    if (toolId == QStringLiteral("room")) {
        if (m_properties->exists(QStringLiteral("RoomPath"))) {
            return m_properties->get<QString>(QStringLiteral("RoomPath")).trimmed();
        }
        return {};
    }
    if (toolId == QStringLiteral("qucs") || toolId == QStringLiteral("xschem")) {
        const QVector<ViewToolEntry> tools = loadViewTools(m_properties, QStringLiteral("Schematic"));
        for (const ViewToolEntry &e : tools) {
            const QString n = e.name.toLower();
            const QString p = resolveToolLaunchPath(e.path);
            if (toolId == QStringLiteral("qucs")
                && (n.contains(QStringLiteral("qucs")) || p.toLower().contains(QStringLiteral("qucs")))) {
                return p;
            }
            if (toolId == QStringLiteral("xschem")
                && (n.contains(QStringLiteral("xschem"))
                    || p.toLower().contains(QStringLiteral("xschem")))) {
                return p;
            }
        }
        if (m_properties->exists(QStringLiteral("Schematic"))) {
            const QString p =
                resolveToolLaunchPath(m_properties->get<QString>(QStringLiteral("Schematic")));
            const QString pl = p.toLower();
            if (toolId == QStringLiteral("qucs") && pl.contains(QStringLiteral("qucs"))) {
                return p;
            }
            if (toolId == QStringLiteral("xschem") && pl.contains(QStringLiteral("xschem"))) {
                return p;
            }
        }
        return {};
    }
    if (toolId == QStringLiteral("klayout")) {
        const QString fromViews =
            resolveToolLaunchPath(resolveViewToolPath(loadViewTools(m_properties, QStringLiteral("Layout")),
                                                      const_cast<StackUpdatesDialog *>(this)));
        if (!fromViews.isEmpty()) {
            return fromViews;
        }
        if (m_properties->exists(QStringLiteral("Layout"))) {
            return resolveToolLaunchPath(m_properties->get<QString>(QStringLiteral("Layout")));
        }
        return {};
    }
    if (toolId == QStringLiteral("emstudio")) {
        const QString fromViews =
            resolveToolLaunchPath(resolveViewToolPath(loadViewTools(m_properties, QStringLiteral("EM")),
                                                      const_cast<StackUpdatesDialog *>(this)));
        if (!fromViews.isEmpty()) {
            return fromViews;
        }
        if (m_properties->exists(QStringLiteral("EMSTUDIO"))) {
            return resolveToolLaunchPath(m_properties->get<QString>(QStringLiteral("EMSTUDIO")));
        }
        return {};
    }
    return {};
}

QString StackUpdatesDialog::probeProgram(const QString &path) const
{
    if (path.isEmpty()) {
        return {};
    }
    QString trimmed = path.trimmed();
    if (trimmed.startsWith(QLatin1Char('"'))) {
        const int end = trimmed.indexOf(QLatin1Char('"'), 1);
        if (end > 1) {
            return trimmed.mid(1, end - 1);
        }
    }
    const QStringList parts = QProcess::splitCommand(trimmed);
    return parts.isEmpty() ? trimmed : parts.first();
}

void StackUpdatesDialog::clearProbe()
{
    if (m_probe.state() != QProcess::NotRunning) {
        m_probe.kill();
        m_probe.waitForFinished(500);
    }
    m_probeIndex = -1;
}

void StackUpdatesDialog::ensureGithubToken()
{
    // Prefer Settings → Tools → GitHub → GH_TOKEN (DPAPI at rest).
    if (m_properties && m_properties->exists(QStringLiteral("GH_TOKEN"))) {
        m_githubToken = m_properties->get<QString>(QStringLiteral("GH_TOKEN")).trimmed();
    }
    if (m_githubToken.isEmpty()) {
        m_githubToken = qEnvironmentVariable("GH_TOKEN").trimmed();
    }
    if (m_githubToken.isEmpty()) {
        m_githubToken = qEnvironmentVariable("GITHUB_TOKEN").trimmed();
    }
    if (!m_githubToken.isEmpty()) {
        m_tokenReady = true;
        return;
    }

    const QString gh = findGithubCli();
    if (gh.isEmpty()) {
        m_tokenReady = true; // proceed unauthenticated (may 401 on private repos)
        return;
    }
    m_ghToken.setProgram(gh);
    m_ghToken.setArguments({QStringLiteral("auth"), QStringLiteral("token")});
    m_ghToken.start();
}

void StackUpdatesDialog::onGhTokenFinished(int exitCode, QProcess::ExitStatus status)
{
    if (status == QProcess::NormalExit && exitCode == 0) {
        m_githubToken = QString::fromUtf8(m_ghToken.readAllStandardOutput()).trimmed();
    }
    m_tokenReady = true;
    // If probes already finished, kick latest checks now.
    bool anyProbe = false;
    for (const ToolRow &r : m_rows) {
        if (r.probePending) {
            anyProbe = true;
            break;
        }
    }
    if (!anyProbe) {
        startLatestChecks();
    }
}

void StackUpdatesDialog::startProbes()
{
#ifdef LIBMAN_TESTING
    if (m_testingSilenceAsync) {
        return;
    }
#endif
    clearProbe();
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].path.isEmpty()) {
            setVersionText(i, tr("not found"));
            m_rows[i].probePending = false;
        } else if (m_rows[i].id == QStringLiteral("room")) {
            const QFileInfo fi(m_rows[i].path);
            setVersionText(i, fi.exists() ? tr("present") : tr("missing"));
            m_rows[i].probePending = false;
        } else {
            m_rows[i].probePending = true;
            setVersionText(i, tr("loading…"));
        }
        setLatestText(i, tr("…"));
        m_rows[i].latestPending = true;
    }
    runNextProbe();
}

void StackUpdatesDialog::runNextProbe()
{
    m_probeIndex = -1;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].probePending) {
            m_probeIndex = i;
            break;
        }
    }
    if (m_probeIndex < 0) {
        if (m_tokenReady) {
            startLatestChecks();
        }
        return;
    }

    const QString prog = probeProgram(m_rows[m_probeIndex].path);
    if (prog.isEmpty() || !QFileInfo::exists(prog)) {
        setVersionText(m_probeIndex, tr("not found"));
        m_rows[m_probeIndex].probePending = false;
        runNextProbe();
        return;
    }

    m_probe.setProgram(prog);
    m_probe.setArguments({QStringLiteral("--version")});
    m_probe.setWorkingDirectory(QFileInfo(prog).absolutePath());
    m_probe.start();
    if (!m_probe.waitForStarted(2000)) {
        m_probe.setArguments({QStringLiteral("-v")});
        m_probe.start();
        if (!m_probe.waitForStarted(2000)) {
            setVersionText(m_probeIndex, tr("unreachable"));
            m_rows[m_probeIndex].probePending = false;
            runNextProbe();
        }
    }
}

void StackUpdatesDialog::onProbeFinished(int exitCode, QProcess::ExitStatus status)
{
    Q_UNUSED(exitCode);
    if (m_probeIndex < 0 || m_probeIndex >= m_rows.size()) {
        return;
    }
    const int idx = m_probeIndex;
    m_rows[idx].probePending = false;

    const QByteArray out = m_probe.readAllStandardOutput() + m_probe.readAllStandardError();
    if (status != QProcess::NormalExit && out.isEmpty()) {
        if (m_probe.arguments().value(0) == QStringLiteral("--version")) {
            m_rows[idx].probePending = true;
            m_probe.setArguments({QStringLiteral("-v")});
            m_probe.start();
            if (m_probe.waitForStarted(2000)) {
                return;
            }
            m_rows[idx].probePending = false;
        }
        setVersionText(idx, tr("unknown"));
    } else {
        const QString ver = extractVersion(out);
        setVersionText(idx, ver.isEmpty() ? tr("installed") : ver);
    }
    runNextProbe();
}

void StackUpdatesDialog::startLatestChecks()
{
#ifdef LIBMAN_TESTING
    if (m_testingSilenceAsync) {
        return;
    }
#endif
    m_latestIndex = -1;
    for (int i = 0; i < m_rows.size(); ++i) {
        m_rows[i].latestPending = true;
        m_rows[i].triedFallbackArtifact = false;
        setLatestText(i, tr("checking…"));
        setUpdateEnabled(i, false, tr("Checking for updates…"));
    }
    refreshUpdateAllEnabled();
    runNextLatest();
}

void StackUpdatesDialog::runNextLatest()
{
#ifdef LIBMAN_TESTING
    if (m_testingSilenceAsync) {
        // Unit tests call applyLatestResult / handleLatestPayload directly; do not open network.
        return;
    }
#endif
    m_latestIndex = -1;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].latestPending) {
            m_latestIndex = i;
            break;
        }
    }
    if (m_latestIndex < 0) {
        m_ui->lblStatus->setText(
            tr("Latest = newest non-expired GitHub Actions artifact (or Room HEAD). "
               "Update installs into %%LOCALAPPDATA%%\\Door\\room-stack\\."));
        return;
    }

    ToolRow &row = m_rows[m_latestIndex];
#ifdef Q_OS_WIN
    if (row.id == QStringLiteral("xschem")) {
        applyLatestResult(m_latestIndex, {}, {}, tr("no Windows artifact (use WSL)"));
        return;
    }
#endif
    if (row.id == QStringLiteral("room")) {
        requestRoomLatest(m_latestIndex);
        return;
    }
    if (row.artifactName.isEmpty() || row.repo.isEmpty()) {
        applyLatestResult(m_latestIndex, {}, {}, tr("no CI artifact mapping"));
        return;
    }
    requestArtifactLatest(m_latestIndex);
}

bool StackUpdatesDialog::startGhApi(const QString &endpoint)
{
    if (m_ghExe.isEmpty()) {
        return false;
    }
    if (m_ghApi.state() != QProcess::NotRunning) {
        m_ghApi.kill();
        m_ghApi.waitForFinished(500);
    }
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!m_githubToken.isEmpty()) {
        env.insert(QStringLiteral("GH_TOKEN"), m_githubToken);
        env.insert(QStringLiteral("GITHUB_TOKEN"), m_githubToken);
    }
    m_ghApi.setProcessEnvironment(env);
    m_ghApi.setProgram(m_ghExe);
    m_ghApi.setArguments({QStringLiteral("api"), endpoint});
    m_ghApi.start();
    return true;
}

void StackUpdatesDialog::startNetworkGet(const QUrl &url)
{
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", "Door-StackUpdates/1.0");
    if (!m_githubToken.isEmpty()) {
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_githubToken.toUtf8());
    }
    if (m_latestReply) {
        m_latestReply->abort();
        m_latestReply->deleteLater();
    }
    m_latestReply = m_nam.get(req);
    connect(m_latestReply, &QNetworkReply::finished, this, &StackUpdatesDialog::onLatestFinished);
}

void StackUpdatesDialog::requestArtifactLatest(int index)
{
    const ToolRow &row = m_rows.at(index);
    m_latestIsRoom = false;
    const QString endpoint =
        QStringLiteral("repos/%1/actions/artifacts?name=%2&per_page=20")
            .arg(row.repo, row.artifactName);
    if (startGhApi(endpoint)) {
        return;
    }
    if (!QSslSocket::supportsSsl()) {
        applyLatestResult(index, {}, {},
                          tr("no TLS (install OpenSSL next to door.exe, or add gh to PATH)"));
        return;
    }
    startNetworkGet(QUrl(QStringLiteral("https://api.github.com/%1").arg(endpoint)));
}

void StackUpdatesDialog::requestRoomLatest(int index)
{
    Q_UNUSED(index);
    m_latestIsRoom = true;
    const QString endpoint = QStringLiteral("repos/IHP-GmbH/Room/commits?per_page=1");
    if (startGhApi(endpoint)) {
        return;
    }
    if (!QSslSocket::supportsSsl()) {
        applyLatestResult(index, {}, {},
                          tr("no TLS (install OpenSSL next to door.exe, or add gh to PATH)"));
        return;
    }
    startNetworkGet(QUrl(QStringLiteral("https://api.github.com/%1").arg(endpoint)));
}

void StackUpdatesDialog::onGhApiFinished(int exitCode, QProcess::ExitStatus status)
{
    const QByteArray body = m_ghApi.readAllStandardOutput();
    const QByteArray errOut = m_ghApi.readAllStandardError();
    if (status != QProcess::NormalExit || exitCode != 0) {
        QString err = QString::fromUtf8(errOut).trimmed();
        if (err.isEmpty()) {
            err = tr("gh api failed (exit %1)").arg(exitCode);
        }
        // Keep message short for the Latest cell.
        const int nl = err.indexOf(QLatin1Char('\n'));
        if (nl > 0) {
            err = err.left(nl).trimmed();
        }
        handleLatestPayload({}, 400, err);
        return;
    }
    handleLatestPayload(body, 200, {});
}

void StackUpdatesDialog::onLatestFinished()
{
    QNetworkReply *reply = m_latestReply;
    m_latestReply = nullptr;
    if (!reply) {
        return;
    }
    reply->deleteLater();

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    QString netError;
    if (reply->error() != QNetworkReply::NoError || status >= 400) {
        netError = reply->errorString();
        if (status == 401 || status == 403) {
            netError = tr("GitHub auth required (Settings → Tools → GitHub → GH_TOKEN)");
        } else if (status > 0) {
            netError = tr("HTTP %1").arg(status);
        }
    }
    handleLatestPayload(body, status, netError);
}

void StackUpdatesDialog::handleLatestPayload(const QByteArray &body, int httpStatus,
                                             const QString &netError)
{
    const int idx = m_latestIndex;
    if (idx < 0 || idx >= m_rows.size()) {
        return;
    }

    if (!netError.isEmpty() || httpStatus >= 400) {
        applyLatestResult(idx, {}, {},
                          netError.isEmpty() ? tr("HTTP %1").arg(httpStatus) : netError);
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (m_latestIsRoom || m_rows[idx].id == QStringLiteral("room")) {
        QString sha;
        QString date;
        if (doc.isArray() && !doc.array().isEmpty()) {
            const QJsonObject o = doc.array().at(0).toObject();
            sha = o.value(QStringLiteral("sha")).toString().left(7);
            date = o.value(QStringLiteral("commit"))
                       .toObject()
                       .value(QStringLiteral("committer"))
                       .toObject()
                       .value(QStringLiteral("date"))
                       .toString();
        }
        if (sha.isEmpty()) {
            applyLatestResult(idx, {}, {}, tr("no commits"));
        } else {
            applyLatestResult(idx, sha, date, {});
        }
        return;
    }

    QString artId;
    QString created;
    QString headSha;
    qint64 sizeBytes = 0;
    if (doc.isObject()) {
        const QJsonArray arts = doc.object().value(QStringLiteral("artifacts")).toArray();
        for (const QJsonValue &v : arts) {
            const QJsonObject a = v.toObject();
            if (a.value(QStringLiteral("expired")).toBool()) {
                continue;
            }
            artId = QString::number(a.value(QStringLiteral("id")).toVariant().toLongLong());
            created = a.value(QStringLiteral("created_at")).toString();
            headSha = a.value(QStringLiteral("workflow_run"))
                          .toObject()
                          .value(QStringLiteral("head_sha"))
                          .toString();
            sizeBytes = a.value(QStringLiteral("size_in_bytes")).toVariant().toLongLong();
            if (!artId.isEmpty()) {
                break;
            }
        }
    }
    if (artId.isEmpty()) {
        const QString fallback = artifactFallbackForTool(m_rows[idx].id);
        if (!fallback.isEmpty() && !m_rows[idx].triedFallbackArtifact) {
            m_rows[idx].triedFallbackArtifact = true;
            m_rows[idx].artifactName = fallback;
            requestArtifactLatest(idx);
            return;
        }
        applyLatestResult(idx, {}, {}, tr("no artifact yet (%1)").arg(m_rows[idx].artifactName));
        return;
    }
    applyLatestResult(idx, artId, created, {}, headSha, sizeBytes);
}

void StackUpdatesDialog::applyLatestResult(int index, const QString &artifactId,
                                           const QString &createdAt, const QString &error,
                                           const QString &ciHeadSha, qint64 sizeBytes)
{
    if (index < 0 || index >= m_rows.size()) {
        return;
    }
    m_rows[index].latestPending = false;
    m_rows[index].latestArtifactId.clear();
    m_rows[index].latestCreatedAt.clear();
    m_rows[index].latestSizeBytes = 0;

    if (!error.isEmpty()) {
        // Show the reason in-cell (was only a tooltip "—", which looked like a blank failure).
        setLatestText(index, error, error);
        setUpdateEnabled(index, false, error);
        refreshUpdateAllEnabled();
        runNextLatest();
        return;
    }

    const QString date = shortDate(createdAt);
    QString text;
    QString tip;
    bool upToDate = false;
    bool updateAvailable = false;

    if (m_rows[index].id == QStringLiteral("room")) {
        m_rows[index].latestArtifactId = artifactId;
        m_rows[index].latestCreatedAt = createdAt;
        const QString localSha = readLocalGitShortSha(m_rows[index].path);
        text = artifactId; // short SHA
        if (!date.isEmpty()) {
            text += QStringLiteral(" (%1)").arg(date);
        }
        if (!localSha.isEmpty() && localSha == artifactId) {
            text += QStringLiteral(" · ") + tr("up to date");
            tip = tr("Local Room matches GitHub HEAD (%1)").arg(artifactId);
            upToDate = true;
        } else if (!localSha.isEmpty()) {
            text += QStringLiteral(" · ") + tr("newer");
            tip = tr("Local %1 → GitHub %2").arg(localSha, artifactId);
            updateAvailable = true;
        } else {
            tip = tr("Room HEAD on GitHub");
            updateAvailable = !artifactId.isEmpty();
        }
    } else {
        m_rows[index].latestArtifactId = artifactId;
        m_rows[index].latestCreatedAt = createdAt;
        m_rows[index].latestSizeBytes = sizeBytes;
        text = date.isEmpty() ? artifactId : date;
        tip = tr("CI artifact %1 (id=%2%3)")
                  .arg(m_rows[index].artifactName, artifactId,
                       sizeBytes > 0
                           ? QStringLiteral(", %1 MB").arg(double(sizeBytes) / (1024.0 * 1024.0), 0, 'f', 1)
                           : QString());

        if (!m_rows[index].installedArtifactId.isEmpty()
            && m_rows[index].installedArtifactId == artifactId) {
            text = date.isEmpty() ? tr("up to date") : tr("%1 (up to date)").arg(date);
            tip = tr("artifact_id=%1").arg(artifactId);
            upToDate = true;
        } else if (!m_rows[index].installedArtifactId.isEmpty()) {
            text = date.isEmpty() ? tr("update available") : tr("%1 (newer)").arg(date);
            tip = tr("installed artifact_id=%1 → latest=%2")
                      .arg(m_rows[index].installedArtifactId, artifactId);
            updateAvailable = true;
        } else {
            const QString localSha = readLocalGitShortSha(m_rows[index].path);
            const QString ciShort = ciHeadSha.left(7);
            if (isLocalDevBuild(m_rows[index].id, m_rows[index].path)) {
                // Keep Settings on the local tree; Update is for room-stack installs only.
                text += QStringLiteral(" · ") + tr("local build");
                tip = tr("Local source-tree build%1 — Update disabled. "
                         "Point Settings at a room-stack install to receive CI updates.")
                          .arg(localSha.isEmpty()
                                   ? QString()
                                   : QStringLiteral(" (%1)").arg(localSha));
                updateAvailable = false;
            } else if (!localSha.isEmpty() && !ciShort.isEmpty() && localSha == ciShort) {
                text += QStringLiteral(" · ") + tr("up to date");
                tip = tr("Local git %1 matches CI").arg(localSha);
                upToDate = true;
            } else {
                updateAvailable = !artifactId.isEmpty();
            }
        }
    }

    // Never offer in-app Update while Settings still point at a local build tree.
    if (m_rows[index].id != QStringLiteral("room")
        && isLocalDevBuild(m_rows[index].id, m_rows[index].path)) {
        updateAvailable = false;
    }

    setLatestText(index, text, tip);
    if (upToDate) {
        setUpdateEnabled(index, false, tip.isEmpty() ? tr("Already on the latest build.") : tip);
    } else if (updateAvailable) {
        setUpdateEnabled(index, true,
                         tip.isEmpty() ? tr("Download CI artifact and install into room-stack.")
                                       : tip);
    } else {
        setUpdateEnabled(index, false, tip);
    }
    refreshUpdateAllEnabled();
    runNextLatest();
}

QString StackUpdatesDialog::extractVersion(const QByteArray &raw)
{
    const QString text = QString::fromLocal8Bit(raw);
    static const QRegularExpression re(
        QStringLiteral(R"((?i)\bv?(\d+\.\d+(?:\.\d+)?(?:[-._][A-Za-z0-9]+)?)\b)"));
    const QRegularExpressionMatch m = re.match(text);
    return m.hasMatch() ? m.captured(1) : QString();
}

void StackUpdatesDialog::setVersionText(int index, const QString &text)
{
    if (index < 0 || index >= m_rows.size() || !m_rows[index].versionLabel) {
        return;
    }
    m_rows[index].versionLabel->setText(text);
}

void StackUpdatesDialog::setLatestText(int index, const QString &text, const QString &tooltip)
{
    if (index < 0 || index >= m_rows.size() || !m_rows[index].latestLabel) {
        return;
    }
    m_rows[index].latestLabel->setText(text);
    m_rows[index].latestLabel->setToolTip(tooltip);
    m_rows[index].latestLabel->setStyleSheet(
        text.contains(QStringLiteral("newer")) || text.contains(QStringLiteral("update available"))
            ? QStringLiteral("color: #a60;")
            : (text.contains(QStringLiteral("up to date")) ? QStringLiteral("color: green;")
                                                           : QStringLiteral("color: gray;")));
}

void StackUpdatesDialog::setUpdateEnabled(int index, bool enabled, const QString &tooltip)
{
    if (index < 0 || index >= m_rows.size() || !m_rows[index].updateButton) {
        return;
    }
    m_rows[index].updateButton->setEnabled(enabled);
    if (!tooltip.isEmpty()) {
        m_rows[index].updateButton->setToolTip(tooltip);
    }
}

void StackUpdatesDialog::refreshUpdateAllEnabled()
{
    bool any = false;
    for (const ToolRow &r : m_rows) {
        if (r.updateButton && r.updateButton->isEnabled()) {
            any = true;
            break;
        }
    }
    if (m_ui && m_ui->btnUpdateAll) {
        m_ui->btnUpdateAll->setEnabled(any);
        m_ui->btnUpdateAll->setToolTip(
            any ? tr("Download/install from CI is not wired yet.")
                : tr("All listed tools are up to date or have no update available."));
    }
}

void StackUpdatesDialog::onRefreshClicked()
{
    if (m_ghApi.state() != QProcess::NotRunning) {
        m_ghApi.kill();
        m_ghApi.waitForFinished(500);
    }
    if (m_latestReply) {
        m_latestReply->abort();
        m_latestReply->deleteLater();
        m_latestReply = nullptr;
    }
    for (int i = 0; i < m_rows.size(); ++i) {
        m_rows[i].path = resolveToolPath(m_rows[i].id);
        m_rows[i].artifactName = artifactForTool(m_rows[i].id);
        m_rows[i].installedArtifactId = readInstalledArtifactId(m_rows[i].id, m_rows[i].path);
        m_rows[i].triedFallbackArtifact = false;
        if (m_rows[i].pathLabel) {
            if (m_rows[i].path.isEmpty()) {
                m_rows[i].pathLabel->setText(tr("(not set)"));
            } else {
                m_rows[i].pathLabel->setText(QDir::toNativeSeparators(m_rows[i].path));
            }
        }
    }
    ensureGithubToken();
    startProbes();
}

void StackUpdatesDialog::onUpdateAllClicked()
{
    QVector<int> targets;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].updateButton && m_rows[i].updateButton->isEnabled()) {
            targets.append(i);
        }
    }
    if (targets.isEmpty()) {
        QMessageBox::information(this, tr("Update all"), tr("Nothing to update."));
        return;
    }

    QProgressDialog progress(tr("Updating tools…"), tr("Cancel"), 0, targets.size(), this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);

    QStringList okList;
    QStringList failList;
    QString doorNewExe;
    bool anyRetarget = false;
    for (int n = 0; n < targets.size(); ++n) {
        if (progress.wasCanceled()) {
            break;
        }
        const int index = targets[n];
        progress.setLabelText(tr("Updating %1…").arg(m_rows[index].displayName));
        progress.setValue(n);
        QCoreApplication::processEvents();

        QString err;
        QString resultPath;
        if (installToolUpdate(index, &progress, &err, &resultPath)) {
            okList << m_rows[index].displayName;
            if (m_rows[index].id == QStringLiteral("door")) {
                doorNewExe = resultPath;
                m_rows[index].path = resultPath;
                if (m_rows[index].pathLabel) {
                    m_rows[index].pathLabel->setText(QDir::toNativeSeparators(resultPath));
                    m_rows[index].pathLabel->setStyleSheet(QString());
                }
            } else if (m_rows[index].id != QStringLiteral("room")) {
                // End-user installs: retarget Settings → new binary.
                // Local builds: install into room-stack but keep Settings paths.
                if (shouldRetargetSettings(m_rows[index].id, m_rows[index].path)) {
                    applyInstalledToolPath(m_rows[index].id, resultPath);
                    anyRetarget = true;
                    m_rows[index].path = resultPath;
                    if (m_rows[index].pathLabel) {
                        m_rows[index].pathLabel->setText(QDir::toNativeSeparators(resultPath));
                        m_rows[index].pathLabel->setStyleSheet(QString());
                    }
                }
            }
            m_rows[index].installedArtifactId = m_rows[index].latestArtifactId;
            setUpdateEnabled(index, false, tr("Installed."));
            const QString date = shortDate(m_rows[index].latestCreatedAt);
            setLatestText(index,
                          date.isEmpty() ? tr("up to date") : tr("%1 (up to date)").arg(date),
                          m_rows[index].id == QStringLiteral("room")
                              ? tr("Room HEAD pulled")
                              : tr("artifact_id=%1").arg(m_rows[index].latestArtifactId));
        } else if (!progress.wasCanceled()) {
            failList << QStringLiteral("%1: %2").arg(m_rows[index].displayName, err);
        }
    }
    progress.setValue(targets.size());
    if (anyRetarget) {
        persistToolSettings();
    }
    refreshUpdateAllEnabled();

    if (!doorNewExe.isEmpty() && failList.isEmpty()) {
        QString relaunchErr;
        if (!scheduleDoorRelaunch(doorNewExe, QString(), &relaunchErr)) {
            QMessageBox::warning(
                this, tr("Update all"),
                tr("Installed Door to:\n%1\n\nCould not schedule restart:\n%2")
                    .arg(doorNewExe, relaunchErr));
            return;
        }
        QMessageBox::information(
            this, tr("Update all"),
            tr("Updated: %1.\n\nDoor will restart from the new build now.")
                .arg(okList.join(QStringLiteral(", "))));
        QCoreApplication::quit();
        return;
    }

    QString msg;
    if (!okList.isEmpty()) {
        msg += tr("Updated: %1.").arg(okList.join(QStringLiteral(", ")));
    }
    if (!failList.isEmpty()) {
        if (!msg.isEmpty()) {
            msg += QLatin1Char('\n');
        }
        msg += tr("Failed:\n%1").arg(failList.join(QLatin1Char('\n')));
    }
    QMessageBox::information(this, tr("Update all"), msg.isEmpty() ? tr("Cancelled.") : msg);
}

void StackUpdatesDialog::onRowUpdateClicked()
{
    auto *btn = qobject_cast<QPushButton *>(sender());
    if (!btn) {
        return;
    }
    const int index = btn->property("toolIndex").toInt();
    if (index < 0 || index >= m_rows.size()) {
        return;
    }

#ifdef Q_OS_WIN
    if (m_rows[index].id == QStringLiteral("xschem")) {
        QMessageBox::information(
            this, tr("Update %1").arg(m_rows[index].displayName),
            tr("Xschem has no native Windows portable bundle yet. Use WSL or a Linux host."));
        return;
    }
#endif

    QProgressDialog progress(tr("Updating %1…").arg(m_rows[index].displayName), tr("Cancel"), 0, 0,
                             this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    // Determinate bar once download size is known (see waitProcessResponsive).
    if (m_rows[index].latestSizeBytes > 0) {
        progress.setRange(0, 1000);
    }
    progress.show();
    QCoreApplication::processEvents();

    QString err;
    QString resultPath;
    if (!installToolUpdate(index, &progress, &err, &resultPath)) {
        if (!progress.wasCanceled()) {
            QMessageBox::warning(this, tr("Update %1").arg(m_rows[index].displayName), err);
        }
        return;
    }

    bool retargeted = false;
    if (m_rows[index].id != QStringLiteral("door")
        && m_rows[index].id != QStringLiteral("room")) {
        if (shouldRetargetSettings(m_rows[index].id, m_rows[index].path)) {
            applyInstalledToolPath(m_rows[index].id, resultPath);
            persistToolSettings();
            retargeted = true;
            m_rows[index].path = resultPath;
            if (m_rows[index].pathLabel) {
                m_rows[index].pathLabel->setText(QDir::toNativeSeparators(resultPath));
                m_rows[index].pathLabel->setStyleSheet(QString());
                m_rows[index].pathLabel->setToolTip(m_rows[index].pathLabel->text());
            }
        }
    } else if (m_rows[index].id == QStringLiteral("door")) {
        // Door relaunches the new binary; Settings has no Door path entry.
        m_rows[index].path = resultPath;
        if (m_rows[index].pathLabel) {
            m_rows[index].pathLabel->setText(QDir::toNativeSeparators(resultPath));
            m_rows[index].pathLabel->setToolTip(m_rows[index].pathLabel->text());
        }
    }

    m_rows[index].installedArtifactId = m_rows[index].latestArtifactId;
    setUpdateEnabled(index, false, tr("Installed."));
    const QString date = shortDate(m_rows[index].latestCreatedAt);
    setLatestText(index, date.isEmpty() ? tr("up to date") : tr("%1 (up to date)").arg(date),
                  m_rows[index].id == QStringLiteral("room")
                      ? tr("Room HEAD pulled")
                      : tr("artifact_id=%1").arg(m_rows[index].latestArtifactId));
    refreshUpdateAllEnabled();

    if (m_rows[index].id == QStringLiteral("door")) {
        QString relaunchErr;
        if (!scheduleDoorRelaunch(resultPath, QString(), &relaunchErr)) {
            QMessageBox::warning(
                this, tr("Update Door"),
                tr("Door installed to:\n%1\n\nCould not schedule restart:\n%2\n"
                   "Start it manually from that path.")
                    .arg(resultPath, relaunchErr));
            return;
        }
        QMessageBox::information(
            this, tr("Update Door"),
            tr("Door installed to:\n%1\n\nThis window will close; the new build starts next.")
                .arg(resultPath));
        QCoreApplication::quit();
        return;
    }

    QString done;
    if (m_rows[index].id == QStringLiteral("room")) {
        done = tr("Room updated (git pull --ff-only):\n%1").arg(resultPath);
    } else {
        done = tr("%1 installed to:\n%2").arg(m_rows[index].displayName, resultPath);
        if (retargeted) {
            done += QLatin1Char('\n')
                    + tr("Settings → Tools path updated to this install.");
        } else if (isLocalDevBuild(m_rows[index].id, m_rows[index].path)) {
            done += QLatin1Char('\n')
                    + tr("Local build path left unchanged in Settings.");
        }
    }
    QMessageBox::information(this, tr("Update %1").arg(m_rows[index].displayName), done);
}

QString StackUpdatesDialog::stackInstallRoot() const
{
#ifdef Q_OS_WIN
    const QString local = QString::fromLocal8Bit(qgetenv("LOCALAPPDATA"));
    if (!local.isEmpty()) {
        return QDir(local).filePath(QStringLiteral("Door/room-stack"));
    }
#endif
    return QDir::home().filePath(QStringLiteral(".local/lib/room-stack"));
}

QString StackUpdatesDialog::toolPayloadDir(const QString &toolId) const
{
    return QDir(stackInstallRoot()).filePath(toolId);
}

QString StackUpdatesDialog::expectedBinaryName(const QString &toolId) const
{
#ifdef Q_OS_WIN
    if (toolId == QLatin1String("door")) {
        return QStringLiteral("door.exe");
    }
    if (toolId == QLatin1String("qucs")) {
        return QStringLiteral("qucs-s.exe");
    }
    if (toolId == QLatin1String("klayout")) {
        return QStringLiteral("klayout.exe");
    }
    if (toolId == QLatin1String("emstudio")) {
        return QStringLiteral("EMStudio.exe");
    }
    if (toolId == QLatin1String("xschem")) {
        return QStringLiteral("xschem.exe");
    }
#else
    if (toolId == QLatin1String("door")) {
        return QStringLiteral("door");
    }
    if (toolId == QLatin1String("qucs")) {
        return QStringLiteral("qucs-s");
    }
    if (toolId == QLatin1String("klayout")) {
        return QStringLiteral("klayout");
    }
    if (toolId == QLatin1String("emstudio")) {
        return QStringLiteral("EMStudio");
    }
    if (toolId == QLatin1String("xschem")) {
        return QStringLiteral("xschem");
    }
#endif
    return {};
}

QString StackUpdatesDialog::findToolBinary(const QString &toolId, const QString &rootDir) const
{
    const QString want = expectedBinaryName(toolId);
    if (want.isEmpty() || rootDir.isEmpty()) {
        return {};
    }

    const QFileInfo direct(QDir(rootDir).filePath(want));
    if (direct.exists() && direct.isFile()) {
        return direct.absoluteFilePath();
    }

    // Compress-Archive sometimes nests under a single top-level folder.
    QDirIterator it(rootDir, {want}, QDir::Files, QDirIterator::Subdirectories);
    if (it.hasNext()) {
        return QFileInfo(it.next()).absoluteFilePath();
    }

    // Case-insensitive fallback (EMStudio.exe vs emstudio.exe).
    QDirIterator it2(rootDir, QDir::Files, QDirIterator::Subdirectories);
    const QString wantLower = want.toLower();
    while (it2.hasNext()) {
        const QFileInfo fi(it2.next());
        if (fi.fileName().toLower() == wantLower) {
            return fi.absoluteFilePath();
        }
    }
    return {};
}

qint64 StackUpdatesDialog::countFilesRecursive(const QString &rootDir)
{
    if (rootDir.isEmpty() || !QDir(rootDir).exists()) {
        return 0;
    }
    qint64 n = 0;
    QDirIterator it(rootDir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        ++n;
    }
    return n;
}

qint64 StackUpdatesDialog::countArchiveMembers(const QString &archivePath)
{
    if (archivePath.isEmpty() || !QFileInfo::exists(archivePath)) {
        return 0;
    }
    const QString native = QDir::toNativeSeparators(archivePath);
    const QString lower = archivePath.toLower();
    QStringList args;
    if (lower.endsWith(QStringLiteral(".tar.gz")) || lower.endsWith(QStringLiteral(".tgz"))) {
        args << QStringLiteral("-tzf") << native;
    } else {
        // zip / tar / uncompressed archives Windows tar can list
        args << QStringLiteral("-tf") << native;
    }
    QProcess tar;
    tar.setProgram(QStringLiteral("tar"));
    tar.setArguments(args);
    tar.start();
    if (!tar.waitForStarted(5000) || !tar.waitForFinished(3 * 60 * 1000)
        || tar.exitStatus() != QProcess::NormalExit || tar.exitCode() != 0) {
        return 0;
    }
    const QByteArray out = tar.readAllStandardOutput();
    qint64 n = 0;
    for (char c : out) {
        if (c == '\n') {
            ++n;
        }
    }
    return n;
}

bool StackUpdatesDialog::waitProcessResponsive(QProcess &proc, int timeoutMs, QString *errorOut,
                                               QProgressDialog *progress, const QString &progressLabel,
                                               const QString &sizeFile, qint64 expectedBytes,
                                               const QString &watchDir, qint64 expectedFileCount)
{
    const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + timeoutMs;
    qint64 lastUiMs = 0;
    const bool determinate = (expectedFileCount > 0 && !watchDir.isEmpty()) || expectedBytes > 0;
    if (progress && determinate) {
        progress->setRange(0, 1000);
        progress->setValue(0);
    }
    while (proc.state() != QProcess::NotRunning) {
        if (progress && progress->wasCanceled()) {
            proc.kill();
            proc.waitForFinished(3000);
            if (errorOut) {
                *errorOut = tr("Cancelled.");
            }
            return false;
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - lastUiMs >= 250) {
            lastUiMs = now;
            if (progress) {
                QString label = progressLabel;
                if (expectedFileCount > 0 && !watchDir.isEmpty()) {
                    const qint64 have = countFilesRecursive(watchDir);
                    int pct = int(qMin<qint64>(1000, (have * 1000) / expectedFileCount) / 10);
                    if (pct >= 100 && proc.state() != QProcess::NotRunning) {
                        pct = 99;
                    }
                    label = tr("%1 %2 / %3 files (%4%)")
                                .arg(progressLabel)
                                .arg(have)
                                .arg(expectedFileCount)
                                .arg(pct);
                    const int bar = int(qMin<qint64>(990, (have * 1000) / expectedFileCount));
                    progress->setValue(bar);
                } else {
                    const qint64 bytes = sizeFile.isEmpty() ? 0 : QFileInfo(sizeFile).size();
                    if (expectedBytes > 0) {
                        const double haveMb = double(qMax<qint64>(0, bytes)) / (1024.0 * 1024.0);
                        const double totalMb = double(expectedBytes) / (1024.0 * 1024.0);
                        int pct = int(qMin<qint64>(1000, (bytes * 1000) / expectedBytes) / 10);
                        // Cap display at 99% until process exits (zip may finish slightly under/over).
                        if (pct >= 100 && proc.state() != QProcess::NotRunning) {
                            pct = 99;
                        }
                        label = tr("%1 %2 / %3 MB (%4%)")
                                    .arg(progressLabel)
                                    .arg(haveMb, 0, 'f', 1)
                                    .arg(totalMb, 0, 'f', 1)
                                    .arg(pct);
                        const int bar = int(qMin<qint64>(990, (bytes * 1000) / expectedBytes));
                        progress->setValue(bar);
                    } else if (bytes > 0) {
                        const double mb = double(bytes) / (1024.0 * 1024.0);
                        label = tr("%1 (%2 MB)").arg(progressLabel).arg(mb, 0, 'f', 1);
                        if (progress->maximum() == 0) {
                            progress->setValue(progress->value() == 0 ? 1 : 0);
                        }
                    } else if (!progressLabel.isEmpty()) {
                        label = progressLabel + tr(" (starting…)");
                        if (progress->maximum() == 0) {
                            progress->setValue(progress->value() == 0 ? 1 : 0);
                        }
                    }
                }
                if (!label.isEmpty()) {
                    progress->setLabelText(label);
                }
            }
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        }
        if (!proc.waitForFinished(200)) {
            if (QDateTime::currentMSecsSinceEpoch() > deadline) {
                proc.kill();
                proc.waitForFinished(3000);
                if (errorOut) {
                    *errorOut = tr("Timed out.");
                }
                return false;
            }
        }
    }
    if (progress && determinate) {
        progress->setValue(1000);
    }
    return true;
}

QString StackUpdatesDialog::findGithubCli()
{
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("gh"));
    if (!onPath.isEmpty()) {
        return onPath;
    }

    // GUI apps (ThinLinc, desktop .desktop files) often miss the user PATH that shells have.
    QStringList candidates;
#ifdef Q_OS_WIN
    candidates << QDir(QString::fromLocal8Bit(qgetenv("LOCALAPPDATA")))
                      .filePath(QStringLiteral("GitHub CLI/gh.exe"))
               << QStringLiteral("C:/Program Files/GitHub CLI/gh.exe")
               << QStringLiteral("C:/Program Files (x86)/GitHub CLI/gh.exe");
#else
    const QString home = QDir::homePath();
    candidates << home + QStringLiteral("/.local/share/room-stack/bin/gh")
               << home + QStringLiteral("/.local/bin/gh")
               << QStringLiteral("/usr/local/bin/gh")
               << QStringLiteral("/usr/bin/gh");
#endif
    for (const QString &c : candidates) {
        if (!c.isEmpty() && QFileInfo::exists(c) && QFileInfo(c).isExecutable()) {
            return c;
        }
    }
    return {};
}

bool StackUpdatesDialog::downloadGithubArtifactZip(const QString &repo, const QString &artifactId,
                                                   const QString &zipPath, QString *errorOut,
                                                   QProgressDialog *progress,
                                                   const QString &progressLabel,
                                                   qint64 expectedBytes)
{
    if (repo.isEmpty() || artifactId.isEmpty()) {
        if (errorOut) {
            *errorOut = tr("Missing artifact id.");
        }
        return false;
    }
    if (m_githubToken.isEmpty()) {
        if (errorOut) {
            *errorOut = tr("GitHub token required to download Actions artifacts "
                           "(Settings → Tools → GitHub → GH_TOKEN).");
        }
        return false;
    }
    if (!QSslSocket::supportsSsl()) {
        if (errorOut) {
            *errorOut = tr("No TLS support — cannot download without gh/OpenSSL.");
        }
        return false;
    }

    QFile out(zipPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut) {
            *errorOut = tr("Cannot write %1").arg(zipPath);
        }
        return false;
    }

    const QUrl url(QStringLiteral("https://api.github.com/repos/%1/actions/artifacts/%2/zip")
                       .arg(repo, artifactId));
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", "Door-StackUpdates/1.0");
    req.setRawHeader("Authorization", QByteArray("Bearer ") + m_githubToken.toUtf8());
    // Follow redirect to the signed artifact URL.
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkAccessManager nam;
    QNetworkReply *reply = nam.get(req);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::readyRead, &out, [&]() {
        out.write(reply->readAll());
    });
    if (progress) {
        if (!progressLabel.isEmpty()) {
            progress->setLabelText(progressLabel);
        }
        progress->setRange(0, expectedBytes > 0 ? 1000 : 0);
        QObject::connect(reply, &QNetworkReply::downloadProgress, progress,
                         [progress, expectedBytes](qint64 received, qint64 total) {
                             const qint64 denom = total > 0 ? total : expectedBytes;
                             if (denom > 0) {
                                 progress->setMaximum(1000);
                                 progress->setValue(int(qMin(qint64(1000), (received * 1000) / denom)));
                             }
                             QCoreApplication::processEvents();
                         });
        QObject::connect(progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    }

    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &loop, &QEventLoop::quit);
    watchdog.start(30 * 60 * 1000);
    loop.exec();
    watchdog.stop();

    if (progress && progress->wasCanceled()) {
        reply->deleteLater();
        out.close();
        QFile::remove(zipPath);
        if (errorOut) {
            *errorOut = tr("Cancelled.");
        }
        return false;
    }

    out.write(reply->readAll());
    out.close();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netErr = reply->error();
    const QString errStr = reply->errorString();
    reply->deleteLater();

    if (netErr != QNetworkReply::NoError || status >= 400) {
        QFile::remove(zipPath);
        if (errorOut) {
            if (status == 401 || status == 403) {
                *errorOut = tr("GitHub refused artifact download (HTTP %1). "
                               "Token needs actions:read (fine-grained) or classic public_repo.")
                                .arg(status > 0 ? status : 0);
            } else {
                *errorOut = tr("Artifact download failed: %1").arg(errStr);
            }
        }
        return false;
    }
    if (QFileInfo(zipPath).size() < 64) {
        QFile::remove(zipPath);
        if (errorOut) {
            *errorOut = tr("Downloaded artifact is empty or missing.");
        }
        return false;
    }
    return true;
}

bool StackUpdatesDialog::runGhCapture(const QStringList &args, const QString &stdoutFile,
                                      QString *errorOut, QProgressDialog *progress,
                                      const QString &progressLabel, qint64 expectedBytes)
{
    if (m_ghExe.isEmpty()) {
        if (errorOut) {
            *errorOut = tr("GitHub CLI (gh) not found on PATH.");
        }
        return false;
    }

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!m_githubToken.isEmpty()) {
        env.insert(QStringLiteral("GH_TOKEN"), m_githubToken);
        env.insert(QStringLiteral("GITHUB_TOKEN"), m_githubToken);
    }
    // Avoid interactive prompts hanging the UI if auth is missing.
    env.insert(QStringLiteral("GH_PROMPT_DISABLED"), QStringLiteral("1"));
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    proc.setProcessEnvironment(env);
    proc.setProgram(m_ghExe);
    proc.setArguments(args);
    if (!stdoutFile.isEmpty()) {
        proc.setStandardOutputFile(stdoutFile);
    }
    proc.start();
    if (!proc.waitForStarted(5000)) {
        if (errorOut) {
            *errorOut = tr("Failed to start gh: %1").arg(proc.errorString());
        }
        return false;
    }
    // Artifact zips can be hundreds of MB — keep UI alive and allow Cancel.
    if (!waitProcessResponsive(proc, 30 * 60 * 1000, errorOut, progress, progressLabel, stdoutFile,
                               expectedBytes)) {
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (err.isEmpty()) {
            err = tr("gh failed (exit %1)").arg(proc.exitCode());
        }
        if (errorOut) {
            *errorOut = err;
        }
        return false;
    }
    return true;
}

bool StackUpdatesDialog::extractZip(const QString &zipPath, const QString &destDir, QString *errorOut,
                                    QProgressDialog *progress, const QString &progressLabel)
{
    QDir().mkpath(destDir);
    const QString label =
        progressLabel.isEmpty() ? tr("Extracting…") : progressLabel;
    // Dest may already hold the wrapper zip (nested extract) — progress is absolute count.
    const qint64 beforeCount = countFilesRecursive(destDir);
    qint64 expectedCount = 0;
    if (progress) {
        progress->setLabelText(tr("%1 listing archive…").arg(label));
        QCoreApplication::processEvents();
        const qint64 memberCount = countArchiveMembers(zipPath);
        if (memberCount > 0) {
            expectedCount = beforeCount + memberCount;
        }
        if (progress->wasCanceled()) {
            if (errorOut) {
                *errorOut = tr("Cancelled.");
            }
            return false;
        }
    }
#ifdef Q_OS_WIN
    // Windows 10+ tar.exe extracts zip archives.
    QProcess tar;
    tar.setProgram(QStringLiteral("tar"));
    tar.setArguments({QStringLiteral("-xf"), QDir::toNativeSeparators(zipPath), QStringLiteral("-C"),
                      QDir::toNativeSeparators(destDir)});
    tar.start();
    if (!tar.waitForStarted(5000)) {
        // Fall back to PowerShell Expand-Archive.
        QProcess ps;
        ps.setProgram(QStringLiteral("powershell"));
        ps.setArguments({QStringLiteral("-NoProfile"), QStringLiteral("-Command"),
                         QStringLiteral("Expand-Archive -LiteralPath '%1' -DestinationPath '%2' -Force")
                             .arg(QDir::toNativeSeparators(zipPath),
                                  QDir::toNativeSeparators(destDir))});
        ps.start();
        if (!ps.waitForStarted(5000)) {
            if (errorOut) {
                *errorOut = tr("Failed to start Expand-Archive.");
            }
            return false;
        }
        if (!waitProcessResponsive(ps, 10 * 60 * 1000, errorOut, progress, label, QString(), 0,
                                   destDir, expectedCount)
            || ps.exitCode() != 0) {
            if (errorOut && errorOut->isEmpty()) {
                *errorOut = tr("Failed to extract zip (Expand-Archive).");
            }
            return false;
        }
        return true;
    }
    if (!waitProcessResponsive(tar, 10 * 60 * 1000, errorOut, progress, label, QString(), 0, destDir,
                               expectedCount)
        || tar.exitStatus() != QProcess::NormalExit || tar.exitCode() != 0) {
        if (errorOut && (errorOut->isEmpty() || *errorOut == tr("Timed out."))) {
            QString err = QString::fromUtf8(tar.readAllStandardError()).trimmed();
            if (!err.isEmpty()) {
                *errorOut = err;
            } else if (errorOut->isEmpty()) {
                *errorOut = tr("tar extract failed");
            }
        }
        return false;
    }
    return true;
#else
    QProcess unzip;
    unzip.setProgram(QStringLiteral("unzip"));
    unzip.setArguments({QStringLiteral("-o"), zipPath, QStringLiteral("-d"), destDir});
    unzip.start();
    if (unzip.waitForStarted(5000)
        && waitProcessResponsive(unzip, 10 * 60 * 1000, errorOut, progress, label, QString(), 0,
                                 destDir, expectedCount)
        && unzip.exitCode() == 0) {
        return true;
    }
    // python3 zipfile fallback
    QProcess py;
    py.setProgram(QStringLiteral("python3"));
    py.setArguments({QStringLiteral("-c"),
                     QStringLiteral("import zipfile,sys; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])"),
                     zipPath, destDir});
    py.start();
    if (!py.waitForStarted(5000)
        || !waitProcessResponsive(py, 10 * 60 * 1000, errorOut, progress, label, QString(), 0,
                                  destDir, expectedCount)
        || py.exitCode() != 0) {
        if (errorOut && errorOut->isEmpty()) {
            *errorOut = tr("Failed to extract zip (need unzip or python3).");
        }
        return false;
    }
    return true;
#endif
}

bool StackUpdatesDialog::updateRoomCheckout(QProgressDialog *progress, QString *errorOut)
{
    const QString configured = resolveToolPath(QStringLiteral("room"));
    if (configured.isEmpty() || !QDir(configured).exists()) {
        if (errorOut) {
            *errorOut = tr("Room path is not set (Settings → Tools → Room).");
        }
        return false;
    }
    QString root = configured;
    if (!QFileInfo::exists(QDir(root).filePath(QStringLiteral(".git")))) {
        // RoomPath may point at a package subdir — climb to git root.
        const QString climb = findGitRoot(root);
        if (climb.isEmpty()) {
            if (errorOut) {
                *errorOut = tr("Room path is not a git checkout:\n%1").arg(configured);
            }
            return false;
        }
        root = climb;
    }

    if (progress) {
        progress->setLabelText(tr("git pull in %1…").arg(root));
        QCoreApplication::processEvents();
    }

    QProcess git;
    git.setProgram(QStringLiteral("git"));
    git.setArguments({QStringLiteral("-C"), root, QStringLiteral("pull"), QStringLiteral("--ff-only")});
    git.start();
    if (!git.waitForStarted(5000)) {
        if (errorOut) {
            *errorOut = tr("Failed to start git: %1").arg(git.errorString());
        }
        return false;
    }
    if (!waitProcessResponsive(git, 5 * 60 * 1000, errorOut, progress, tr("git pull…"))
        || git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0) {
        if (errorOut && (errorOut->isEmpty() || *errorOut == tr("Timed out."))) {
            QString err = QString::fromUtf8(git.readAllStandardError() + git.readAllStandardOutput())
                              .trimmed();
            if (!err.isEmpty()) {
                *errorOut = err;
            } else if (errorOut->isEmpty()) {
                *errorOut = tr("git pull failed");
            }
        }
        return false;
    }
    // Keep configured RoomPath (may be a package subdir); report checkout root.
    if (errorOut) {
        *errorOut = root;
    }
    return true;
}

bool StackUpdatesDialog::installToolUpdate(int index, QProgressDialog *progress, QString *errorOut,
                                           QString *resultPathOut)
{
    if (index < 0 || index >= m_rows.size()) {
        if (errorOut) {
            *errorOut = tr("Invalid tool row.");
        }
        return false;
    }

    const ToolRow &row = m_rows.at(index);

    if (row.id == QStringLiteral("room")) {
        QString pathOrErr;
        if (!updateRoomCheckout(progress, &pathOrErr)) {
            if (errorOut) {
                *errorOut = pathOrErr;
            }
            return false;
        }
        if (resultPathOut) {
            *resultPathOut = pathOrErr;
        }
        return true;
    }

#ifdef Q_OS_WIN
    if (row.id == QStringLiteral("xschem")) {
        if (errorOut) {
            *errorOut = tr("No Windows portable for Xschem yet.");
        }
        return false;
    }
#endif

    if (row.artifactName.contains(QStringLiteral("installer"), Qt::CaseInsensitive)) {
        if (errorOut) {
            *errorOut = tr("Only an installer artifact is available (%1). "
                           "Portable zip is required for in-app Update.")
                            .arg(row.artifactName);
        }
        return false;
    }
    if (row.latestArtifactId.isEmpty() || row.repo.isEmpty() || row.artifactName.isEmpty()) {
        if (errorOut) {
            *errorOut = tr("No CI artifact id — Refresh first.");
        }
        return false;
    }
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        if (errorOut) {
            *errorOut = tr("Cannot create temp directory.");
        }
        return false;
    }
    const QString zipPath = QDir(tmp.path()).filePath(QStringLiteral("bundle.zip"));
    const QString stageDir = QDir(tmp.path()).filePath(QStringLiteral("stage"));
    QDir().mkpath(stageDir);

    if (progress) {
        progress->setLabelText(tr("Downloading %1…").arg(row.displayName));
        QCoreApplication::processEvents();
        if (progress->wasCanceled()) {
            if (errorOut) {
                *errorOut = tr("Cancelled.");
            }
            return false;
        }
    }

    const QString endpoint =
        QStringLiteral("repos/%1/actions/artifacts/%2/zip").arg(row.repo, row.latestArtifactId);
    QString ghErr;
    bool gotZip = false;
    if (!m_ghExe.isEmpty()) {
        gotZip = runGhCapture({QStringLiteral("api"), QStringLiteral("-H"),
                               QStringLiteral("Accept: application/vnd.github+json"), endpoint},
                              zipPath, &ghErr, progress,
                              tr("Downloading %1…").arg(row.displayName), row.latestSizeBytes);
    }
    if (!gotZip) {
        // ThinLinc/RH GUI often has Settings GH_TOKEN but no gh on PATH — download via HTTPS.
        QString httpErr;
        if (!downloadGithubArtifactZip(row.repo, row.latestArtifactId, zipPath, &httpErr, progress,
                                       tr("Downloading %1…").arg(row.displayName),
                                       row.latestSizeBytes)) {
            if (errorOut) {
                if (!ghErr.isEmpty() && !httpErr.isEmpty()) {
                    *errorOut = ghErr + QLatin1Char('\n') + httpErr;
                } else if (!httpErr.isEmpty()) {
                    *errorOut = httpErr;
                } else if (!ghErr.isEmpty()) {
                    *errorOut = ghErr;
                } else {
                    *errorOut = tr("GitHub CLI (gh) not found and token download failed. "
                                   "Install gh or set Settings → Tools → GitHub → GH_TOKEN "
                                   "with actions:read.");
                }
            }
            return false;
        }
    }

    const QFileInfo zipInfo(zipPath);
    if (!zipInfo.exists() || zipInfo.size() < 64) {
        if (errorOut) {
            *errorOut = tr("Downloaded artifact is empty or missing.");
        }
        return false;
    }

    if (progress) {
        progress->setLabelText(tr("Extracting %1…").arg(row.displayName));
        QCoreApplication::processEvents();
        if (progress->wasCanceled()) {
            if (errorOut) {
                *errorOut = tr("Cancelled.");
            }
            return false;
        }
    }

    QString extractErr;
    if (!extractZip(zipPath, stageDir, &extractErr, progress,
                    tr("Extracting %1…").arg(row.displayName))) {
        if (errorOut) {
            *errorOut = extractErr;
        }
        return false;
    }

    // Nested archives: GitHub wraps CI uploads; Windows often has an inner *.zip,
    // Linux rocky jobs may use *.tar.gz.
    {
        QDirIterator zipIt(stageDir, {QStringLiteral("*.zip")}, QDir::Files,
                           QDirIterator::Subdirectories);
        if (zipIt.hasNext()) {
            const QString innerZip = zipIt.next();
            QString nestedErr;
            // Extract beside the nested zip (into its parent), then drop the wrapper.
            const QString nestedDest = QFileInfo(innerZip).absolutePath();
            if (!extractZip(innerZip, nestedDest, &nestedErr, progress,
                            tr("Extracting %1…").arg(row.displayName))) {
                if (errorOut) {
                    *errorOut = nestedErr.isEmpty() ? tr("Failed to unpack nested zip.")
                                                    : nestedErr;
                }
                return false;
            }
            QFile::remove(innerZip);
        }

        QDirIterator tarIt(stageDir, {QStringLiteral("*.tar.gz"), QStringLiteral("*.tgz")},
                           QDir::Files, QDirIterator::Subdirectories);
        if (tarIt.hasNext()) {
            const QString tarPath = tarIt.next();
            qint64 members = 0;
            if (progress) {
                progress->setLabelText(tr("Unpacking tar.gz… listing archive…"));
                QCoreApplication::processEvents();
                members = countArchiveMembers(tarPath);
            }
            const qint64 beforeCount = countFilesRecursive(stageDir);
            QProcess tar;
            tar.setProgram(QStringLiteral("tar"));
            tar.setArguments({QStringLiteral("-xzf"), tarPath, QStringLiteral("-C"), stageDir});
            tar.start();
            if (!tar.waitForStarted(5000)
                || !waitProcessResponsive(tar, 10 * 60 * 1000, errorOut, progress,
                                          tr("Unpacking tar.gz…"), QString(), 0, stageDir,
                                          members > 0 ? beforeCount + members : 0)
                || tar.exitCode() != 0) {
                if (errorOut && errorOut->isEmpty()) {
                    *errorOut = tr("Failed to unpack nested tar.gz.");
                }
                return false;
            }
            QFile::remove(tarPath);
        }
    }

    QString dest = toolPayloadDir(row.id);
    // If Door is already running from room-stack/door, install to a sibling staging
    // folder; scheduleDoorRelaunch promotes it after this process exits.
    bool doorNeedsPromote = false;
    if (row.id == QStringLiteral("door")) {
        const QString running = QFileInfo(QCoreApplication::applicationFilePath())
                                    .absoluteFilePath();
        const QString destAbs = QFileInfo(dest).absoluteFilePath();
        if (running.startsWith(destAbs, Qt::CaseInsensitive)) {
            dest = toolPayloadDir(QStringLiteral("door-staging"));
            doorNeedsPromote = true;
        }
    }

    QDir destDir(dest);
    if (destDir.exists()) {
        if (progress) {
            progress->setLabelText(tr("Clearing %1…").arg(QDir::toNativeSeparators(dest)));
            QCoreApplication::processEvents();
        }
        if (!destDir.removeRecursively()) {
            if (errorOut) {
                *errorOut = tr("Cannot clear install dir:\n%1").arg(dest);
            }
            return false;
        }
    }
    if (!QDir().mkpath(dest)) {
        if (errorOut) {
            *errorOut = tr("Cannot create install dir:\n%1").arg(dest);
        }
        return false;
    }

    // Copy staged payload (skip the zip itself if present).
    {
        QDir stage(stageDir);
        const QFileInfoList entries =
            stage.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
        // If a single top-level directory holds the bundle, copy its contents.
        QString copyRoot = stageDir;
        if (entries.size() == 1 && entries.first().isDir()) {
            const QString nested = entries.first().absoluteFilePath();
            if (findToolBinary(row.id, nested).isEmpty()
                && !findToolBinary(row.id, stageDir).isEmpty()) {
                copyRoot = stageDir;
            } else {
                copyRoot = nested;
            }
        }

        const QString installLabel =
            tr("Installing into %1…").arg(QDir::toNativeSeparators(dest));
        qint64 fileCount = 0;
        if (progress) {
            progress->setLabelText(tr("%1 counting files…").arg(installLabel));
            QCoreApplication::processEvents();
            fileCount = countFilesRecursive(copyRoot);
            if (progress->wasCanceled()) {
                if (errorOut) {
                    *errorOut = tr("Cancelled.");
                }
                return false;
            }
        }

#ifdef Q_OS_WIN
        QProcess robocopy;
        robocopy.setProgram(QStringLiteral("robocopy"));
        robocopy.setArguments({QDir::toNativeSeparators(copyRoot), QDir::toNativeSeparators(dest),
                               QStringLiteral("/E"), QStringLiteral("/NFL"), QStringLiteral("/NDL"),
                               QStringLiteral("/NJH"), QStringLiteral("/NJS"), QStringLiteral("/nc"),
                               QStringLiteral("/ns"), QStringLiteral("/np")});
        robocopy.start();
        if (!robocopy.waitForStarted(5000)) {
            if (errorOut) {
                *errorOut = tr("Failed to start robocopy.");
            }
            return false;
        }
        if (!waitProcessResponsive(robocopy, 10 * 60 * 1000, errorOut, progress, installLabel,
                                   QString(), 0, dest, fileCount)) {
            return false;
        }
        // robocopy exit codes 0–7 are success.
        if (robocopy.exitCode() >= 8) {
            if (errorOut) {
                *errorOut = tr("robocopy failed (exit %1)").arg(robocopy.exitCode());
            }
            return false;
        }
#else
        QProcess cp;
        cp.setProgram(QStringLiteral("cp"));
        cp.setArguments({QStringLiteral("-a"), copyRoot + QStringLiteral("/."), dest});
        cp.start();
        if (!cp.waitForStarted(5000)) {
            if (errorOut) {
                *errorOut = tr("Failed to start cp.");
            }
            return false;
        }
        if (!waitProcessResponsive(cp, 10 * 60 * 1000, errorOut, progress, installLabel, QString(),
                                   0, dest, fileCount)
            || cp.exitCode() != 0) {
            if (errorOut && errorOut->isEmpty()) {
                *errorOut = tr("Failed to copy payload into install dir.");
            }
            return false;
        }
#endif
    }

    // BUNDLE_SOURCE.txt for next Latest comparison.
    {
        QFile meta(QDir(dest).filePath(QStringLiteral("BUNDLE_SOURCE.txt")));
        if (meta.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QByteArray body;
            body += "repo=" + row.repo.toUtf8() + '\n';
            body += "artifact=" + row.artifactName.toUtf8() + '\n';
            body += "artifact_id=" + row.latestArtifactId.toUtf8() + '\n';
            if (!row.latestCreatedAt.isEmpty()) {
                body += "created_at=" + row.latestCreatedAt.toUtf8() + '\n';
            }
            body += "installed_by=Door\n";
            meta.write(body);
            meta.close();
        }
    }

    const QString binary = findToolBinary(row.id, dest);
    if (binary.isEmpty()) {
        if (errorOut) {
            *errorOut = tr("Installed, but %1 was not found under:\n%2")
                            .arg(expectedBinaryName(row.id), dest);
        }
        return false;
    }

    if (resultPathOut) {
        // For Door staging installs, still return the staged exe; relaunch helper
        // promotes door-staging → door after quit.
        *resultPathOut = binary;
        if (doorNeedsPromote) {
            // Stash staging marker next to binary for scheduleDoorRelaunch callers.
            QFile marker(QDir(dest).filePath(QStringLiteral(".door-promote")));
            if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                marker.write(toolPayloadDir(QStringLiteral("door")).toUtf8());
                marker.write("\n");
                marker.close();
            }
        }
    }
    return true;
}

bool StackUpdatesDialog::shouldRetargetSettings(const QString &toolId,
                                                const QString &currentPath) const
{
    // No path configured yet → point Settings at the new room-stack install.
    if (currentPath.trimmed().isEmpty()) {
        return true;
    }
    // Developer local builds (…/build…, git checkout) keep their Settings paths.
    if (isLocalDevBuild(toolId, currentPath)) {
        return false;
    }
    return true;
}

void StackUpdatesDialog::applyInstalledToolPath(const QString &toolId, const QString &binaryPath)
{
    if (!m_properties || binaryPath.isEmpty()) {
        return;
    }

    // RoomPath is never rewritten by CI Update (git pull only).
    if (toolId == QStringLiteral("room") || toolId == QStringLiteral("door")) {
        return;
    }

    auto upsertViewTool = [&](const QString &group, const QString &nameHint,
                              const QString &legacyKey) {
        QVector<ViewToolEntry> tools = loadViewTools(m_properties, group);
        bool updated = false;
        for (ViewToolEntry &e : tools) {
            const QString n = e.name.toLower();
            const QString p = e.path.toLower();
            if (n.contains(nameHint) || p.contains(nameHint)) {
                e.path = binaryPath;
                updated = true;
                break;
            }
        }
        if (!updated) {
            ViewToolEntry e;
            e.name = nameHint;
            e.path = binaryPath;
            e.isDefault = tools.isEmpty();
            tools.append(e);
        }
        saveViewTools(m_properties, group, tools);
        m_properties->set(legacyKey, binaryPath);
    };

    if (toolId == QStringLiteral("qucs")) {
        upsertViewTool(QStringLiteral("Schematic"), QStringLiteral("qucs"),
                       QStringLiteral("Schematic"));
    } else if (toolId == QStringLiteral("xschem")) {
        upsertViewTool(QStringLiteral("Schematic"), QStringLiteral("xschem"),
                       QStringLiteral("Schematic"));
    } else if (toolId == QStringLiteral("klayout")) {
        upsertViewTool(QStringLiteral("Layout"), QStringLiteral("klayout"),
                       QStringLiteral("Layout"));
    } else if (toolId == QStringLiteral("emstudio")) {
        upsertViewTool(QStringLiteral("EM"), QStringLiteral("emstudio"),
                       QStringLiteral("EMSTUDIO"));
    }
}

bool StackUpdatesDialog::scheduleDoorRelaunch(const QString &newDoorExe,
                                              const QString &stagingDir, QString *errorOut)
{
    if (newDoorExe.isEmpty() || !QFileInfo::exists(newDoorExe)) {
        if (errorOut) {
            *errorOut = tr("New Door binary not found:\n%1").arg(newDoorExe);
        }
        return false;
    }

    QString staging = stagingDir;
    if (staging.isEmpty()) {
        const QString markerPath =
            QDir(QFileInfo(newDoorExe).absolutePath()).filePath(QStringLiteral(".door-promote"));
        QFile marker(markerPath);
        if (marker.open(QIODevice::ReadOnly | QIODevice::Text)) {
            staging = QFileInfo(newDoorExe).absolutePath();
            marker.close();
        }
    }

    const QString finalDir = toolPayloadDir(QStringLiteral("door"));
    const QString finalExe = QDir(finalDir).filePath(expectedBinaryName(QStringLiteral("door")));
    const bool promote = !staging.isEmpty()
                         && QDir(staging).exists()
                         && QFileInfo(staging).absoluteFilePath()
                                != QFileInfo(finalDir).absoluteFilePath();

    const qint64 pid = QCoreApplication::applicationPid();
    const QString launchExe = promote ? finalExe : newDoorExe;
    const QString workDir = QFileInfo(launchExe).absolutePath();

#ifdef Q_OS_WIN
    const QString helper = QDir::temp().filePath(
        QStringLiteral("door-relaunch-%1.cmd").arg(pid));
    QFile f(helper);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = tr("Cannot write relaunch helper:\n%1").arg(helper);
        }
        return false;
    }
    QTextStream out(&f);
    out << "@echo off\r\n";
    out << "setlocal\r\n";
    out << "set \"PID=" << pid << "\"\r\n";
    out << "set \"EXE=" << QDir::toNativeSeparators(launchExe) << "\"\r\n";
    out << "set \"WD=" << QDir::toNativeSeparators(workDir) << "\"\r\n";
    if (promote) {
        out << "set \"STAGING=" << QDir::toNativeSeparators(staging) << "\"\r\n";
        out << "set \"FINAL=" << QDir::toNativeSeparators(finalDir) << "\"\r\n";
    }
    out << ":wait\r\n";
    out << "tasklist /FI \"PID eq %PID%\" 2>NUL | find \"%PID%\" >NUL\r\n";
    out << "if not errorlevel 1 (\r\n";
    out << "  timeout /t 1 /nobreak >NUL\r\n";
    out << "  goto wait\r\n";
    out << ")\r\n";
    if (promote) {
        out << "if exist \"%FINAL%\" rmdir /s /q \"%FINAL%\"\r\n";
        out << "mkdir \"%FINAL%\" >NUL 2>&1\r\n";
        out << "robocopy \"%STAGING%\" \"%FINAL%\" /E /NFL /NDL /NJH /NJS /nc /ns /np >NUL\r\n";
        out << "rmdir /s /q \"%STAGING%\" >NUL 2>&1\r\n";
    }
    out << "cd /d \"%WD%\"\r\n";
    out << "start \"\" \"%EXE%\"\r\n";
    out << "del \"%~f0\" >NUL 2>&1\r\n";
    f.close();

    if (!QProcess::startDetached(QStringLiteral("cmd.exe"),
                                 {QStringLiteral("/C"), QDir::toNativeSeparators(helper)},
                                 QDir::tempPath())) {
        if (errorOut) {
            *errorOut = tr("Failed to start relaunch helper.");
        }
        return false;
    }
#else
    const QString helper = QDir::temp().filePath(
        QStringLiteral("door-relaunch-%1.sh").arg(pid));
    QFile f(helper);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = tr("Cannot write relaunch helper:\n%1").arg(helper);
        }
        return false;
    }
    QTextStream out(&f);
    out << "#!/bin/sh\n";
    out << "PID=" << pid << "\n";
    out << "EXE='" << launchExe << "'\n";
    out << "WD='" << workDir << "'\n";
    out << "while kill -0 \"$PID\" 2>/dev/null; do sleep 1; done\n";
    if (promote) {
        out << "STAGING='" << staging << "'\n";
        out << "FINAL='" << finalDir << "'\n";
        out << "rm -rf \"$FINAL\"\n";
        out << "mkdir -p \"$FINAL\"\n";
        out << "cp -a \"$STAGING\"/. \"$FINAL\"/\n";
        out << "rm -rf \"$STAGING\"\n";
    }
    out << "cd \"$WD\" || true\n";
    out << "\"$EXE\" &\n";
    out << "rm -f \"$0\"\n";
    f.close();
    f.setPermissions(f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);

    if (!QProcess::startDetached(QStringLiteral("/bin/sh"), {helper}, QDir::tempPath())) {
        if (errorOut) {
            *errorOut = tr("Failed to start relaunch helper.");
        }
        return false;
    }
#endif
    return true;
}

void StackUpdatesDialog::persistToolSettings()
{
#ifdef LIBMAN_TESTING
    // QtTest must never rewrite HKCU\Software\DOOR\Tools (developer Tool Manager paths).
    return;
#endif
    if (!m_properties) {
        return;
    }

    QSettings settings(QStringLiteral("DOOR"));
    settings.beginGroup(QStringLiteral("Tools"));

    auto saveKey = [&](const QString &key) {
        if (m_properties->exists(key)) {
            settings.setValue(key, m_properties->get<QString>(key));
        }
    };

    saveKey(QStringLiteral("Schematic"));
    saveKey(QStringLiteral("Layout"));
    saveKey(QStringLiteral("EMSTUDIO"));
    saveKey(QStringLiteral("RoomPath"));
    saveKey(viewToolsPropertyKey(QStringLiteral("Schematic")));
    saveKey(viewToolsPropertyKey(QStringLiteral("Layout")));
    saveKey(viewToolsPropertyKey(QStringLiteral("EM")));

    if (m_properties->exists(QStringLiteral("ToolList"))) {
        const QStringList tools = m_properties->get<QString>(QStringLiteral("ToolList")).split(QLatin1Char(','));
        settings.setValue(QStringLiteral("ToolList"), tools);
        for (const QString &name : tools) {
            saveKey(name);
            saveKey(name + QStringLiteral("Views"));
            saveKey(viewToolsPropertyKey(name));
        }
    }

    settings.endGroup();
}
