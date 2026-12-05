#include "app/config/MainInfoPack.h"
#include "app/config/ServerConfig.h"
#include "net/crypto/SecureRandom.h"
#include "net/crypto/monocypher.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace MainInfoPack {

namespace {

constexpr char kMagic[8] = { 'M', 'U', 'L', 'M', 'I', '0', '1', '\0' };
constexpr std::size_t kAdSize = 12;
constexpr std::size_t kNonceSize = 24;
constexpr std::size_t kMacSize = 16;
constexpr std::size_t kTotalFileSize = kAdSize + kNonceSize + kMacSize + sizeof(Payload);

template <std::size_t N>
void CopyField(char (&dst)[N], const char* src)
{
    std::memset(dst, 0, N);
    if (!src) return;
    const std::size_t len = std::strlen(src);
    const std::size_t copyLen = len < (N - 1) ? len : (N - 1);
    std::memcpy(dst, src, copyLen);
}

template <std::size_t N>
bool HasNulTerminator(const char (&buf)[N])
{
    return std::memchr(buf, '\0', N) != nullptr;
}

bool IsHexDigit(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

void WriteLe32(std::uint8_t out[4], std::uint32_t v)
{
    out[0] = static_cast<std::uint8_t>(v & 0xFFu);
    out[1] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
    out[2] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
    out[3] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
}

std::uint32_t ReadLe32(const std::uint8_t in[4])
{
    return static_cast<std::uint32_t>(in[0]) |
           (static_cast<std::uint32_t>(in[1]) << 8) |
           (static_cast<std::uint32_t>(in[2]) << 16) |
           (static_cast<std::uint32_t>(in[3]) << 24);
}

void BuildAssociatedData(std::uint8_t outAd[kAdSize])
{
    std::memcpy(outAd, kMagic, 8);
    WriteLe32(outAd + 8, kFormatVersion);
}

// Key derivation keeps key material split/masked in code and domain-separated via BLAKE2b.
void DerivePackKey(std::uint8_t outKey[32])
{
    static const std::uint8_t kPartA[16] = {
        0x7D, 0x3A, 0x91, 0x4E, 0xC2, 0x19, 0x88, 0xF5,
        0x26, 0xB4, 0x0D, 0x67, 0xE3, 0x5C, 0xA9, 0x12
    };
    static const std::uint8_t kPartB[16] = {
        0xD4, 0x8F, 0x1B, 0x63, 0x0A, 0x97, 0x45, 0x2C,
        0x81, 0x5E, 0xF0, 0x39, 0x74, 0xC6, 0x18, 0xAB
    };
    static const char kDomain[] = "MuLinux.MainInfoPack.XChaCha20Poly1305.v1";

    std::uint8_t seed[32];
    for (int i = 0; i < 16; ++i) {
        seed[i]      = static_cast<std::uint8_t>(kPartA[i] ^ static_cast<std::uint8_t>(0x5A + i * 7));
        seed[16 + i] = static_cast<std::uint8_t>(kPartB[i] ^ static_cast<std::uint8_t>(0xA5 - i * 5));
    }
    crypto_blake2b_keyed(outKey, 32, seed, sizeof(seed),
                         reinterpret_cast<const std::uint8_t*>(kDomain), sizeof(kDomain) - 1);
    crypto_wipe(seed, sizeof(seed));
}

bool FileExists(const char* path)
{
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec);
}

Payload g_ActivePayload = MakeDefaults();
bool g_Initialized = false;

} // namespace

Payload MakeDefaults()
{
    Payload p = {};
    p.structVersion = kStructVersion;
    p.connectServerPort = ServerConfig::ConnectServerPort;
    p.gameServerPort = ServerConfig::GameServerPort;
    CopyField(p.connectServerIP, ServerConfig::ConnectServerIP);
    CopyField(p.gameServerIP, ServerConfig::GameServerIP);
    CopyField(p.customerName, ServerConfig::CustomerName);
    CopyField(p.serverSerial, ServerConfig::ServerSerial);
    CopyField(p.clientVersion, ServerConfig::ClientVersion);
    CopyField(p.serverPublicKey, ServerConfig::ServerPublicKey);
    CopyField(p.serverName, "MuServer");
    CopyField(p.windowTitle, "Mu Online");
    return p;
}

