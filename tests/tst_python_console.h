#ifndef TST_PYTHON_CONSOLE_H
#define TST_PYTHON_CONSOLE_H

#include <QObject>

class PythonConsoleTest : public QObject
{
    Q_OBJECT
private slots:
    void pathHelpers();
};

#endif
