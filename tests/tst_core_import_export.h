#ifndef TST_CORE_IMPORT_EXPORT_H
#define TST_CORE_IMPORT_EXPORT_H

#include <QObject>

class CoreImportExportTest : public QObject
{
    Q_OBJECT
private slots:
    void staticApis();
};

#endif
