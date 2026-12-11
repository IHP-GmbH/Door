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

#include "skillcrypto.h"

#include <QJsonDocument>
#include <QRandomGenerator>

#include <cstring>
#ifdef Q_OS_WIN
#  include <cwchar>
#endif

#ifdef Q_OS_WIN
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <bcrypt.h>
#  ifndef NT_SUCCESS
#    define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#  endif
#endif

namespace SkillCrypto {
namespace {

#ifdef Q_OS_WIN

QByteArray randomBytes(int n)
{
    QByteArray out(n, 0);
    BCRYPT_ALG_HANDLE rng = nullptr;
    if (!NT_SUCCESS(BCryptOpenAlgorithmProvider(&rng, BCRYPT_RNG_ALGORITHM, nullptr, 0))) {
        for (int i = 0; i < n; ++i)
            out[i] = static_cast<char>(QRandomGenerator::global()->generate() & 0xFF);
        return out;
    }
    BCryptGenRandom(rng, reinterpret_cast<PUCHAR>(out.data()), static_cast<ULONG>(n), 0);
    BCryptCloseAlgorithmProvider(rng, 0);
    return out;
}

bool deriveKey(const QString &passphrase,
               const QByteArray &salt,
               int iters,
               QByteArray *keyOut,
               QString *errorOut)
{
    BCRYPT_ALG_HANDLE hashAlg = nullptr;
    NTSTATUS st = BCryptOpenAlgorithmProvider(&hashAlg,
                                              BCRYPT_SHA256_ALGORITHM,
                                              nullptr,
                                              BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!NT_SUCCESS(st)) {
        if (errorOut)
            *errorOut = QStringLiteral("BCryptOpenAlgorithmProvider(SHA256) failed");
        return false;
    }

    QByteArray pass = passphrase.toUtf8();
    QByteArray key(32, 0);
    st = BCryptDeriveKeyPBKDF2(hashAlg,
                               reinterpret_cast<PUCHAR>(pass.data()),
                               static_cast<ULONG>(pass.size()),
                               reinterpret_cast<PUCHAR>(const_cast<char *>(salt.constData())),
                               static_cast<ULONG>(salt.size()),
                               static_cast<ULONGLONG>(iters),
                               reinterpret_cast<PUCHAR>(key.data()),
                               static_cast<ULONG>(key.size()),
                               0);
    BCryptCloseAlgorithmProvider(hashAlg, 0);
    if (!NT_SUCCESS(st)) {
        if (errorOut)
            *errorOut = QStringLiteral("PBKDF2 failed");
        return false;
    }
    *keyOut = key;
    return true;
}

bool aesGcmEncrypt(const QByteArray &key,
                   const QByteArray &nonce,
                   const QByteArray &plain,
                   QByteArray *cipherAndTag,
                   QString *errorOut)
{
    BCRYPT_ALG_HANDLE aes = nullptr;
    NTSTATUS st = BCryptOpenAlgorithmProvider(&aes, BCRYPT_AES_ALGORITHM, nullptr, 0);
    if (!NT_SUCCESS(st)) {
        if (errorOut)
            *errorOut = QStringLiteral("BCryptOpenAlgorithmProvider(AES) failed");
        return false;
    }

    const wchar_t *gcm = BCRYPT_CHAIN_MODE_GCM;
    st = BCryptSetProperty(aes,
                           BCRYPT_CHAINING_MODE,
                           reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(gcm)),
                           static_cast<ULONG>((wcslen(gcm) + 1) * sizeof(wchar_t)),
                           0);
    if (!NT_SUCCESS(st)) {
        BCryptCloseAlgorithmProvider(aes, 0);
        if (errorOut)
            *errorOut = QStringLiteral("Set GCM mode failed");
        return false;
    }

    BCRYPT_KEY_HANDLE keyHandle = nullptr;
    st = BCryptGenerateSymmetricKey(aes,
                                    &keyHandle,
                                    nullptr,
                                    0,
                                    reinterpret_cast<PUCHAR>(const_cast<char *>(key.constData())),
                                    static_cast<ULONG>(key.size()),
                                    0);
    if (!NT_SUCCESS(st)) {
        BCryptCloseAlgorithmProvider(aes, 0);
        if (errorOut)
            *errorOut = QStringLiteral("GenerateSymmetricKey failed");
        return false;
    }

    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
    BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
    QByteArray nonceMut = nonce;
    QByteArray tag(16, 0);
    authInfo.pbNonce = reinterpret_cast<PUCHAR>(nonceMut.data());
    authInfo.cbNonce = static_cast<ULONG>(nonceMut.size());
    authInfo.pbTag = reinterpret_cast<PUCHAR>(tag.data());
    authInfo.cbTag = static_cast<ULONG>(tag.size());

