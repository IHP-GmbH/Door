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

#include "agentskillsdialog.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

/*!*******************************************************************************************************************
 * \brief Builds the Agent Skills editor dialog.
 **********************************************************************************************************************/
AgentSkillsDialog::AgentSkillsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Agent Skills"));
    setModal(true);
    resize(860, 560);

    auto *root = new QHBoxLayout(this);

    auto *left = new QVBoxLayout();
    m_list = new QListWidget(this);
    m_list->setMinimumWidth(220);
    left->addWidget(m_list, 1);

    auto *leftBtns = new QHBoxLayout();
    auto *newBtn = new QPushButton(tr("New"), this);
    auto *delBtn = new QPushButton(tr("Delete"), this);
    leftBtns->addWidget(newBtn);
    leftBtns->addWidget(delBtn);
    left->addLayout(leftBtns);
    root->addLayout(left);

    auto *right = new QVBoxLayout();
    auto *meta = new QHBoxLayout();
    meta->addWidget(new QLabel(tr("Title:"), this));
    m_titleEdit = new QLineEdit(this);
    meta->addWidget(m_titleEdit, 1);
    meta->addWidget(new QLabel(tr("Id:"), this));
    m_idEdit = new QLineEdit(this);
    m_idEdit->setMaximumWidth(160);
    meta->addWidget(m_idEdit);
    right->addLayout(meta);

    auto *meta2 = new QHBoxLayout();
    meta2->addWidget(new QLabel(tr("Tags:"), this));
    m_tagsEdit = new QLineEdit(this);
    m_tagsEdit->setPlaceholderText(tr("em, room, interop"));
    meta2->addWidget(m_tagsEdit, 1);
    m_enabledCheck = new QCheckBox(tr("Enabled"), this);
    meta2->addWidget(m_enabledCheck);
    right->addLayout(meta2);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    right->addWidget(m_statusLabel);

    m_bodyEdit = new QPlainTextEdit(this);
    m_bodyEdit->setPlaceholderText(tr("Skill instructions for the Assistant (markdown/text)…"));
    right->addWidget(m_bodyEdit, 1);

    auto *actions = new QHBoxLayout();
    m_saveBtn = new QPushButton(tr("Save"), this);
    auto *importBtn = new QPushButton(tr("Import…"), this);
    auto *exportClearBtn = new QPushButton(tr("Export…"), this);
    auto *exportEncBtn = new QPushButton(tr("Export encrypted…"), this);
    auto *unlockBtn = new QPushButton(tr("Set unlock key…"), this);
    auto *lockBtn = new QPushButton(tr("Lock"), this);
    actions->addWidget(m_saveBtn);
    actions->addWidget(importBtn);
    actions->addWidget(exportClearBtn);
    actions->addWidget(exportEncBtn);
    actions->addStretch(1);
    actions->addWidget(unlockBtn);
    actions->addWidget(lockBtn);
    right->addLayout(actions);

    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(box, &QDialogButtonBox::clicked, this, [this, box](QAbstractButton *b) {
        if (box->buttonRole(b) == QDialogButtonBox::RejectRole
            || box->buttonRole(b) == QDialogButtonBox::AcceptRole)
            close();
    });
    right->addWidget(box);

    root->addLayout(right, 1);

    connect(m_list, &QListWidget::currentRowChanged, this, &AgentSkillsDialog::onSelectionChanged);
    connect(newBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onNew);
    connect(delBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onDelete);
    connect(m_saveBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onSave);
    connect(importBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onImport);
    connect(exportClearBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onExportClear);
    connect(exportEncBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onExportEncrypted);
    connect(unlockBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onSetUnlockKey);
    connect(lockBtn, &QPushButton::clicked, this, &AgentSkillsDialog::onLock);
    connect(m_enabledCheck, &QCheckBox::toggled, this, &AgentSkillsDialog::onEnabledToggled);

    refreshList();
}

