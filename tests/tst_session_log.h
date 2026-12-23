#ifndef TST_SESSION_LOG_H
#define TST_SESSION_LOG_H

#include <QObject>

class SessionLogTest : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();
    void appendsCommandsAndKeepsPreviousSession();
    void quotesPythonLiterals();
    void skipsFileWhenAutomatedAndNoOverride();
};

#endif // TST_SESSION_LOG_H
