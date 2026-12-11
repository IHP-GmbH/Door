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

#ifndef SKILLCRYPTO_H
#define SKILLCRYPTO_H

#include <QByteArray>
#include <QJsonObject>
#include <QString>

/*!*******************************************************************************************************************
 * \namespace SkillCrypto
 * \brief AES-256-GCM envelopes for distributable agent skills (PBKDF2-SHA256).
 **********************************************************************************************************************/
namespace SkillCrypto {

static const int kDefaultIters = 200000;

/*!*******************************************************************************************************************
 * \brief Encrypts clear skill JSON into a door-agent-skill-enc/1 envelope.
 *
 * \param clearSkill Full clear skill object (format door-agent-skill/1).
 * \param passphrase Unlock passphrase.
 * \param errorOut Optional error string.
 * \return Envelope object, or empty on failure.
 **********************************************************************************************************************/
QJsonObject encryptSkill(const QJsonObject &clearSkill,
                         const QString &passphrase,
                         QString *errorOut = nullptr);

/*!*******************************************************************************************************************
 * \brief Decrypts a door-agent-skill-enc/1 envelope to clear skill JSON.
 *
 * \param envelope Encrypted pack (id/title may be plaintext).
 * \param passphrase Unlock passphrase.
 * \param errorOut Optional error string.
 * \return Clear skill object, or empty on failure.
 **********************************************************************************************************************/
QJsonObject decryptSkill(const QJsonObject &envelope,
                         const QString &passphrase,
                         QString *errorOut = nullptr);

} // namespace SkillCrypto

#endif // SKILLCRYPTO_H
