#ifndef TST_PROJECTFILE_HELPERS_H
#define TST_PROJECTFILE_HELPERS_H

#include <QObject>

/*! QtTest coverage for project-file path/tech helpers and save/load. */
class ProjectFileHelpersTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void pathAndTechHelpers();
    void saveAndLoadRoundTrip();
};

#endif // TST_PROJECTFILE_HELPERS_H