void AgentSkillsDialog::refreshList(const QString &selectId)
{
    const QString keep = selectId.isEmpty() ? currentId() : selectId;
    m_list->blockSignals(true);
    m_list->clear();
    int selectRow = -1;
    const QVector<AgentSkill> skills = m_store.skills();
    for (int i = 0; i < skills.size(); ++i) {
        const AgentSkill &s = skills.at(i);
        QString label = s.title;
        if (s.locked)
            label += tr(" [locked]");
        else if (s.encrypted)
            label += tr(" [enc]");
        if (s.shipped && !s.userOverride)
            label += tr(" [shipped]");
        else if (s.shipped && s.userOverride)
            label += tr(" [override]");
        if (!s.enabled)
            label += tr(" [off]");
        auto *item = new QListWidgetItem(label, m_list);
        item->setData(Qt::UserRole, s.id);
        if (s.id == keep)
            selectRow = i;
    }
    m_list->blockSignals(false);
    if (selectRow >= 0)
        m_list->setCurrentRow(selectRow);
    else if (m_list->count() > 0)
        m_list->setCurrentRow(0);
    else
        loadEditor({});
}

QString AgentSkillsDialog::currentId() const
{
    auto *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void AgentSkillsDialog::loadEditor(const AgentSkill &skill)
{
    const bool locked = skill.locked;
    m_titleEdit->setText(skill.title);
    m_idEdit->setText(skill.id);
    m_idEdit->setReadOnly(!skill.id.isEmpty() && (skill.shipped || skill.userOverride));
    m_tagsEdit->setText(skill.tags.join(QStringLiteral(", ")));
    m_enabledCheck->blockSignals(true);
    m_enabledCheck->setChecked(skill.enabled);
    m_enabledCheck->blockSignals(false);
    m_bodyEdit->setPlainText(locked ? QString() : skill.body);
    m_bodyEdit->setReadOnly(locked);
    m_titleEdit->setReadOnly(locked);
    m_tagsEdit->setReadOnly(locked);
    m_enabledCheck->setEnabled(!locked && !skill.id.isEmpty());
    m_saveBtn->setEnabled(!locked);

    QString status;
    if (skill.id.isEmpty()) {
        status = tr("No skill selected. New skills are saved under %%AppData%%/DOOR/agent-skills/.");
    } else if (locked) {
        status = tr("Encrypted — body hidden until unlock key is set.");
    } else if (skill.shipped && !skill.userOverride) {
        status = tr("Shipped with Door (%1). Saving writes an AppData override.")
                     .arg(QDir::toNativeSeparators(skill.sourcePath));
    } else {
        status = tr("File: %1").arg(QDir::toNativeSeparators(skill.sourcePath));
    }
    if (!m_store.unlockPassphrase().isEmpty())
        status += tr("  |  Unlock key is set in this session.");
    m_statusLabel->setText(status);
}

AgentSkill AgentSkillsDialog::editorToSkill() const
{
    AgentSkill s = m_store.skillById(currentId());
    s.title = m_titleEdit->text().trimmed();
    s.id = m_idEdit->text().trimmed();
    s.enabled = m_enabledCheck->isChecked();
    s.body = m_bodyEdit->toPlainText();
    s.tags.clear();
    const QStringList raw = m_tagsEdit->text().split(QLatin1Char(','));
    for (QString t : raw) {
        t = t.trimmed();
        if (!t.isEmpty())
            s.tags << t;
    }
    return s;
}

void AgentSkillsDialog::onSelectionChanged()
{
    const QString id = currentId();
    if (id.isEmpty()) {
        loadEditor({});
        return;
    }
    loadEditor(m_store.skillById(id));
}

void AgentSkillsDialog::onNew()
{
    AgentSkill s;
    s.id = QStringLiteral("new-skill");
    s.title = tr("New skill");
    s.enabled = true;
    s.body = QStringLiteral("Instructions for the Door Assistant…\n");
    m_idEdit->setReadOnly(false);
    loadEditor(s);
    m_list->clearSelection();
    m_titleEdit->setFocus();
}

void AgentSkillsDialog::onDelete()
{
    const QString id = currentId();
    if (id.isEmpty())
        return;
    if (QMessageBox::question(this,
                              tr("Delete skill"),
                              tr("Remove “%1”? Shipped skills are disabled via an AppData stub.")
                                  .arg(id))
        != QMessageBox::Yes) {
        return;
    }
    QString err;
    if (!m_store.removeSkill(id, &err)) {
        QMessageBox::warning(this, tr("Delete failed"), err);
        return;
    }
    refreshList();
}

void AgentSkillsDialog::onSave()
{
    AgentSkill s = editorToSkill();
    if (s.id.isEmpty()) {
        QMessageBox::warning(this, tr("Save"), tr("Skill id is required."));
        return;
    }
    QString err;
    if (!m_store.saveClearSkill(s, &err)) {
        QMessageBox::warning(this, tr("Save failed"), err);
        return;
    }
    refreshList(s.id);
}

void AgentSkillsDialog::onImport()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        tr("Import skill"),
        QString(),
        tr("Door skills (*.door-skill.json *.door-skill.enc);;All files (*)"));
    if (path.isEmpty())
        return;
    QString err;
    if (!m_store.importFile(path, &err)) {
        QMessageBox::warning(this, tr("Import failed"), err);
        return;
    }
    refreshList();
}

