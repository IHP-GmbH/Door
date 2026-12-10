#ifndef TST_PYTHON_CONSOLE_H
#define TST_PYTHON_CONSOLE_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest coverage for PythonConsole path helpers (no interpreter start).
 **********************************************************************************************************************/
class PythonConsoleTest : public QObject
{
    Q_OBJECT

private slots:
    void pathHelpers();
};

#endif // TST_PYTHON_CONSOLE_H
