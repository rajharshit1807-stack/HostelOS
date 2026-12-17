#ifndef PASSWORD_HASHER_H
#define PASSWORD_HASHER_H

#include <cstdint>
#include <string>

// Cryptographic password hashing and session token utilities powered by OpenSSL 3 libcrypto.
// Implements Argon2id (EVP_KDF) with 16-byte CSPRNG salts, >= 19 MiB memory cost,
// t=3 iterations, p=1 lane, 32-byte derived hash, PHC string encoding, and constant-time comparison.
class PasswordHasher {
public:
    static const std::uint32_t ARGON2_VERSION = 19;
    static const std::uint32_t DEFAULT_MEMORY_KIB = 19456; // 19 MiB (19 * 1024 KiB)
    static const std::uint32_t DEFAULT_ITERATIONS = 3;
    static const std::uint32_t DEFAULT_PARALLELISM = 1;
    static const std::size_t SALT_BYTES = 16;
    static const std::size_t HASH_BYTES = 32;

    // Validation bounds enforced when verifying stored PHC hashes
    static const std::uint32_t MIN_MEMORY_KIB = 19456;
    static const std::uint32_t MAX_MEMORY_KIB = 262144; // 256 MiB ceiling
    static const std::uint32_t MIN_ITERATIONS = 3;
    static const std::uint32_t MAX_ITERATIONS = 20;
    static const std::uint32_t MIN_PARALLELISM = 1;
    static const std::uint32_t MAX_PARALLELISM = 8;

    static bool validatePasswordPolicy(const std::string& password, std::string& errorMessage);

    static bool hashPassword(const std::string& password,
                             std::string& outPhcHash,
                             std::string& errorMessage);

    static bool isValidStoredHashFormat(const std::string& phcHash);

    static bool verifyPassword(const std::string& password,
                               const std::string& storedPhcHash,
                               bool& outMatch,
                               std::string& errorMessage);

    // Generates a 256-bit cryptographically secure random hex token (64 hex chars)
    static bool generateSessionToken(std::string& outToken, std::string& errorMessage);
};

#endif
