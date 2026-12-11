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

#include "skillstore.h"
#include "skillcrypto.h"
#include "securestore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>

namespace {
const char kUnlockSettingsKey[] = "AGENT_SKILLS_UNLOCK_DPAPI";
const char kClearFmt[] = "door-agent-skill/1";
const char kEncFmt[] = "door-agent-skill-enc/1";

QString sanitizeId(QString id)
{
    id = id.trimmed();
    for (int i = 0; i < id.size(); ++i) {
        const QChar c = id.at(i);
        if (!(c.isLetterOrNumber() || c == QLatin1Char('-') || c == QLatin1Char('_')))
            id[i] = QLatin1Char('_');
    }
    if (id.isEmpty())
        id = QStringLiteral("skill");
    return id;
}
} // namespace

SkillStore::SkillStore()
{
    loadPersistedUnlock();
    reload();
}

QString SkillStore::installDir()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString besideExe = QDir(appDir).filePath(QStringLiteral("agent-skills"));
    if (QDir(besideExe).exists())
        return besideExe;
    // Linux dist-bundle: door ELF in bin/, skills often also at bundle root.
    const QDir parent(QDir(appDir).absoluteFilePath(QStringLiteral("..")));
    const QString besideBundle = parent.filePath(QStringLiteral("agent-skills"));
    if (QDir(besideBundle).exists())
        return QDir::cleanPath(besideBundle);
    return besideExe;
}

QString SkillStore::userDir()
{
    // Stable path: %AppData%/DOOR/agent-skills (Roaming; matches QSettings org "DOOR").
    const QString base =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return QDir(base).filePath(QStringLiteral("DOOR/agent-skills"));
}

void SkillStore::loadPersistedUnlock()
{
    QSettings settings(QStringLiteral("DOOR"));
    const QString enc = settings.value(QString::fromLatin1(kUnlockSettingsKey)).toString();
    if (enc.isEmpty())
        return;
    m_passphrase = SecureStore::unprotectFromBase64(enc);
}

bool SkillStore::hasPersistedUnlock() const
{
    QSettings settings(QStringLiteral("DOOR"));
    return !settings.value(QString::fromLatin1(kUnlockSettingsKey)).toString().isEmpty();
}

void SkillStore::setUnlockPassphrase(const QString &passphrase, bool persist)
{
    m_passphrase = passphrase;
    if (persist) {
        QSettings settings(QStringLiteral("DOOR"));
        const QString enc = SecureStore::protectToBase64(passphrase);
        if (!enc.isEmpty())
            settings.setValue(QString::fromLatin1(kUnlockSettingsKey), enc);
    }
    reload();
}

void SkillStore::clearUnlockPassphrase(bool clearPersisted)
{
    m_passphrase.clear();
    if (clearPersisted) {
        QSettings settings(QStringLiteral("DOOR"));
        settings.remove(QString::fromLatin1(kUnlockSettingsKey));
    }
    reload();
}

bool SkillStore::parseClear(const QJsonObject &obj, AgentSkill *out, QString *errorOut) const
{
    if (obj.value(QStringLiteral("format")).toString() != QLatin1String(kClearFmt)) {
        if (errorOut)
            *errorOut = QStringLiteral("unsupported skill format");
        return false;
    }
    out->id = sanitizeId(obj.value(QStringLiteral("id")).toString());
    out->title = obj.value(QStringLiteral("title")).toString();
    if (out->title.isEmpty())
        out->title = out->id;
    out->enabled = obj.value(QStringLiteral("enabled")).toBool(true);
    out->body = obj.value(QStringLiteral("body")).toString();
    out->tags.clear();
    const QJsonArray tags = obj.value(QStringLiteral("tags")).toArray();
    for (const QJsonValue &v : tags)
        out->tags << v.toString();
    out->encrypted = false;
    out->locked = false;
    out->envelope = QJsonObject();
    return true;
}

bool SkillStore::tryDecrypt(AgentSkill *skill) const
{
    if (!skill->encrypted || m_passphrase.isEmpty())
        return false;
    QString err;
    const QJsonObject clear = SkillCrypto::decryptSkill(skill->envelope, m_passphrase, &err);
    if (clear.isEmpty())
        return false;
    AgentSkill tmp;
    if (!parseClear(clear, &tmp, nullptr))
        return false;
    skill->body = tmp.body;
    skill->tags = tmp.tags;
    skill->enabled = tmp.enabled;
    if (!tmp.title.isEmpty())
        skill->title = tmp.title;
    skill->locked = false;
    return true;
}

