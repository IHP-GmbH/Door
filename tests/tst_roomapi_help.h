#ifndef TST_ROOMAPI_HELP_H
#define TST_ROOMAPI_HELP_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest coverage for RoomApiDocIndex and RoomApiHelpPanel navigation.
 **********************************************************************************************************************/
class RoomApiHelpTest : public QObject
{
    Q_OBJECT

private slots:
    void docIndexAndPanel();
};

#endif // TST_ROOMAPI_HELP_H
