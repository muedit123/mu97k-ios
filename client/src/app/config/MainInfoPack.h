#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace MainInfoPack {

constexpr std::uint32_t kFormatVersion = 1;
constexpr std::uint32_t kStructVersion = 1;

struct Payload {
    std::uint32_t structVersion;     // kStructVersion
    std::uint16_t connectServerPort; // 0 = direct connect to GameServer
    std::uint16_t gameServerPort;
    char connectServerIP[128];
    char gameServerIP[128];
    char customerName[32];
    char serverSerial[32];
    char clientVersion[16];
    char serverPublicKey[68];        // 64 hex chars or "" for first-use pin
    char serverName[24];             // Direct-connect ServerList name
    char windowTitle[64];            // Window title before entering world
    std::uint8_t reserved[64];
};

static_assert(sizeof(Payload) == 564, "MainInfoPack::Payload must remain 564 bytes");

enum class LoadStatus {
    LoadedFile,
    FallbackDefaults,
    Invalid
};

/** Build a Payload pre-populated with compile-time ServerConfig.h defaults. */
Payload MakeDefaults();

/** Validate and normalize NUL-termination of Payload fields. */
bool ValidatePayload(Payload& payload, std::string* errorOut = nullptr);

/** Encrypt and authenticate a Payload into binary container bytes (XChaCha20-Poly1305). */
bool EncodeBuffer(const Payload& payload, std::vector<std::uint8_t>& outBytes, std::string* errorOut = nullptr);

/** Decrypt, authenticate, and validate a Payload from binary container bytes. */
bool DecodeBuffer(const std::uint8_t* bytes, std::size_t size, Payload& outPayload, std::string* errorOut = nullptr);

/** Write an encrypted MainInfo.dat file atomically (via .tmp rename when possible). */
bool EncodeFile(const char* path, const Payload& payload, std::string* errorOut = nullptr);

/** Read and verify an encrypted MainInfo.dat file. */
bool DecodeFile(const char* path, Payload& outPayload, std::string* errorOut = nullptr);

/** Initialize global runtime config from Data/MainInfo.dat (or MainInfo.dat, else ServerConfig.h defaults). */
LoadStatus Initialize(std::string* sourceOrError = nullptr);

/** Read active runtime Payload (call Initialize() at startup; defaults otherwise). */
const Payload& Get();

} // namespace MainInfoPack
