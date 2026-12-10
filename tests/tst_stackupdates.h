#ifndef TST_STACKUPDATES_H
#define TST_STACKUPDATES_H

#include <QObject>

class StackUpdatesDialog;

/*! QtTest coverage for Help → Check for updates (StackUpdatesDialog). */
class StackUpdatesTest : public QObject
{
    Q_OBJECT

private:
    void silenceAsync(StackUpdatesDialog &dlg);

private slots:
    void initTestCase();
    void staticHelpersAndUiSmoke();
    void payloadAndFsHelpers();
    void zipExtractAndPaths();
    void earlyFailAndInstallHelpers();
};

#endif // TST_STACKUPDATES_H
