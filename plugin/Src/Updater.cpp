// Offline test-channel verifier retained from HITMAN Co-op.
// No network or install operations are performed by this module.
#include "Updater.h"
#include <Windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstring>
#include "UpdateKey.h"
#pragma comment(lib, "bcrypt.lib")

namespace {
std::string FromBase64(const std::string& p_Text) {
    static constexpr char c_Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s_Out;
    uint32_t s_Bits = 0;
    int s_Count = 0;

    for (const char c : p_Text) {
        const char* s_At = c ? std::strchr(c_Alphabet, c) : nullptr;

        if (!s_At)
            continue; // padding, line ends

        s_Bits = (s_Bits << 6) | static_cast<uint32_t>(s_At - c_Alphabet);
        s_Count += 6;

        if (s_Count >= 8) {
            s_Count -= 8;
            s_Out += static_cast<char>((s_Bits >> s_Count) & 0xFF);
        }
    }

    return s_Out;
}
}

bool Updater::VerifySignature(const std::string& p_Text, const std::string& p_SignatureBase64) {
    const std::string s_Signature = FromBase64(p_SignatureBase64);

    if (s_Signature.size() != 64)
        return false;

    BCRYPT_ALG_HANDLE s_Sha = nullptr, s_Ecdsa = nullptr;
    BCRYPT_KEY_HANDLE s_Key = nullptr;
    UCHAR s_Hash[32] {};
    bool s_Ok = false;

    if (BCryptOpenAlgorithmProvider(&s_Sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptHash(s_Sha, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(p_Text.data())), static_cast<ULONG>(p_Text.size()), s_Hash, sizeof(s_Hash)) == 0 &&
        BCryptOpenAlgorithmProvider(&s_Ecdsa, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptImportKeyPair(s_Ecdsa, nullptr, BCRYPT_ECCPUBLIC_BLOB, &s_Key, const_cast<PUCHAR>(c_UpdateKey), sizeof(c_UpdateKey), 0) == 0)
        s_Ok = BCryptVerifySignature(s_Key, nullptr, s_Hash, sizeof(s_Hash), reinterpret_cast<PUCHAR>(const_cast<char*>(s_Signature.data())),
                   static_cast<ULONG>(s_Signature.size()), 0) == 0;

    if (s_Key)
        BCryptDestroyKey(s_Key);
    if (s_Ecdsa)
        BCryptCloseAlgorithmProvider(s_Ecdsa, 0);
    if (s_Sha)
        BCryptCloseAlgorithmProvider(s_Sha, 0);

    return s_Ok;
}
