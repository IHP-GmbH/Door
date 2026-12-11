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

#ifndef SKILLSTORE_H
#define SKILLSTORE_H

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

/*!*******************************************************************************************************************
 * \struct AgentSkill
 * \brief One agent instruction pack (clear body when unlocked).
 **********************************************************************************************************************/
struct AgentSkill {
    QString id;
    QString title;
    bool enabled = true;
    QStringList tags;
    QString body;
    bool encrypted = false;
    bool locked = false;   //!< encrypted and passphrase missing / wrong
    bool shipped = false;  //!< present in install tree
    bool userOverride = false; //!< present in AppData (wins over shipped)
    QString sourcePath;    //!< path of the winning file
    QJsonObject envelope;  //!< raw enc envelope when locked
};

/*!*******************************************************************************************************************
 * \class SkillStore
 * \brief Loads shipped + user agent skills; decrypts with unlock passphrase.
 **********************************************************************************************************************/
class SkillStore
{
public:
    SkillStore();

    static QString installDir();
    static QString userDir();

    void reload();

    QVector<AgentSkill> skills() const { return m_skills; }
    AgentSkill skillById(const QString &id) const;

    QString unlockPassphrase() const { return m_passphrase; }
    void setUnlockPassphrase(const QString &passphrase, bool persist);
    void clearUnlockPassphrase(bool clearPersisted);
    bool hasPersistedUnlock() const;

    /*! Bodies of enabled, unlocked skills for the system prompt. */
    QStringList enabledBodies() const;

    bool saveClearSkill(const AgentSkill &skill, QString *errorOut = nullptr);
    bool saveEncryptedSkill(const AgentSkill &skill,
                            const QString &passphrase,
                            QString *errorOut = nullptr);
    bool importFile(const QString &path, QString *errorOut = nullptr);
    bool exportClear(const QString &id, const QString &path, QString *errorOut = nullptr);
    bool exportEncrypted(const QString &id,
                         const QString &path,
                         const QString &passphrase,
                         QString *errorOut = nullptr);
    bool removeSkill(const QString &id, QString *errorOut = nullptr);
    bool setEnabled(const QString &id, bool enabled, QString *errorOut = nullptr);

private:
    void loadPersistedUnlock();
    void loadDir(const QString &dir, bool shipped);
    bool parseClear(const QJsonObject &obj, AgentSkill *out, QString *errorOut) const;
    bool tryDecrypt(AgentSkill *skill) const;

    QVector<AgentSkill> m_skills;
    QString m_passphrase;
};

#endif // SKILLSTORE_H
