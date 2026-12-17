#include "security/PasswordHasher.h"

#include <cctype>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <vector>

namespace {

const char B64_ALPHABET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string encodePhcBase64NoPad(const unsigned char* data, std::size_t len) {
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (std::size_t i = 0; i < len; i += 3) {
        const unsigned int b0 = data[i];
        const bool has1 = (i + 1 < len);
        const bool has2 = (i + 2 < len);
        const unsigned int b1 = has1 ? data[i + 1] : 0;
        const unsigned int b2 = has2 ? data[i + 2] : 0;
        const unsigned int triple = (b0 << 16) | (b1 << 8) | b2;

        out.push_back(B64_ALPHABET[(triple >> 18) & 0x3F]);
        out.push_back(B64_ALPHABET[(triple >> 12) & 0x3F]);
        if (has1) out.push_back(B64_ALPHABET[(triple >> 6) & 0x3F]);
        if (has2) out.push_back(B64_ALPHABET[triple & 0x3F]);
    }
    return out;
}

int decodeBase64Char(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return (ch - 'a') + 26;
    if (ch >= '0' && ch <= '9') return (ch - '0') + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}

bool decodePhcBase64NoPad(const std::string& input, std::vector<unsigned char>& outBytes) {
    outBytes.clear();
    if (input.empty() || (input.size() % 4) == 1) {
        return false;
    }
    std::size_t i = 0;
    while (i + 4 <= input.size()) {
        int c0 = decodeBase64Char(input[i]);
        int c1 = decodeBase64Char(input[i + 1]);
        int c2 = decodeBase64Char(input[i + 2]);
        int c3 = decodeBase64Char(input[i + 3]);
        if (c0 < 0 || c1 < 0 || c2 < 0 || c3 < 0) return false;
        unsigned int triple = (static_cast<unsigned int>(c0) << 18) |
                              (static_cast<unsigned int>(c1) << 12) |
                              (static_cast<unsigned int>(c2) << 6) |
                              static_cast<unsigned int>(c3);
        outBytes.push_back(static_cast<unsigned char>((triple >> 16) & 0xFF));
        outBytes.push_back(static_cast<unsigned char>((triple >> 8) & 0xFF));
        outBytes.push_back(static_cast<unsigned char>(triple & 0xFF));
        i += 4;
    }
    const std::size_t rem = input.size() - i;
    if (rem == 2) {
        int c0 = decodeBase64Char(input[i]);
        int c1 = decodeBase64Char(input[i + 1]);
        if (c0 < 0 || c1 < 0) return false;
        outBytes.push_back(static_cast<unsigned char>(((c0 << 2) | (c1 >> 4)) & 0xFF));
    } else if (rem == 3) {
        int c0 = decodeBase64Char(input[i]);
        int c1 = decodeBase64Char(input[i + 1]);
        int c2 = decodeBase64Char(input[i + 2]);
        if (c0 < 0 || c1 < 0 || c2 < 0) return false;
        outBytes.push_back(static_cast<unsigned char>(((c0 << 2) | (c1 >> 4)) & 0xFF));
        outBytes.push_back(static_cast<unsigned char>((((c1 & 0x0F) << 4) | (c2 >> 2)) & 0xFF));
    }
    return true;
}

bool parseUInt32Strict(const std::string& text, std::uint32_t& outVal) {
    if (text.empty()) return false;
    unsigned long long val = 0;
    for (char ch : text) {
        unsigned char uch = static_cast<unsigned char>(ch);
        if (!std::isdigit(uch)) return false;
        val = val * 10 + (uch - '0');
        if (val > 4294967295ULL) return false;
    }
    outVal = static_cast<std::uint32_t>(val);
    return true;
}

bool deriveArgon2id(const std::string& password,
                    std::vector<unsigned char>& salt,
                    std::uint32_t version,
                    std::uint32_t memcostKiB,
                    std::uint32_t iterations,
                    std::uint32_t parallelism,
                    std::vector<unsigned char>& outDerived,
                    std::string& errorMessage) {
    outDerived.assign(PasswordHasher::HASH_BYTES, 0);

    EVP_KDF* kdf = EVP_KDF_fetch(nullptr, "ARGON2ID", nullptr);
    if (kdf == nullptr) {
        errorMessage = "OpenSSL ARGON2ID provider unavailable; refusing weak fallback.";
        return false;
    }
    EVP_KDF_CTX* ctx = EVP_KDF_CTX_new(kdf);
    EVP_KDF_free(kdf);
    if (ctx == nullptr) {
        errorMessage = "Failed to allocate OpenSSL ARGON2ID context.";
        return false;
    }

    std::uint32_t threads = parallelism;
    std::uint32_t lanes = parallelism;
    std::uint32_t mem = memcostKiB;
    std::uint32_t iter = iterations;
    std::uint32_t ver = version;
    std::vector<unsigned char> passCopy(password.begin(), password.end());

    OSSL_PARAM params[8];
    std::size_t pIdx = 0;
    params[pIdx++] = OSSL_PARAM_construct_octet_string(
        OSSL_KDF_PARAM_PASSWORD, passCopy.empty() ? nullptr : passCopy.data(), passCopy.size());
    params[pIdx++] = OSSL_PARAM_construct_octet_string(
        OSSL_KDF_PARAM_SALT, salt.data(), salt.size());
    params[pIdx++] = OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ITER, &iter);
    params[pIdx++] = OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_THREADS, &threads);
    params[pIdx++] = OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_LANES, &lanes);
    params[pIdx++] = OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &mem);
    params[pIdx++] = OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_VERSION, &ver);
    params[pIdx] = OSSL_PARAM_construct_end();

    const int rc = EVP_KDF_derive(ctx, outDerived.data(), outDerived.size(), params);
    EVP_KDF_CTX_free(ctx);

    if (!passCopy.empty()) {
        OPENSSL_cleanse(passCopy.data(), passCopy.size());
    }

    if (rc != 1) {
        OPENSSL_cleanse(outDerived.data(), outDerived.size());
        errorMessage = "OpenSSL ARGON2ID key derivation failed.";
        return false;
    }
    return true;
}

