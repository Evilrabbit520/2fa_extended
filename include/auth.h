/**
 * @file auth.h
 *
 * @author Evilrabbit (evilrabbit520@gmail.com)
 *
 * @brief Call related operations.
 *
 * @copyright Licensed under the Apache License, Version 2.0; see the file LICENSE for details.
 *
 */

#ifndef TFA_AUTH_H__
#define TFA_AUTH_H__

#include <cctype>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <string>

#include "otp.h"

namespace auth
{
    /**
     * Canonical form of a stored key: no whitespace, upper case and no
     * trailing Base32 padding. The decoder re-adds padding when needed.
     */
    inline std::string normalizeSecret(const std::string &t_secret)
    {
        std::string normalized;
        normalized.reserve(t_secret.size());

        for (unsigned char c : t_secret)
        {
            if (std::isspace(c))
            {
                continue;
            }
            normalized.push_back(static_cast<char>(std::toupper(c)));
        }

        while (!normalized.empty() && normalized.back() == '=')
        {
            normalized.pop_back();
        }

        return normalized;
    }

    /**
     * Calculate the raw TOTP value.
     *
     * Accepts padded and unpadded Base32 keys as well as lower case keys.
     * Throws std::invalid_argument when the key cannot be decoded.
     */
    inline uint32_t generateRawToken(const std::string &t_secret, int t_interval = 30)
    {
        if (t_interval <= 0)
        {
            throw std::invalid_argument("time interval must be positive");
        }

        const std::string normalized = normalizeSecret(t_secret);
        if (normalized.empty())
        {
            throw std::invalid_argument("key must not be empty");
        }

        const CppTotp::Bytes::ByteString key = CppTotp::Bytes::fromUnpaddedBase32(normalized);
        if (key.empty())
        {
            throw std::invalid_argument("key must not be empty");
        }

        return CppTotp::totp(key, static_cast<uint64_t>(std::time(nullptr)), 0,
                             static_cast<uint64_t>(t_interval), 6);
    }

    /**
     * Calculate the zero-padded six digit TOTP string, e.g. "042766".
     */
    inline std::string generateToken(const std::string &t_secret, int t_interval = 30)
    {
        const uint32_t token = generateRawToken(t_secret, t_interval);

        char digits[8];
        std::snprintf(digits, sizeof(digits), "%06u", static_cast<unsigned int>(token));

        return std::string(digits);
    }
}

#endif // TFA_AUTH_H__
