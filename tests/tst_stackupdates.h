#ifndef TST_STACKUPDATES_H
#define TST_STACKUPDATES_H

#include <QObject>

class StackUpdatesDialog;

/*!*********************************************************************************************************************
 * \brief QtTest coverage for Help → Check for updates (StackUpdatesDialog).
 *
 * Uses in-memory Properties only. Under LIBMAN_TESTING, persistToolSettings is a no-op so
 * HKCU\Software\DOOR\Tools is never rewritten by these tests.
 **********************************************************************************************************************/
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
    void applyLatestResultBranches();
    void probeAndPayloadBranches();
    void gitLocalAndFsFillers();
};

#endif // TST_STACKUPDATES_H
