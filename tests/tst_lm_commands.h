#ifndef TST_LM_COMMANDS_H
#define TST_LM_COMMANDS_H

#include <QObject>

class LmCommandsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void menuCopyCellAndCommandShareOneLogLine();
    void executeLmCommandCopiesCellWithoutSecondLog();
    void lockedLibraryRejectsPaste();
    void replayRunsSelectCopyAndRename();
    void replayStopsOnFirstError();
    void renameCellAndViewUpdatesDiskAndProject();
    void lockedLibraryRejectsRename();
    void renameCellUpdatesRoomInstances();
    void renameCellCanKeepOldInstances();
    void categoryMembershipPersistsAcrossReload();
    void hierarchyWalkListsMastersAndSkipped();
    void hierarchyWalkWaferDoesNotHang();
    void hierarchyWalkReadsJsonRoomSchematic();
    void copyWizardHierarchicalCopiesChildren();
    void changeReferencesRetargetsRoomInstances();
    void combinedLibraryGroupPersistsAndShowsCells();
    void showFilesListsCopiesAndDeletesExtraFile();
    void deleteByViewRemovesMatchingLayouts();
    void cellFilterWildcardsMatchMosNames();
};

#endif // TST_LM_COMMANDS_H