void SkillStore::loadDir(const QString &dirPath, bool shipped)
{
    QDir dir(dirPath);
    if (!dir.exists())
        return;

    const QStringList names = dir.entryList(
        QStringList{QStringLiteral("*.door-skill.json"), QStringLiteral("*.door-skill.enc")},
        QDir::Files,
        QDir::Name);

    for (const QString &name : names) {
        const QString path = dir.filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray bytes = f.readAll();
        f.close();
        QJsonParseError pe;
        const QJsonDocument doc = QJsonDocument::fromJson(bytes, &pe);
        if (pe.error != QJsonParseError::NoError || !doc.isObject())
            continue;
        const QJsonObject obj = doc.object();
        AgentSkill skill;
        skill.sourcePath = path;
        skill.shipped = shipped;
        skill.userOverride = !shipped;

        const QString fmt = obj.value(QStringLiteral("format")).toString();
        if (fmt == QLatin1String(kClearFmt)) {
            if (!parseClear(obj, &skill, nullptr))
                continue;
        } else if (fmt == QLatin1String(kEncFmt)) {
            skill.encrypted = true;
            skill.locked = true;
            skill.id = sanitizeId(obj.value(QStringLiteral("id")).toString());
            skill.title = obj.value(QStringLiteral("title")).toString();
            if (skill.title.isEmpty())
                skill.title = skill.id;
            skill.enabled = true;
            skill.envelope = obj;
            tryDecrypt(&skill);
        } else {
            continue;
        }

        // Merge by id: later load (user) replaces earlier (shipped).
        bool replaced = false;
        for (int i = 0; i < m_skills.size(); ++i) {
            if (m_skills.at(i).id == skill.id) {
                if (shipped && m_skills.at(i).userOverride)
                    ; // keep user
                else {
                    if (!shipped)
                        skill.shipped = m_skills.at(i).shipped || skill.shipped;
                    m_skills[i] = skill;
                }
                replaced = true;
                break;
            }
        }
        if (!replaced)
            m_skills.push_back(skill);
    }
}

void SkillStore::reload()
{
    m_skills.clear();
    loadDir(installDir(), true);
    loadDir(userDir(), false);
}

AgentSkill SkillStore::skillById(const QString &id) const
{
    for (const AgentSkill &s : m_skills) {
        if (s.id == id)
            return s;
    }
    return {};
}

QStringList SkillStore::enabledBodies() const
{
    QStringList out;
    for (const AgentSkill &s : m_skills) {
        if (!s.enabled || s.locked || s.body.trimmed().isEmpty())
            continue;
        QString block = QStringLiteral("### %1 (%2)\n%3").arg(s.title, s.id, s.body.trimmed());
        out << block;
    }
    return out;
}

bool SkillStore::saveClearSkill(const AgentSkill &skill, QString *errorOut)
{
    AgentSkill s = skill;
    s.id = sanitizeId(s.id);
    if (s.id.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("empty skill id");
        return false;
    }

    QDir().mkpath(userDir());
    QJsonObject obj;
    obj.insert(QStringLiteral("format"), QLatin1String(kClearFmt));
    obj.insert(QStringLiteral("id"), s.id);
    obj.insert(QStringLiteral("title"), s.title.isEmpty() ? s.id : s.title);
    obj.insert(QStringLiteral("enabled"), s.enabled);
    QJsonArray tags;
    for (const QString &t : s.tags)
        tags.append(t);
    obj.insert(QStringLiteral("tags"), tags);
    obj.insert(QStringLiteral("body"), s.body);

    const QString path = QDir(userDir()).filePath(s.id + QStringLiteral(".door-skill.json"));
    // Prefer clear over leftover enc for same id.
    QFile::remove(QDir(userDir()).filePath(s.id + QStringLiteral(".door-skill.enc")));

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut)
            *errorOut = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    f.close();
    reload();
    return true;
}

bool SkillStore::saveEncryptedSkill(const AgentSkill &skill,
                                    const QString &passphrase,
                                    QString *errorOut)
{
    AgentSkill s = skill;
    s.id = sanitizeId(s.id);
    QJsonObject clear;
    clear.insert(QStringLiteral("format"), QLatin1String(kClearFmt));
    clear.insert(QStringLiteral("id"), s.id);
    clear.insert(QStringLiteral("title"), s.title.isEmpty() ? s.id : s.title);
    clear.insert(QStringLiteral("enabled"), s.enabled);
    QJsonArray tags;
    for (const QString &t : s.tags)
        tags.append(t);
    clear.insert(QStringLiteral("tags"), tags);
    clear.insert(QStringLiteral("body"), s.body);

    const QJsonObject env = SkillCrypto::encryptSkill(clear, passphrase, errorOut);
    if (env.isEmpty())
        return false;

    QDir().mkpath(userDir());
    const QString path = QDir(userDir()).filePath(s.id + QStringLiteral(".door-skill.enc"));
    QFile::remove(QDir(userDir()).filePath(s.id + QStringLiteral(".door-skill.json")));

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut)
            *errorOut = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    f.write(QJsonDocument(env).toJson(QJsonDocument::Indented));
    f.close();
    reload();
    return true;
}

