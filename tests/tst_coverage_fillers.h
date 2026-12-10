#ifndef TST_COVERAGE_FILLERS_H
#define TST_COVERAGE_FILLERS_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief Filler QtTest suite for remaining low-coverage modules toward ~70%.
 *
 * Never writes HKCU\Software\DOOR\Tools (in-memory Properties / temp QSettings only).
 **********************************************************************************************************************/
class CoverageFillersTest : public QObject
{
    Q_OBJECT

private slots:
    void propertiesAndViewTools();
    void toolPickerAndSnapshotView();
    void secureStoreAndKeyBindings();
    void converterPathsAndNoRoomStubs();
    void assistantPanelAndRoomMcp();
    void importExportDialogBranches();
};

#endif // TST_COVERAGE_FILLERS_H
