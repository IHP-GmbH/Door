#ifndef STACKUPDATESDIALOG_H
#define STACKUPDATESDIALOG_H

#include <QDialog>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QVector>

class Properties;
class QLabel;
class QPushButton;
class QProgressDialog;

namespace Ui {
class StackUpdatesDialog;
}

/*! Dialog: Help → Check for updates… — ROOM-stack tool status + CI latest. */
class StackUpdatesDialog : public QDialog
{
    Q_OBJECT
#ifdef LIBMAN_TESTING
    friend class StackUpdatesTest;
#endif

public:
    explicit StackUpdatesDialog(Properties *properties, QWidget *parent = nullptr);
    ~StackUpdatesDialog() override;

private slots:
    void onRefreshClicked();
    void onUpdateAllClicked();
    void onRowUpdateClicked();
    void onProbeFinished(int exitCode, QProcess::ExitStatus status);
    void onLatestFinished();
    void onGhApiFinished(int exitCode, QProcess::ExitStatus status);
    void onGhTokenFinished(int exitCode, QProcess::ExitStatus status);

private:
    struct ToolRow {
        QString     id; //!< door|qucs|xschem|klayout|emstudio|room
        QString     displayName;
        QString     path;
        QString     repo;         //!< owner/name for GitHub Actions
        QString     artifactName; //!< CI artifact name for this OS
        QString     installedArtifactId;
        QString     latestArtifactId;
        QString     latestCreatedAt;
        qint64      latestSizeBytes = 0; //!< CI artifact size_in_bytes (0 if unknown)
        QLabel     *pathLabel = nullptr;
        QLabel     *versionLabel = nullptr;
        QLabel     *latestLabel = nullptr;
        QPushButton *updateButton = nullptr;
        bool        probePending = false;
        bool        latestPending = false;
        bool        triedFallbackArtifact = false;
    };

    void        buildRows();
    void        clearProbe();
    void        startProbes();
    void        runNextProbe();
    void        startLatestChecks();
    void        runNextLatest();
    void        requestArtifactLatest(int index);
    void        requestRoomLatest(int index);
    bool        startGhApi(const QString &endpoint);
    void        startNetworkGet(const QUrl &url);
    void        handleLatestPayload(const QByteArray &body, int httpStatus, const QString &netError);
    void        applyLatestResult(int index, const QString &artifactId, const QString &createdAt,
                                  const QString &error, const QString &ciHeadSha = QString(),
                                  qint64 sizeBytes = 0);
    void        ensureGithubToken();
    void        setVersionText(int index, const QString &text);
    void        setLatestText(int index, const QString &text, const QString &tooltip = QString());
    void        setUpdateEnabled(int index, bool enabled, const QString &tooltip = QString());
    void        refreshUpdateAllEnabled();
    QString     resolveToolPath(const QString &toolId) const;
    QString     probeProgram(const QString &path) const;
    QString     readInstalledArtifactId(const QString &toolId, const QString &path) const;
    QString     readLocalGitShortSha(const QString &repoPath) const;
    QString     findGitRoot(const QString &path) const;
    bool        isLocalDevBuild(const QString &toolId, const QString &path) const;

    QString     stackInstallRoot() const;
    QString     toolPayloadDir(const QString &toolId) const;
    QString     expectedBinaryName(const QString &toolId) const;
    QString     findToolBinary(const QString &toolId, const QString &rootDir) const;
    static QString findGithubCli();
    bool        runGhCapture(const QStringList &args, const QString &stdoutFile, QString *errorOut,
                             QProgressDialog *progress = nullptr, const QString &progressLabel = QString(),
                             qint64 expectedBytes = 0);
    /*! Download Actions artifact zip via HTTPS + GH_TOKEN when gh is unavailable (ThinLinc/RH). */
    bool        downloadGithubArtifactZip(const QString &repo, const QString &artifactId,
                                          const QString &zipPath, QString *errorOut,
                                          QProgressDialog *progress = nullptr,
                                          const QString &progressLabel = QString(),
                                          qint64 expectedBytes = 0);
    bool        waitProcessResponsive(QProcess &proc, int timeoutMs, QString *errorOut,
                                      QProgressDialog *progress = nullptr,
                                      const QString &progressLabel = QString(),
                                      const QString &sizeFile = QString(),
                                      qint64 expectedBytes = 0,
                                      const QString &watchDir = QString(),
                                      qint64 expectedFileCount = 0);
    bool        extractZip(const QString &zipPath, const QString &destDir, QString *errorOut,
                           QProgressDialog *progress = nullptr,
                           const QString &progressLabel = QString());
    static qint64 countFilesRecursive(const QString &rootDir);
    static qint64 countArchiveMembers(const QString &archivePath);
    bool        installToolUpdate(int index, QProgressDialog *progress, QString *errorOut,
                                  QString *resultPathOut);
    void        applyInstalledToolPath(const QString &toolId, const QString &binaryPath);
    /*! True when Settings path should switch to the new room-stack binary.
     *  Local source-tree builds are left alone so developers keep their paths. */
    bool        shouldRetargetSettings(const QString &toolId, const QString &currentPath) const;
    void        persistToolSettings();
    bool        updateRoomCheckout(QProgressDialog *progress, QString *errorOut);
    /*! Wait for this PID to exit, optionally promote \a stagingDir → door/, then start Door. */
    bool        scheduleDoorRelaunch(const QString &newDoorExe, const QString &stagingDir,
                                     QString *errorOut);

    static QString extractVersion(const QByteArray &raw);
    static QString artifactForTool(const QString &toolId);
    static QString artifactFallbackForTool(const QString &toolId);
    static QString repoForTool(const QString &toolId);
    static QString shortDate(const QString &isoUtc);

    Ui::StackUpdatesDialog *m_ui = nullptr;
    Properties             *m_properties = nullptr;
    QVector<ToolRow>        m_rows;
    QProcess                m_probe;
    QProcess                m_ghToken;
    QProcess                m_ghApi;
    QNetworkAccessManager   m_nam;
    QNetworkReply          *m_latestReply = nullptr;
    QString                 m_githubToken;
    QString                 m_ghExe;
    int                     m_probeIndex = -1;
    int                     m_latestIndex = -1;
    bool                    m_tokenReady = false;
    bool                    m_latestIsRoom = false;
#ifdef LIBMAN_TESTING
    /*! When true, skip startProbes / startLatestChecks (avoids QProcess + QMessageBox under QtTest). */
    bool                    m_testingSilenceAsync = false;
#endif
};

#endif // STACKUPDATESDIALOG_H
