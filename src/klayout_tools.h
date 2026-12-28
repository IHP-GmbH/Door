#ifndef KLAYOUT_TOOLS_H
#define KLAYOUT_TOOLS_H

#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

/*! Build the environment Door passes to KLayout. Windows fills bundled Tcl/Tk paths (Door #47). */
QProcessEnvironment buildKLayoutLaunchEnvironment(const QProcessEnvironment &parent,
                                                    const QString &toolProgram,
                                                    const QString &projectFile,
                                                    const QString &pdkRoot = QString(),
                                                    const QString &pdkName = QString());

/*!*******************************************************************************************************************
 * \brief KLayout integration: persistent server, layout open scripts, and batch XOR.
 ********************************************************************************************************************/
class KLayoutTools : public QObject
{
    Q_OBJECT

public:
    explicit KLayoutTools(QObject *parent = nullptr);

    bool isServerRunning() const;
    /*! Open-PDK env for the next KLayout launch (PDK_ROOT / PDK). Empty clears inject. */
    void setLaunchPdk(const QString &pdkRoot, const QString &pdkName);
    bool ensureServerRunning(const QString &tool, const QString &projectFile);
    bool sendOpenRequest(const QString &gdsPath, const QString &cellName);
    bool sendOpenOverlayRequest(const QString &masterPath,
                                const QString &masterCell,
                                const QString &overlayPath,
                                const QString &overlayCell);
    bool sendSelectRequest(const QString &gdsPath, const QString &cellName);

    void openLayoutFile(const QString &tool,
                        const QString &layoutPath,
                        const QString &cellName,
                        const QString &projectFile);

    /*! Open master layout and XOR/diff overlay in one KLayout view. */
    void openLayoutWithOverlay(const QString &tool,
                               const QString &masterPath,
                               const QString &masterCell,
                               const QString &overlayPath,
                               const QString &overlayCell,
                               const QString &projectFile);

    QString createOpenScript(const QString &gdsPath, const QString &cellName) const;
    QString createOpenWithOverlayScript(const QString &masterPath,
                                        const QString &masterCell,
                                        const QString &overlayPath,
                                        const QString &overlayCell) const;
    QString createXorScript(const QString &pathA,
                            const QString &cellA,
                            const QString &pathB,
                            const QString &cellB,
                            const QString &outputPath) const;

    void startXorProcess(const QString &program,
                         const QStringList &args,
                         const QString &scriptPath,
                         const QString &outputPath,
                         const QString &masterPath = QString(),
                         const QString &masterCell = QString());

    /*! Reads sidecar written next to XOR output GDS (master path for overlay open). */
    static bool readXorMeta(const QString &xorOutputPath,
                            QString *masterPath,
                            QString *masterCell);

signals:
    void info(const QString &msg);
    void error(const QString &msg);
    void fileLink(const QString &path, const QString &label);

private:
    QString createServerScript(const QString &cmdFile) const;
    void startToolWithTempScript(const QString &tool,
                                 const QStringList &args,
                                 const QString &scriptPath);
    void logXorProcessOutput(const QString &text);
    /*! Stop Door's KLayout -rr server so the next start can apply a new PDK env. */
    void stopServer();

    qint64  m_serverPid      = 0;
    QString m_cmdFile;
    QString m_serverScript;
    QString m_launchPdkRoot; /*!< Injected as PDK_ROOT when non-empty (Door#11). */
    QString m_launchPdkName; /*!< Injected as PDK when non-empty (Door#11). */
    QString m_serverPdkRoot; /*!< PDK_ROOT applied when the current server was started. */
    QString m_serverPdkName; /*!< PDK name applied when the current server was started. */
};

#endif // KLAYOUT_TOOLS_H