void AgentSkillsDialog::onExportClear()
{
    const QString id = currentId();
    if (id.isEmpty())
        return;
    const QString path = QFileDialog::getSaveFileName(
        this,
        tr("Export skill"),
        id + QStringLiteral(".door-skill.json"),
        tr("Door skill (*.door-skill.json)"));
    if (path.isEmpty())
        return;
    QString err;
    if (!m_store.exportClear(id, path, &err)) {
        QMessageBox::warning(this, tr("Export failed"), err);
        return;
    }
}

void AgentSkillsDialog::onExportEncrypted()
{
    const QString id = currentId();
    if (id.isEmpty())
        return;
    bool ok = false;
    QString pass = m_store.unlockPassphrase();
    if (pass.isEmpty()) {
        pass = QInputDialog::getText(this,
                                     tr("Export encrypted"),
                                     tr("Passphrase:"),
                                     QLineEdit::Password,
                                     QString(),
                                     &ok);
        if (!ok || pass.isEmpty())
            return;
    }
    const QString path = QFileDialog::getSaveFileName(
        this,
        tr("Export encrypted skill"),
        id + QStringLiteral(".door-skill.enc"),
        tr("Encrypted Door skill (*.door-skill.enc)"));
    if (path.isEmpty())
        return;
    QString err;
    if (!m_store.exportEncrypted(id, path, pass, &err)) {
        QMessageBox::warning(this, tr("Export failed"), err);
        return;
    }
}

void AgentSkillsDialog::onSetUnlockKey()
{
    bool ok = false;
    const QString pass = QInputDialog::getText(this,
                                               tr("Unlock key"),
                                               tr("Passphrase for encrypted skills:"),
                                               QLineEdit::Password,
                                               QString(),
                                               &ok);
    if (!ok)
        return;
    const bool persist = QMessageBox::question(
                             this,
                             tr("Remember key"),
                             tr("Store unlock key for this Windows user (DPAPI)?"))
        == QMessageBox::Yes;
    m_store.setUnlockPassphrase(pass, persist);
    refreshList(currentId());
}

void AgentSkillsDialog::onLock()
{
    m_store.clearUnlockPassphrase(true);
    refreshList(currentId());
}

void AgentSkillsDialog::onEnabledToggled(bool checked)
{
    const QString id = currentId();
    if (id.isEmpty())
        return;
    // Avoid writing on every editor load; only when user toggles an existing skill.
    if (m_bodyEdit->isReadOnly())
        return;
    QString err;
    if (!m_store.setEnabled(id, checked, &err)) {
        // New unsaved skill — ignore.
        Q_UNUSED(err);
    } else {
        refreshList(id);
    }
}
