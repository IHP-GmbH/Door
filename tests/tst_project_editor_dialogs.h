#ifndef TST_PROJECT_EDITOR_DIALOGS_H
#define TST_PROJECT_EDITOR_DIALOGS_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest smoke for Import/Export dialog slots (ProjectEditor skipped under offscreen).
 *
 * Under LIBMAN_TESTING, Import/Export destructors do not rewrite DOOR Import/Export settings.
 **********************************************************************************************************************/
class ProjectEditorDialogsTest : public QObject
{
    Q_OBJECT

private slots:
    void projectEditorImportExport();
};

#endif // TST_PROJECT_EDITOR_DIALOGS_H
