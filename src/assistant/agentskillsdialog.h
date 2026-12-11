/************************************************************************
 *  DOOR – library manager / ROOM layout interchange.
 *
 *  Copyright (C) 2023–2025 IHP Authors
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 ************************************************************************/

#ifndef AGENTSKILLSDIALOG_H
#define AGENTSKILLSDIALOG_H

#include "skillstore.h"

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

/*!*******************************************************************************************************************
 * \class AgentSkillsDialog
 * \brief Editor for Door Assistant skills (import/export, encrypt, unlock).
 **********************************************************************************************************************/
class AgentSkillsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AgentSkillsDialog(QWidget *parent = nullptr);

private slots:
    void onSelectionChanged();
    void onNew();
    void onDelete();
    void onSave();
    void onImport();
    void onExportClear();
    void onExportEncrypted();
    void onSetUnlockKey();
    void onLock();
    void onEnabledToggled(bool checked);

private:
    void refreshList(const QString &selectId = QString());
    void loadEditor(const AgentSkill &skill);
    QString currentId() const;
    AgentSkill editorToSkill() const;

    SkillStore m_store;
    QListWidget *m_list = nullptr;
    QLineEdit *m_titleEdit = nullptr;
    QLineEdit *m_idEdit = nullptr;
    QLineEdit *m_tagsEdit = nullptr;
    QCheckBox *m_enabledCheck = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPlainTextEdit *m_bodyEdit = nullptr;
    QPushButton *m_saveBtn = nullptr;
};

#endif // AGENTSKILLSDIALOG_H