bool SkillStore::importFile(const QString &path, QString *errorOut)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("cannot read %1").arg(path);
        return false;
    }
    const QByteArray bytes = f.readAll();
    f.close();
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut)
            *errorOut = QStringLiteral("invalid JSON");
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString fmt = obj.value(QStringLiteral("format")).toString();
    QDir().mkpath(userDir());

    if (fmt == QLatin1String(kClearFmt)) {
        AgentSkill s;
        if (!parseClear(obj, &s, errorOut))
            return false;
        return saveClearSkill(s, errorOut);
    }
    if (fmt == QLatin1String(kEncFmt)) {
        const QString id = sanitizeId(obj.value(QStringLiteral("id")).toString());
        const QString dest = QDir(userDir()).filePath(id + QStringLiteral(".door-skill.enc"));
        QFile::remove(QDir(userDir()).filePath(id + QStringLiteral(".door-skill.json")));
        QFile out(dest);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (errorOut)
                *errorOut = QStringLiteral("cannot write %1").arg(dest);
            return false;
        }
        out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
        out.close();
        reload();
        return true;
    }
    if (errorOut)
        *errorOut = QStringLiteral("unsupported skill format");
    return false;
}

bool SkillStore::exportClear(const QString &id, const QString &path, QString *errorOut)
{
    const AgentSkill s = skillById(id);
    if (s.id.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("skill not found");
        return false;
    }
    if (s.locked) {
        if (errorOut)
            *errorOut = QStringLiteral("skill is locked; unlock first");
        return false;
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("format"), QLatin1String(kClearFmt));
    obj.insert(QStringLiteral("id"), s.id);
    obj.insert(QStringLiteral("title"), s.title);
    obj.insert(QStringLiteral("enabled"), s.enabled);
    QJsonArray tags;
    for (const QString &t : s.tags)
        tags.append(t);
    obj.insert(QStringLiteral("tags"), tags);
    obj.insert(QStringLiteral("body"), s.body);

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut)
            *errorOut = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}

bool SkillStore::exportEncrypted(const QString &id,
                                 const QString &path,
                                 const QString &passphrase,
                                 QString *errorOut)
{
    const AgentSkill s = skillById(id);
    if (s.id.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("skill not found");
        return false;
    }
    if (s.locked) {
        if (errorOut)
            *errorOut = QStringLiteral("skill is locked; unlock first");
        return false;
    }
    QJsonObject clear;
    clear.insert(QStringLiteral("format"), QLatin1String(kClearFmt));
    clear.insert(QStringLiteral("id"), s.id);
    clear.insert(QStringLiteral("title"), s.title);
    clear.insert(QStringLiteral("enabled"), s.enabled);
    QJsonArray tags;
    for (const QString &t : s.tags)
        tags.append(t);
    clear.insert(QStringLiteral("tags"), tags);
    clear.insert(QStringLiteral("body"), s.body);

    const QJsonObject env = SkillCrypto::encryptSkill(clear, passphrase, errorOut);
    if (env.isEmpty())
        return false;

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut)
            *errorOut = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    f.write(QJsonDocument(env).toJson(QJsonDocument::Indented));
    return true;
}

bool SkillStore::removeSkill(const QString &id, QString *errorOut)
{
    const AgentSkill s = skillById(id);
    if (s.id.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("skill not found");
        return false;
    }

    // Remove user copies. If a shipped file remains, write enabled:false stub in AppData.
    QFile::remove(QDir(userDir()).filePath(id + QStringLiteral(".door-skill.json")));
    QFile::remove(QDir(userDir()).filePath(id + QStringLiteral(".door-skill.enc")));

    const bool stillShipped =
        QFile::exists(QDir(installDir()).filePath(id + QStringLiteral(".door-skill.json")))
        || QFile::exists(QDir(installDir()).filePath(id + QStringLiteral(".door-skill.enc")));
    if (stillShipped) {
        AgentSkill stub;
        stub.id = id;
        stub.title = s.title;
        stub.enabled = false;
        stub.body = QString();
        stub.tags = s.tags;
        return saveClearSkill(stub, errorOut);
    }

    reload();
    return true;
}

bool SkillStore::setEnabled(const QString &id, bool enabled, QString *errorOut)
{
    AgentSkill s = skillById(id);
    if (s.id.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("skill not found");
        return false;
    }
    if (s.locked) {
        if (errorOut)
            *errorOut = QStringLiteral("skill is locked; unlock first");
        return false;
    }
    s.enabled = enabled;
    if (s.encrypted && !m_passphrase.isEmpty())
        return saveEncryptedSkill(s, m_passphrase, errorOut);
    return saveClearSkill(s, errorOut);
}