bool parsePhcHash(const std::string& phc,
                  std::uint32_t& outVersion,
                  std::uint32_t& outMemKiB,
                  std::uint32_t& outIter,
                  std::uint32_t& outParallelism,
                  std::vector<unsigned char>& outSalt,
                  std::vector<unsigned char>& outHash) {
    // Expected: $argon2id$v=19$m=...,t=...,p=...$<saltB64>$<hashB64>
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= phc.size()) {
        std::size_t pos = phc.find('$', start);
        if (pos == std::string::npos) {
            parts.push_back(phc.substr(start));
            break;
        }
        parts.push_back(phc.substr(start, pos - start));
        start = pos + 1;
    }
    if (parts.size() != 6 || !parts[0].empty() || parts[1] != "argon2id") {
        return false;
    }
    if (parts[2].compare(0, 2, "v=") != 0 || !parseUInt32Strict(parts[2].substr(2), outVersion)) {
        return false;
    }
    if (outVersion != PasswordHasher::ARGON2_VERSION) {
        return false;
    }

    // Parse m=...,t=...,p=...
    const std::string& pStr = parts[3];
    std::size_t c1 = pStr.find(',');
    std::size_t c2 = (c1 == std::string::npos) ? std::string::npos : pStr.find(',', c1 + 1);
    if (c1 == std::string::npos || c2 == std::string::npos || pStr.find(',', c2 + 1) != std::string::npos) {
        return false;
    }
    std::string mPart = pStr.substr(0, c1);
    std::string tPart = pStr.substr(c1 + 1, c2 - (c1 + 1));
    std::string lPart = pStr.substr(c2 + 1);
    if (mPart.compare(0, 2, "m=") != 0 || tPart.compare(0, 2, "t=") != 0 || lPart.compare(0, 2, "p=") != 0) {
        return false;
    }
    if (!parseUInt32Strict(mPart.substr(2), outMemKiB) ||
        !parseUInt32Strict(tPart.substr(2), outIter) ||
        !parseUInt32Strict(lPart.substr(2), outParallelism)) {
        return false;
    }
    if (outMemKiB < PasswordHasher::MIN_MEMORY_KIB || outMemKiB > PasswordHasher::MAX_MEMORY_KIB ||
        outIter < PasswordHasher::MIN_ITERATIONS || outIter > PasswordHasher::MAX_ITERATIONS ||
        outParallelism < PasswordHasher::MIN_PARALLELISM || outParallelism > PasswordHasher::MAX_PARALLELISM) {
        return false;
    }

    if (!decodePhcBase64NoPad(parts[4], outSalt) || outSalt.size() != PasswordHasher::SALT_BYTES) {
        return false;
    }
    if (!decodePhcBase64NoPad(parts[5], outHash) || outHash.size() != PasswordHasher::HASH_BYTES) {
        return false;
    }
    return true;
}

} // namespace

