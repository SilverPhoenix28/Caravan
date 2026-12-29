// Linux: advapi32 registry and CryptoAPI, and bcrypt.
//
// Registry: the client's own keys (HKLM/HKCU\Software\Gravity...) live in the
// port's store (compat/registry/PortRegistry.h), as on Windows. Other keys do
// not exist.
//
// Crypto: only what the client uses to decrypt GRF data (PakCrypto.cpp,
// Utility/AES.cpp), on compat/crypto. Port/tests/CryptoTest.cpp proves those
// give the Windows results.
#include <cstring>
#include <memory>

#include "Win32Internal.h"
#include "bcrypt.h"
#include "compat/crypto/PortCrypto.h"
#include "compat/registry/PortRegistry.h"
#include "platform/Log.h"
#include "wincrypt.h"

namespace crypto = port::crypto;
namespace registry = port::registry;
using namespace port::win32;

namespace {

registry::Handle ToHandle(HKEY key) {
  return reinterpret_cast<registry::Handle>(key);
}

// CryptoAPI objects (handles are pointers to these).
struct CryptHash {
  crypto::Md5 md5;
};
struct CryptKey {
  std::unique_ptr<crypto::Rc4> rc4;
};

// BCrypt objects.
constexpr std::uint32_t kAlgorithmMagic = 0x41455341;  // "AESA"
constexpr std::uint32_t kKeyMagic = 0x4145534B;        // "AESK"
struct BcryptAlgorithm {
  std::uint32_t magic = kAlgorithmMagic;
  crypto::AesMode mode = crypto::AesMode::Cbc;  // BCrypt's default chaining mode
};
struct BcryptKey {
  std::uint32_t magic = kKeyMagic;
  crypto::Aes aes;
  crypto::AesMode mode = crypto::AesMode::Cbc;
};

constexpr NTSTATUS kStatusInvalidHandle = static_cast<NTSTATUS>(0xC0000008);
constexpr NTSTATUS kStatusNotSupported = static_cast<NTSTATUS>(0xC00000BB);
constexpr NTSTATUS kStatusNotFound = static_cast<NTSTATUS>(0xC0000225);

bool ChainingMode(PUCHAR input, ULONG size, crypto::AesMode* mode) {
  const std::wstring name(reinterpret_cast<const wchar_t*>(input), size / sizeof(wchar_t));
  const std::wstring value = name.substr(0, name.find(L'\0'));
  if (value == BCRYPT_CHAIN_MODE_ECB) {
    *mode = crypto::AesMode::Ecb;
  } else if (value == BCRYPT_CHAIN_MODE_CBC) {
    *mode = crypto::AesMode::Cbc;
  } else if (value == BCRYPT_CHAIN_MODE_CFB) {
    *mode = crypto::AesMode::Cfb8;
  } else {
    return false;
  }
  return true;
}

}  // namespace

extern "C" {

// --- registry -----------------------------------------------------------------------------

LSTATUS RegOpenKeyExA(HKEY key, LPCSTR subKey, DWORD, DWORD, PHKEY result) {
  if (result == nullptr) {
    return registry::kInvalidParameter;
  }
  *result = nullptr;
  if (!registry::IsPortHandle(ToHandle(key)) && !registry::Handles(ToHandle(key), subKey)) {
    return registry::kFileNotFound;
  }
  registry::Handle handle = 0;
  const long status = registry::Open(ToHandle(key), subKey, &handle);
  if (status == registry::kSuccess) {
    *result = reinterpret_cast<HKEY>(handle);
  }
  return status;
}

LSTATUS RegCreateKeyExA(HKEY key, LPCSTR subKey, DWORD, LPSTR, DWORD options, DWORD access, LPSECURITY_ATTRIBUTES, PHKEY result,
                        LPDWORD disposition) {
  const LSTATUS status = RegOpenKeyExA(key, subKey, options, access, result);
  if (status == registry::kSuccess && disposition != nullptr) {
    *disposition = 2;  // REG_OPENED_EXISTING_KEY
  }
  if (status == registry::kFileNotFound) {
    PORT_LOG_DEBUG("RegCreateKeyExA(%s): outside the client's keys, not created", subKey != nullptr ? subKey : "");
    return registry::kFileNotFound;
  }
  return status;
}

LSTATUS RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD, LPDWORD type, LPBYTE data, LPDWORD size) {
  if (!registry::IsPortHandle(ToHandle(key))) {
    return registry::kInvalidHandle;
  }
  std::uint32_t valueType = 0;
  std::uint32_t valueSize = size != nullptr ? *size : 0;
  const long status = registry::QueryValue(ToHandle(key), name, &valueType, data, size != nullptr ? &valueSize : nullptr);
  if (type != nullptr && (status == registry::kSuccess || status == registry::kMoreData)) {
    *type = valueType;
  }
  if (size != nullptr) {
    *size = valueSize;
  }
  return status;
}

