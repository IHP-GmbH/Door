#ifndef TST_SNAPSHOT_HELPERS_EXTRA_H
#define TST_SNAPSHOT_HELPERS_EXTRA_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief Extra snapshot path/policy branches beyond SnapshotLayoutPolicyTest.
 **********************************************************************************************************************/
class SnapshotHelpersExtraTest : public QObject
{
    Q_OBJECT

private slots:
    void pathAndLoadBranches();
};

#endif // TST_SNAPSHOT_HELPERS_EXTRA_H