    ULONG cbResult = 0;
    QByteArray cipher(plain.size(), 0);
    st = BCryptEncrypt(keyHandle,
                       reinterpret_cast<PUCHAR>(const_cast<char *>(plain.constData())),
                       static_cast<ULONG>(plain.size()),
                       &authInfo,
                       nullptr,
                       0,
                       reinterpret_cast<PUCHAR>(cipher.data()),
                       static_cast<ULONG>(cipher.size()),
                       &cbResult,
                       0);
    BCryptDestroyKey(keyHandle);
    BCryptCloseAlgorithmProvider(aes, 0);
    if (!NT_SUCCESS(st)) {
        if (errorOut)
            *errorOut = QStringLiteral("AES-GCM encrypt failed");
        return false;
    }
    cipher.resize(static_cast<int>(cbResult));
    cipher.append(tag);
    *cipherAndTag = cipher;
    return true;
}

bool aesGcmDecrypt(const QByteArray &key,
                   const QByteArray &nonce,
                   const QByteArray &cipherAndTag,
                   QByteArray *plainOut,
                   QString *errorOut)
{
    if (cipherAndTag.size() < 16) {
        if (errorOut)
            *errorOut = QStringLiteral("ciphertext too short");
        return false;
    }

    BCRYPT_ALG_HANDLE aes = nullptr;
    NTSTATUS st = BCryptOpenAlgorithmProvider(&aes, BCRYPT_AES_ALGORITHM, nullptr, 0);
    if (!NT_SUCCESS(st)) {
        if (errorOut)
            *errorOut = QStringLiteral("BCryptOpenAlgorithmProvider(AES) failed");
        return false;
    }

    const wchar_t *gcm = BCRYPT_CHAIN_MODE_GCM;
    st = BCryptSetProperty(aes,
                           BCRYPT_CHAINING_MODE,
                           reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(gcm)),
                           static_cast<ULONG>((wcslen(gcm) + 1) * sizeof(wchar_t)),
                           0);
    if (!NT_SUCCESS(st)) {
        BCryptCloseAlgorithmProvider(aes, 0);
        if (errorOut)
            *errorOut = QStringLiteral("Set GCM mode failed");
        return false;
    }

    BCRYPT_KEY_HANDLE keyHandle = nullptr;
    st = BCryptGenerateSymmetricKey(aes,
                                    &keyHandle,
                                    nullptr,
                                    0,
                                    reinterpret_cast<PUCHAR>(const_cast<char *>(key.constData())),
                                    static_cast<ULONG>(key.size()),
                                    0);
    if (!NT_SUCCESS(st)) {
        BCryptCloseAlgorithmProvider(aes, 0);
        if (errorOut)
            *errorOut = QStringLiteral("GenerateSymmetricKey failed");
        return false;
    }

    const int cipherLen = cipherAndTag.size() - 16;
    QByteArray cipher = cipherAndTag.left(cipherLen);
    QByteArray tag = cipherAndTag.right(16);

    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
    BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
    QByteArray nonceMut = nonce;
    authInfo.pbNonce = reinterpret_cast<PUCHAR>(nonceMut.data());
    authInfo.cbNonce = static_cast<ULONG>(nonceMut.size());
    authInfo.pbTag = reinterpret_cast<PUCHAR>(tag.data());
    authInfo.cbTag = static_cast<ULONG>(tag.size());

    ULONG cbResult = 0;
    QByteArray plain(cipherLen, 0);
    st = BCryptDecrypt(keyHandle,
                       reinterpret_cast<PUCHAR>(cipher.data()),
                       static_cast<ULONG>(cipher.size()),
                       &authInfo,
                       nullptr,
                       0,
                       reinterpret_cast<PUCHAR>(plain.data()),
                       static_cast<ULONG>(plain.size()),
                       &cbResult,
                       0);
    BCryptDestroyKey(keyHandle);
    BCryptCloseAlgorithmProvider(aes, 0);
    if (!NT_SUCCESS(st)) {
        if (errorOut)
            *errorOut = QStringLiteral("AES-GCM decrypt failed (wrong key?)");
        return false;
    }
    plain.resize(static_cast<int>(cbResult));
    *plainOut = plain;
    return true;
}