bool ValidatePayload(Payload& p, std::string* errorOut)
{
    auto fail = [&](const char* msg) {
        if (errorOut) *errorOut = msg;
        return false;
    };

    if (p.structVersion != kStructVersion) {
        return fail("Unsupported MainInfo struct version");
    }
    if (!HasNulTerminator(p.connectServerIP) || !HasNulTerminator(p.gameServerIP) ||
        !HasNulTerminator(p.customerName) || !HasNulTerminator(p.serverSerial) ||
        !HasNulTerminator(p.clientVersion) || !HasNulTerminator(p.serverPublicKey) ||
        !HasNulTerminator(p.serverName) || !HasNulTerminator(p.windowTitle)) {
        return fail("Unterminated string field in MainInfo payload");
    }
    if (p.connectServerPort != 0) {
        if (p.connectServerIP[0] == '\0') return fail("ConnectServerPort != 0 requires ConnectServerIP");
    } else {
        if (p.gameServerIP[0] == '\0' || p.gameServerPort == 0) {
            return fail("Direct mode requires non-empty GameServerIP and GameServerPort != 0");
        }
    }
    if (p.serverSerial[0] == '\0' || p.clientVersion[0] == '\0') {
        return fail("ServerSerial and ClientVersion must not be empty");
    }

    const std::size_t keyLen = std::strlen(p.serverPublicKey);
    if (keyLen != 0) {
        if (keyLen != 64) return fail("ServerPublicKey must be empty or 64 hex digits");
        for (std::size_t i = 0; i < 64; ++i) {
            if (!IsHexDigit(p.serverPublicKey[i])) {
                return fail("ServerPublicKey contains non-hex characters");
            }
        }
    }
    if (p.serverName[0] == '\0') CopyField(p.serverName, "MuServer");
    if (p.windowTitle[0] == '\0') CopyField(p.windowTitle, "Mu Online");
    return true;
}

bool EncodeBuffer(const Payload& payload, std::vector<std::uint8_t>& outBytes, std::string* errorOut)
{
    Payload clean = payload;
    clean.structVersion = kStructVersion;
    std::memset(clean.reserved, 0, sizeof(clean.reserved));
    if (!ValidatePayload(clean, errorOut)) {
        return false;
    }

    outBytes.resize(kTotalFileSize);
    std::uint8_t* ad = outBytes.data();
    std::uint8_t* nonce = ad + kAdSize;
    std::uint8_t* mac = nonce + kNonceSize;
    std::uint8_t* cipher = mac + kMacSize;

    BuildAssociatedData(ad);
    if (!SecureRandomBytes(nonce, kNonceSize)) {
        if (errorOut) *errorOut = "OS CSPRNG failed while generating nonce";
        outBytes.clear();
        return false;
    }

    std::uint8_t key[32];
    DerivePackKey(key);
    crypto_aead_lock(cipher, mac, key, nonce, ad, kAdSize,
                     reinterpret_cast<const std::uint8_t*>(&clean), sizeof(clean));
    crypto_wipe(key, sizeof(key));
    crypto_wipe(&clean, sizeof(clean));
    return true;
}