LSTATUS RegSetValueExA(HKEY key, LPCSTR name, DWORD, DWORD type, const BYTE* data, DWORD size) {
  if (!registry::IsPortHandle(ToHandle(key))) {
    return registry::kInvalidHandle;
  }
  return registry::SetValue(ToHandle(key), name, type, data, size);
}

LSTATUS RegCloseKey(HKEY key) {
  if (!registry::IsPortHandle(ToHandle(key))) {
    // The predefined roots (HKEY_LOCAL_MACHINE, ...) close successfully.
    return registry::kSuccess;
  }
  return registry::Close(ToHandle(key));
}

// --- CryptoAPI ----------------------------------------------------------------------------

BOOL CryptAcquireContextA(HCRYPTPROV* provider, LPCSTR, LPCSTR, DWORD type, DWORD) {
  if (provider == nullptr || type != PROV_RSA_FULL) {
    SetLastError(0x80090017);  // NTE_PROV_TYPE_NOT_DEF
    return FALSE;
  }
  *provider = 1;
  return TRUE;
}

BOOL CryptAcquireContextW(HCRYPTPROV* provider, LPCWSTR, LPCWSTR, DWORD type, DWORD flags) {
  return CryptAcquireContextA(provider, nullptr, nullptr, type, flags);
}

BOOL CryptReleaseContext(HCRYPTPROV, DWORD) {
  return TRUE;
}

BOOL CryptCreateHash(HCRYPTPROV, ALG_ID algorithm, HCRYPTKEY, DWORD, HCRYPTHASH* hash) {
  if (hash == nullptr || algorithm != CALG_MD5) {
    SetLastError(0x80090008);  // NTE_BAD_ALGID
    return FALSE;
  }
  *hash = reinterpret_cast<HCRYPTHASH>(new CryptHash);
  return TRUE;
}

BOOL CryptHashData(HCRYPTHASH hash, const BYTE* data, DWORD length, DWORD) {
  if (hash == 0) {
    SetLastError(kErrorInvalidHandle);
    return FALSE;
  }
  reinterpret_cast<CryptHash*>(hash)->md5.Update(data, length);
  return TRUE;
}

BOOL CryptDestroyHash(HCRYPTHASH hash) {
  delete reinterpret_cast<CryptHash*>(hash);
  return TRUE;
}

BOOL CryptDeriveKey(HCRYPTPROV, ALG_ID algorithm, HCRYPTHASH baseData, DWORD flags, HCRYPTKEY* key) {
  if (key == nullptr || baseData == 0 || algorithm != CALG_RC4) {
    SetLastError(0x80090008);  // NTE_BAD_ALGID
    return FALSE;
  }
  // The key length is in the upper 16 bits of `flags` (bits); 0 means the
  // default provider's default, 128 bits: the whole MD5 digest, no salt.
  const DWORD bits = flags >> 16;
  if (bits != 0 && bits != 128) {
    PORT_TODO("CryptDeriveKey with a key length other than 128 bits");
  }
  CryptHash copy = *reinterpret_cast<CryptHash*>(baseData);
  const auto digest = copy.md5.Final();
  auto* result = new CryptKey;
  result->rc4 = std::make_unique<crypto::Rc4>(std::span<const std::uint8_t>(digest.data(), 16));
  *key = reinterpret_cast<HCRYPTKEY>(result);
  return TRUE;
}

BOOL CryptImportKey(HCRYPTPROV, const BYTE*, DWORD, HCRYPTKEY, DWORD, HCRYPTKEY*) {
  PORT_TODO("CryptImportKey");
  SetLastError(kErrorNotSupported);
  return FALSE;
}

BOOL CryptDecrypt(HCRYPTKEY key, HCRYPTHASH, BOOL, DWORD, BYTE* data, DWORD* length) {
  if (key == 0 || length == nullptr) {
    SetLastError(kErrorInvalidParameter);
    return FALSE;
  }
  reinterpret_cast<CryptKey*>(key)->rc4->Apply(data, *length);
  return TRUE;
}

BOOL CryptDestroyKey(HCRYPTKEY key) {
  delete reinterpret_cast<CryptKey*>(key);
  return TRUE;
}

BOOL CryptVerifySignatureW(HCRYPTHASH, const BYTE*, DWORD, HCRYPTKEY, LPCWSTR, DWORD) {
  PORT_TODO("CryptVerifySignatureW");
  SetLastError(kErrorNotSupported);
  return FALSE;
}

// --- bcrypt -----------------------------------------------------------------------------------

NTSTATUS BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE* algorithm, LPCWSTR id, LPCWSTR, ULONG) {
  if (algorithm == nullptr || id == nullptr || std::wcscmp(id, BCRYPT_AES_ALGORITHM) != 0) {
    return kStatusNotFound;
  }
  *algorithm = new BcryptAlgorithm;
  return 0;
}