bool PasswordHasher::validatePasswordPolicy(const std::string& password, std::string& errorMessage) {
    errorMessage.clear();
    if (password.size() < 8) {
        errorMessage = "Password must be at least 8 characters long.";
        return false;
    }
    if (password.size() > 128) {
        errorMessage = "Password must not exceed 128 characters.";
        return false;
    }
    bool allWhitespace = true;
    for (unsigned char ch : password) {
        if (ch == '\0') {
            errorMessage = "Password cannot contain NUL bytes.";
            return false;
        }
        if (!std::isspace(ch)) {
            allWhitespace = false;
        }
    }
    if (allWhitespace) {
        errorMessage = "Password cannot be purely whitespace.";
        return false;
    }
    return true;
}

bool PasswordHasher::hashPassword(const std::string& password,
                                  std::string& outPhcHash,
                                  std::string& errorMessage) {
    outPhcHash.clear();
    errorMessage.clear();
    if (!validatePasswordPolicy(password, errorMessage)) {
        return false;
    }

    std::vector<unsigned char> salt(SALT_BYTES, 0);
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1) {
        errorMessage = "Cryptographically secure salt generation (RAND_bytes) failed.";
        return false;
    }

    std::vector<unsigned char> derived;
    if (!deriveArgon2id(password, salt, ARGON2_VERSION, DEFAULT_MEMORY_KIB,
                        DEFAULT_ITERATIONS, DEFAULT_PARALLELISM, derived, errorMessage)) {
        OPENSSL_cleanse(salt.data(), salt.size());
        return false;
    }

    outPhcHash = "$argon2id$v=" + std::to_string(ARGON2_VERSION) +
                 "$m=" + std::to_string(DEFAULT_MEMORY_KIB) +
                 ",t=" + std::to_string(DEFAULT_ITERATIONS) +
                 ",p=" + std::to_string(DEFAULT_PARALLELISM) +
                 "$" + encodePhcBase64NoPad(salt.data(), salt.size()) +
                 "$" + encodePhcBase64NoPad(derived.data(), derived.size());

    OPENSSL_cleanse(salt.data(), salt.size());
    OPENSSL_cleanse(derived.data(), derived.size());
    return true;
}

bool PasswordHasher::isValidStoredHashFormat(const std::string& phcHash) {
    std::uint32_t ver = 0, mem = 0, iter = 0, par = 0;
    std::vector<unsigned char> salt, hash;
    const bool ok = parsePhcHash(phcHash, ver, mem, iter, par, salt, hash);
    if (!salt.empty()) OPENSSL_cleanse(salt.data(), salt.size());
    if (!hash.empty()) OPENSSL_cleanse(hash.data(), hash.size());
    return ok;
}

bool PasswordHasher::verifyPassword(const std::string& password,
                                    const std::string& storedPhcHash,
                                    bool& outMatch,
                                    std::string& errorMessage) {
    outMatch = false;
    errorMessage.clear();
    if (password.empty() || password.size() > 128) {
        return true; // Invalid password length yields mismatch cleanly without exposing stored params
    }

    std::uint32_t ver = 0, mem = 0, iter = 0, par = 0;
    std::vector<unsigned char> salt, expectedHash;
    if (!parsePhcHash(storedPhcHash, ver, mem, iter, par, salt, expectedHash)) {
        errorMessage = "Stored password hash failed parameter or PHC format validation.";
        return false;
    }

    std::vector<unsigned char> derived;
    const bool ok = deriveArgon2id(password, salt, ver, mem, iter, par, derived, errorMessage);
    if (ok) {
        outMatch = (CRYPTO_memcmp(derived.data(), expectedHash.data(), HASH_BYTES) == 0);
        OPENSSL_cleanse(derived.data(), derived.size());
    }
    OPENSSL_cleanse(salt.data(), salt.size());
    OPENSSL_cleanse(expectedHash.data(), expectedHash.size());
    return ok;
}

bool PasswordHasher::generateSessionToken(std::string& outToken, std::string& errorMessage) {
    outToken.clear();
    errorMessage.clear();
    unsigned char raw[32];
    if (RAND_bytes(raw, static_cast<int>(sizeof(raw))) != 1) {
        errorMessage = "Failed to generate cryptographically secure session token.";
        return false;
    }
    static const char HEX[] = "0123456789abcdef";
    outToken.reserve(64);
    for (unsigned char b : raw) {
        outToken.push_back(HEX[(b >> 4) & 0x0F]);
        outToken.push_back(HEX[b & 0x0F]);
    }
    OPENSSL_cleanse(raw, sizeof(raw));
    return true;
}
