#ifndef SESSIONLOG_H
#define SESSIONLOG_H

#include <QString>

/*!*********************************************************************************************************************
 * \brief Append-only session journal (door.log), Cadence CDS.log / libManager.log style.
 *
 * Command lines use the \i prefix so a later replay can separate input from output.
 * Output uses \o, errors use \e. The file is never truncated.
 **********************************************************************************************************************/
class SessionLog
{
public:
    static SessionLog &instance();

    /*! Open or keep door.log in \a directory. Empty directory falls back to the process cwd. */
    void                openForDirectory(const QString &directory);

    /*! Prefer the directory of the open project file, otherwise \a fallbackDir. */
    void                openForProjectFile(const QString &projectFile, const QString &fallbackDir);

    QString             filePath() const { return m_path; }

    void                writeCommand(const QString &text);
    void                writeOutput(const QString &text);
    void                writeError(const QString &text);

    /*! Quote a value as a single-quoted Python literal. */
    static QString      pyQuote(const QString &value);

    /*! Drop the open path so the next open starts a fresh target (tests). */
    void                reset();

private:
    SessionLog() = default;

    bool                loggingEnabled() const;
    void                writePrefixed(const QString &prefix, const QString &text);
    void                writeRawLine(const QString &line);

    QString             m_path;
    bool                m_sessionStarted = false;
};

#endif // SESSIONLOG_H
