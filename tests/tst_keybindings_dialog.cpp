#include "tst_keybindings_dialog.h"
#include "keybindings.h"
#include "keybindingsdialog.h"
#include <QtTest/QtTest>

void KeyBindingsDialogTest::smoke()
{
    const QMap<QString, QKeySequence> cur = KeyBindings::defaults();
    KeyBindingsDialog dlg(cur);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.show();
    QTest::qWait(30);
    QMetaObject::invokeMethod(&dlg, "restoreDefaults", Qt::DirectConnection);
    QVERIFY(!dlg.bindings().isEmpty());
}
