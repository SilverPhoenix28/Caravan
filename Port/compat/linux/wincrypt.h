// Linux stand-in for <wincrypt.h>: the CryptoAPI calls used by
// Archive/PakCrypto.cpp (GRF entry decryption) and the signature verifier.
// Implemented in Port/compat on a portable crypto library (phase 3).
#pragma once

#include "windows.h"

typedef ULONG_PTR HCRYPTPROV;
typedef ULONG_PTR HCRYPTKEY;
typedef ULONG_PTR HCRYPTHASH;
typedef UINT ALG_ID;

extern "C" {
BOOL CryptAcquireContextA(HCRYPTPROV* provider, LPCSTR container, LPCSTR providerName, DWORD type, DWORD flags);
BOOL CryptAcquireContextW(HCRYPTPROV* provider, LPCWSTR container, LPCWSTR providerName, DWORD type, DWORD flags);
BOOL CryptReleaseContext(HCRYPTPROV provider, DWORD flags);
BOOL CryptCreateHash(HCRYPTPROV provider, ALG_ID algorithm, HCRYPTKEY key, DWORD flags, HCRYPTHASH* hash);
BOOL CryptHashData(HCRYPTHASH hash, const BYTE* data, DWORD length, DWORD flags);
BOOL CryptDestroyHash(HCRYPTHASH hash);
BOOL CryptDeriveKey(HCRYPTPROV provider, ALG_ID algorithm, HCRYPTHASH baseData, DWORD flags, HCRYPTKEY* key);
BOOL CryptImportKey(HCRYPTPROV provider, const BYTE* data, DWORD length, HCRYPTKEY publicKey, DWORD flags, HCRYPTKEY* key);
BOOL CryptDecrypt(HCRYPTKEY key, HCRYPTHASH hash, BOOL final, DWORD flags, BYTE* data, DWORD* length);
BOOL CryptDestroyKey(HCRYPTKEY key);
BOOL CryptVerifySignatureW(HCRYPTHASH hash, const BYTE* signature, DWORD length, HCRYPTKEY publicKey, LPCWSTR description,
                           DWORD flags);
}
