#include "app/config/MainInfoPack.h"

#include <cassert>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

int main()
{
    MainInfoPack::Payload in = MainInfoPack::MakeDefaults();
    std::snprintf(in.connectServerIP, sizeof(in.connectServerIP), "%s", "play.example.org");
    in.connectServerPort = 44406;
    std::snprintf(in.gameServerIP, sizeof(in.gameServerIP), "%s", "gs.example.org");
    in.gameServerPort = 55902;
    std::snprintf(in.customerName, sizeof(in.customerName), "%s", "TestCust");
    std::snprintf(in.serverSerial, sizeof(in.serverSerial), "%s", "AbCdEfGh12345678");
    std::snprintf(in.clientVersion, sizeof(in.clientVersion), "%s", "0.97.40");
    std::snprintf(in.serverName, sizeof(in.serverName), "%s", "VIP-1");
    std::snprintf(in.windowTitle, sizeof(in.windowTitle), "%s", "MU Custom");

    std::vector<std::uint8_t> packed;
    std::string err;
    assert(MainInfoPack::EncodeBuffer(in, packed, &err));

    // Plaintext IP must not appear inside ciphertext container.
    const std::string raw(reinterpret_cast<const char*>(packed.data()), packed.size());
    assert(raw.find("play.example.org") == std::string::npos);
    assert(raw.find("AbCdEfGh12345678") == std::string::npos);

    MainInfoPack::Payload out = {};
    assert(MainInfoPack::DecodeBuffer(packed.data(), packed.size(), out, &err));
    assert(std::strcmp(out.connectServerIP, "play.example.org") == 0);
    assert(out.connectServerPort == 44406);
    assert(std::strcmp(out.gameServerIP, "gs.example.org") == 0);
    assert(out.gameServerPort == 55902);
    assert(std::strcmp(out.customerName, "TestCust") == 0);
    assert(std::strcmp(out.serverSerial, "AbCdEfGh12345678") == 0);
    assert(std::strcmp(out.clientVersion, "0.97.40") == 0);
    assert(std::strcmp(out.serverName, "VIP-1") == 0);
    assert(std::strcmp(out.windowTitle, "MU Custom") == 0);

    // Flipping any ciphertext byte must fail Poly1305 authentication.
    std::vector<std::uint8_t> tampered = packed;
    tampered[tampered.size() - 10] ^= 0x01;
    assert(!MainInfoPack::DecodeBuffer(tampered.data(), tampered.size(), out, &err));

    // Flipping header version AD must fail authentication.
    tampered = packed;
    tampered[8] ^= 0x01;
    assert(!MainInfoPack::DecodeBuffer(tampered.data(), tampered.size(), out, &err));

    // File roundtrip + invalid public key validation.
    const auto tmp = std::filesystem::temp_directory_path() / "mu_main_info_test.dat";
    assert(MainInfoPack::EncodeFile(tmp.string().c_str(), in, &err));
    out = {};
    assert(MainInfoPack::DecodeFile(tmp.string().c_str(), out, &err));
    assert(std::strcmp(out.connectServerIP, "play.example.org") == 0);
    std::filesystem::remove(tmp);

    MainInfoPack::Payload badKey = in;
    std::snprintf(badKey.serverPublicKey, sizeof(badKey.serverPublicKey), "%s", "1234");
    assert(!MainInfoPack::ValidatePayload(badKey, &err));

    std::cout << "main_info_pack_test passed\n";
    return 0;
}
