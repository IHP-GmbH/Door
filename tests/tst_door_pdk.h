#ifndef TST_DOOR_PDK_H
#define TST_DOOR_PDK_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest coverage for door_pdk load/write and DoorPdkDescriptorDialog.
 **********************************************************************************************************************/
class DoorPdkTest : public QObject
{
    Q_OBJECT

private slots:
    void loadWriteAndTemplate();
    void descriptorDialogSmoke();
    void pdkLockMissingFileMeansLocked();
};

#endif // TST_DOOR_PDK_H
