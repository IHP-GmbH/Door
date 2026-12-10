#include "tst_python_console.h"
#include "python_console.h"
#include <QtTest/QtTest>

/*!*********************************************************************************************************************
 * \brief PythonConsole discover helpers without starting an interpreter session.
 **********************************************************************************************************************/
void PythonConsoleTest::pathHelpers()
{
    PythonConsole console;
    (void)console.findPythonExecutable();
    (void)console.findRoomPackageDir();
    (void)console.findRoomCLibrary();
    (void)console.findDriverScript();
    (void)console.writeEmbeddedDriverFallback();
    QVERIFY(!console.isRunning());
    QVERIFY(!console.isBusy());
    console.stop();
}
