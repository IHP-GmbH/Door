#ifndef TST_CORE_IMPORT_EXPORT_H
#define TST_CORE_IMPORT_EXPORT_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest coverage for CoreImportService / CoreExportService static APIs and early-fail import/export.
 *
 * Does not rewrite DOOR Import/Export QSettings under LIBMAN_TESTING.
 **********************************************************************************************************************/
class CoreImportExportTest : public QObject
{
    Q_OBJECT

private slots:
    void staticApis();
    void importExportEarlyFail();
};

#endif // TST_CORE_IMPORT_EXPORT_H
