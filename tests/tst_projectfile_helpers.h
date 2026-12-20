#ifndef TST_PROJECTFILE_HELPERS_H
#define TST_PROJECTFILE_HELPERS_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest coverage for project-file path/tech helpers and save/load round-trips.
 *
 * Uses in-memory MainWindow only; under LIBMAN_TESTING closeEvent does not rewrite DOOR Tools.
 **********************************************************************************************************************/
class ProjectFileHelpersTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void pathAndTechHelpers();
    void saveAndLoadRoundTrip();
    void resolveAndDiscoverBranches();
    void existingLibraryValidationAndRename();
    void techRoomFromPdkAttach();
    void schematicToolGetsProjectPdk();
    void saveCollapsesDirectoryLibraryDefines();
    void gdsOnlyCellSurvivesSaveReopen(); //!< Door#23 regression
    void flatWildcardLoadsWaferViewsAndEmViews();
    void saveCollapsesFlatFolderToWildcard();
    void missingSchematicToolNamesPathAndSetting();
    void renameKeepsSiblingAttachesAndMissingDefines(); //!< Door#39
    void saveKeepsAbsolutePathsAndComments(); //!< Door#42
    void saveKeepsRelativeParentLibraryPaths(); //!< Door#45
};

#endif // TST_PROJECTFILE_HELPERS_H