#else // !Q_OS_WIN

bool deriveKey(const QString &, const QByteArray &, int, QByteArray *, QString *errorOut)
{
    if (errorOut)
        *errorOut = QStringLiteral("Skill encryption requires Windows BCrypt");
    return false;
}
bool aesGcmEncrypt(const QByteArray &, const QByteArray &, const QByteArray &, QByteArray *, QString *errorOut)
{
    if (errorOut)
        *errorOut = QStringLiteral("Skill encryption requires Windows BCrypt");
    return false;
}
bool aesGcmDecrypt(const QByteArray &, const QByteArray &, const QByteArray &, QByteArray *, QString *errorOut)
{
    if (errorOut)
        *errorOut = QStringLiteral("Skill encryption requires Windows BCrypt");
    return false;
}
QByteArray randomBytes(int n)
{
    QByteArray out(n, 0);
    for (int i = 0; i < n; ++i)
        out[i] = static_cast<char>(QRandomGenerator::global()->generate() & 0xFF);
    return out;
}

#endif

} // namespace

QJsonObject encryptSkill(const QJsonObject &clearSkill, const QString &passphrase, QString *errorOut)
{
    if (passphrase.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("empty passphrase");
        return {};
    }

    const QByteArray salt = randomBytes(16);
    const QByteArray nonce = randomBytes(12);
    QByteArray key;
    if (!deriveKey(passphrase, salt, kDefaultIters, &key, errorOut))
        return {};

    const QByteArray plain = QJsonDocument(clearSkill).toJson(QJsonDocument::Compact);
    QByteArray cipherAndTag;
    if (!aesGcmEncrypt(key, nonce, plain, &cipherAndTag, errorOut))
        return {};

    QJsonObject env;
    env.insert(QStringLiteral("format"), QStringLiteral("door-agent-skill-enc/1"));
    env.insert(QStringLiteral("id"), clearSkill.value(QStringLiteral("id")).toString());
    env.insert(QStringLiteral("title"), clearSkill.value(QStringLiteral("title")).toString());
    env.insert(QStringLiteral("kdf"), QStringLiteral("PBKDF2-SHA256"));
    env.insert(QStringLiteral("iters"), kDefaultIters);
    env.insert(QStringLiteral("salt"), QString::fromLatin1(salt.toBase64()));
    env.insert(QStringLiteral("nonce"), QString::fromLatin1(nonce.toBase64()));
    env.insert(QStringLiteral("ciphertext"), QString::fromLatin1(cipherAndTag.toBase64()));
    return env;
}

QJsonObject decryptSkill(const QJsonObject &envelope, const QString &passphrase, QString *errorOut)
{
    if (passphrase.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("empty passphrase");
        return {};
    }
    if (envelope.value(QStringLiteral("format")).toString()
        != QStringLiteral("door-agent-skill-enc/1")) {
        if (errorOut)
            *errorOut = QStringLiteral("not an encrypted skill envelope");
        return {};
    }

    const int iters = envelope.value(QStringLiteral("iters")).toInt(kDefaultIters);
    const QByteArray salt = QByteArray::fromBase64(
        envelope.value(QStringLiteral("salt")).toString().toLatin1());
    const QByteArray nonce = QByteArray::fromBase64(
        envelope.value(QStringLiteral("nonce")).toString().toLatin1());
    const QByteArray cipherAndTag = QByteArray::fromBase64(
        envelope.value(QStringLiteral("ciphertext")).toString().toLatin1());

    QByteArray key;
    if (!deriveKey(passphrase, salt, iters, &key, errorOut))
        return {};

    QByteArray plain;
    if (!aesGcmDecrypt(key, nonce, cipherAndTag, &plain, errorOut))
        return {};

    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(plain, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut)
            *errorOut = QStringLiteral("decrypted payload is not JSON object");
        return {};
    }
    return doc.object();
}

} // namespace SkillCrypto