NTSTATUS BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE algorithm, ULONG) {
  auto* object = static_cast<BcryptAlgorithm*>(algorithm);
  if (object == nullptr || object->magic != kAlgorithmMagic) {
    return kStatusInvalidHandle;
  }
  object->magic = 0;
  delete object;
  return 0;
}

NTSTATUS BCryptGetProperty(BCRYPT_HANDLE object, LPCWSTR property, PUCHAR output, ULONG size, ULONG* result, ULONG) {
  if (object == nullptr || property == nullptr || result == nullptr) {
    return crypto::kStatusInvalidParameter;
  }
  if (std::wcscmp(property, BCRYPT_OBJECT_LENGTH) == 0) {
    // The caller allocates this much for the key object; the port keeps its
    // own, so any size works.
    const ULONG length = 16;
    *result = sizeof(length);
    if (output == nullptr || size < sizeof(length)) {
      return output == nullptr ? 0 : crypto::kStatusBufferTooSmall;
    }
    std::memcpy(output, &length, sizeof(length));
    return 0;
  }
  return kStatusNotSupported;
}

NTSTATUS BCryptSetProperty(BCRYPT_HANDLE object, LPCWSTR property, PUCHAR input, ULONG size, ULONG) {
  if (object == nullptr || property == nullptr || std::wcscmp(property, BCRYPT_CHAINING_MODE) != 0) {
    return kStatusNotSupported;
  }
  crypto::AesMode mode;
  if (!ChainingMode(input, size, &mode)) {
    return kStatusNotSupported;
  }
  // Works on an algorithm (default for later keys) or on a key.
  const std::uint32_t magic = *static_cast<const std::uint32_t*>(object);
  if (magic == kAlgorithmMagic) {
    static_cast<BcryptAlgorithm*>(object)->mode = mode;
  } else if (magic == kKeyMagic) {
    static_cast<BcryptKey*>(object)->mode = mode;
  } else {
    return kStatusInvalidHandle;
  }
  return 0;
}

NTSTATUS BCryptGenerateSymmetricKey(BCRYPT_ALG_HANDLE algorithm, BCRYPT_KEY_HANDLE* key, PUCHAR, ULONG, PUCHAR secret, ULONG secretSize,
                                    ULONG) {
  auto* owner = static_cast<BcryptAlgorithm*>(algorithm);
  if (owner == nullptr || owner->magic != kAlgorithmMagic || key == nullptr) {
    return kStatusInvalidHandle;
  }
  auto object = std::make_unique<BcryptKey>();
  if (!object->aes.SetKey(std::span<const std::uint8_t>(secret, secretSize))) {
    return crypto::kStatusInvalidParameter;
  }
  object->mode = owner->mode;
  *key = object.release();
  return 0;
}

NTSTATUS BCryptDecrypt(BCRYPT_KEY_HANDLE key, PUCHAR input, ULONG inputSize, void* paddingInfo, PUCHAR iv, ULONG ivSize, PUCHAR output,
                       ULONG outputSize, ULONG* result, ULONG flags) {
  auto* object = static_cast<BcryptKey*>(key);
  if (object == nullptr || object->magic != kKeyMagic) {
    return kStatusInvalidHandle;
  }
  if (paddingInfo != nullptr) {
    return kStatusNotSupported;
  }
  std::uint32_t size = 0;
  const NTSTATUS status = crypto::AesDecrypt(object->aes, object->mode, input, inputSize, std::span<std::uint8_t>(iv, iv != nullptr ? ivSize : 0),
                                             (flags & BCRYPT_BLOCK_PADDING) != 0, output, outputSize, &size);
  if (result != nullptr) {
    *result = size;
  }
  return status;
}

// AES::Encrypt, AES::DeriveKey and RC4 (Utility/AES.cpp) are in the binary but
// nothing calls them: the client only decrypts. They fail cleanly instead of
// carrying untested ciphers; the RC4 and SHA-256 providers are kStatusNotFound.
NTSTATUS BCryptEncrypt(BCRYPT_KEY_HANDLE, PUCHAR, ULONG, void*, PUCHAR, ULONG, PUCHAR, ULONG, ULONG*, ULONG) {
  return kStatusNotSupported;
}

NTSTATUS BCryptDeriveKeyPBKDF2(BCRYPT_ALG_HANDLE, PUCHAR, ULONG, PUCHAR, ULONG, ULONGLONG, PUCHAR, ULONG, ULONG) {
  return kStatusNotSupported;
}

NTSTATUS BCryptDestroyKey(BCRYPT_KEY_HANDLE key) {
  auto* object = static_cast<BcryptKey*>(key);
  if (object == nullptr || object->magic != kKeyMagic) {
    return kStatusInvalidHandle;
  }
  object->magic = 0;
  delete object;
  return 0;
}

}  // extern "C"