bool DecodeBuffer(const std::uint8_t* bytes, std::size_t size, Payload& outPayload, std::string* errorOut)
{
    auto fail = [&](const char* msg) {
        if (errorOut) *errorOut = msg;
        return false;
    };

    if (!bytes || size != kTotalFileSize) {
        return fail("Invalid MainInfo.dat file size");
    }
    if (std::memcmp(bytes, kMagic, 8) != 0) {
        return fail("Invalid MainInfo.dat header magic");
    }
    if (ReadLe32(bytes + 8) != kFormatVersion) {
        return fail("Unsupported MainInfo.dat container version");
    }

    const std::uint8_t* ad = bytes;
    const std::uint8_t* nonce = ad + kAdSize;
    const std::uint8_t* mac = nonce + kNonceSize;
    const std::uint8_t* cipher = mac + kMacSize;

    Payload plain = {};
    std::uint8_t key[32];
    DerivePackKey(key);
    const int auth = crypto_aead_unlock(reinterpret_cast<std::uint8_t*>(&plain), mac,
                                        key, nonce, ad, kAdSize, cipher, sizeof(plain));
    crypto_wipe(key, sizeof(key));
    if (auth != 0) {
        crypto_wipe(&plain, sizeof(plain));
        return fail("MainInfo.dat failed integrity/authentication check (corrupted or tampered)");
    }

    if (!ValidatePayload(plain, errorOut)) {
        crypto_wipe(&plain, sizeof(plain));
        return false;
    }

    outPayload = plain;
    crypto_wipe(&plain, sizeof(plain));
    return true;
}

bool EncodeFile(const char* path, const Payload& payload, std::string* errorOut)
{
    if (!path || !*path) {
        if (errorOut) *errorOut = "Empty output path";
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!EncodeBuffer(payload, bytes, errorOut)) {
        return false;
    }

    const std::filesystem::path target(path);
    std::error_code ec;
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }

    std::filesystem::path temp = target;
    temp += ".tmp";

    std::FILE* f = std::fopen(temp.string().c_str(), "wb");
    if (!f) {
        if (errorOut) *errorOut = "Could not open output file for writing";
        return false;
    }
    const bool wrote = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    const bool closed = std::fclose(f) == 0;
    if (!wrote || !closed) {
        std::filesystem::remove(temp, ec);
        if (errorOut) *errorOut = "Failed writing MainInfo.dat bytes";
        return false;
    }

    std::filesystem::rename(temp, target, ec);
    if (ec) {
        std::filesystem::remove(target, ec);
        ec.clear();
        std::filesystem::rename(temp, target, ec);
        if (ec) {
            std::filesystem::remove(temp, ec);
            if (errorOut) *errorOut = "Failed replacing target MainInfo.dat";
            return false;
        }
    }
    return true;
}

bool DecodeFile(const char* path, Payload& outPayload, std::string* errorOut)
{
    if (!path || !*path) {
        if (errorOut) *errorOut = "Empty input path";
        return false;
    }
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        if (errorOut) *errorOut = "Could not open MainInfo.dat";
        return false;
    }

    std::uint8_t buf[kTotalFileSize + 1];
    const std::size_t got = std::fread(buf, 1, sizeof(buf), f);
    std::fclose(f);

    if (got != kTotalFileSize) {
        if (errorOut) *errorOut = "Unexpected MainInfo.dat file size";
        return false;
    }
    return DecodeBuffer(buf, got, outPayload, errorOut);
}

LoadStatus Initialize(std::string* sourceOrError)
{
    const char* candidates[2] = { "Data/MainInfo.dat", "MainInfo.dat" };
    for (const char* candidate : candidates) {
        if (!FileExists(candidate)) continue;
        Payload loaded = {};
        std::string err;
        if (!DecodeFile(candidate, loaded, &err)) {
            g_ActivePayload = MakeDefaults();
            g_Initialized = true;
            if (sourceOrError) *sourceOrError = std::string(candidate) + ": " + err;
            return LoadStatus::Invalid;
        }
        g_ActivePayload = loaded;
        g_Initialized = true;
        if (sourceOrError) *sourceOrError = candidate;
        return LoadStatus::LoadedFile;
    }

    g_ActivePayload = MakeDefaults();
    g_Initialized = true;
    if (sourceOrError) *sourceOrError = "ServerConfig.h (compiled defaults)";
    return LoadStatus::FallbackDefaults;
}

const Payload& Get()
{
    if (!g_Initialized) {
        g_ActivePayload = MakeDefaults();
        g_Initialized = true;
    }
    return g_ActivePayload;
}

} // namespace MainInfoPack
