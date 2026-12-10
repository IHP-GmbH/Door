#ifndef TST_KEYBINDINGS_DIALOG_H
#define TST_KEYBINDINGS_DIALOG_H

#include <QObject>

/*!*********************************************************************************************************************
 * \brief QtTest smoke for KeyBindingsDialog restoreDefaults / bindings().
 **********************************************************************************************************************/
class KeyBindingsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void smoke();
};

#endif // TST_KEYBINDINGS_DIALOG_H
