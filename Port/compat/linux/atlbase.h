// Linux stand-in for ATL's <atlbase.h> / <atlconv.h>: the few ATL classes the
// port's units use. CA2WEX / CW2AEX convert through the port's
// MultiByteToWideChar / WideCharToMultiByte (iconv-backed, Port/compat).
#pragma once

#include <cstring>
#include <cwchar>
#include <vector>

#include "windows.h"

namespace ATL {

// Narrow (code page) -> wide string, kept alive for the object's lifetime.
template <int BufferLength = 128>
class CA2WEX {
 public:
  CA2WEX(LPCSTR text, UINT codePage = CP_THREAD_ACP) {
    const int length = MultiByteToWideChar(codePage, 0, text, -1, nullptr, 0);
    storage_.assign(length > 0 ? static_cast<std::size_t>(length) : 1, L'\0');
    if (length > 0) {
      MultiByteToWideChar(codePage, 0, text, -1, storage_.data(), length);
    }
  }
  operator LPWSTR() { return storage_.data(); }
  operator LPCWSTR() const { return storage_.data(); }

 private:
  std::vector<wchar_t> storage_;
};

// Wide -> narrow (code page) string.
template <int BufferLength = 128>
class CW2AEX {
 public:
  CW2AEX(LPCWSTR text, UINT codePage = CP_THREAD_ACP) {
    const int length = WideCharToMultiByte(codePage, 0, text, -1, nullptr, 0, nullptr, nullptr);
    storage_.assign(length > 0 ? static_cast<std::size_t>(length) : 1, '\0');
    if (length > 0) {
      WideCharToMultiByte(codePage, 0, text, -1, storage_.data(), length, nullptr, nullptr);
    }
  }
  operator LPSTR() { return storage_.data(); }
  operator LPCSTR() const { return storage_.data(); }

 private:
  std::vector<char> storage_;
};

using CA2W = CA2WEX<>;
using CW2A = CW2AEX<>;

// Owning COM-style pointer: AddRef/Release on copy/destruction.
template <class T>
class CComPtr {
 public:
  CComPtr() = default;
  CComPtr(const CComPtr& other) : pointer_(other.pointer_) {
    if (pointer_ != nullptr) {
      pointer_->AddRef();
    }
  }
  ~CComPtr() {
    if (pointer_ != nullptr) {
      pointer_->Release();
    }
  }
  CComPtr& operator=(const CComPtr& other) {
    CComPtr copy(other);
    T* previous = pointer_;
    pointer_ = copy.pointer_;
    copy.pointer_ = previous;
    return *this;
  }
  // Like ATL: takes a new reference to `pointer`, releases the old one.
  CComPtr& operator=(T* pointer) {
    if (pointer != nullptr) {
      pointer->AddRef();
    }
    if (pointer_ != nullptr) {
      pointer_->Release();
    }
    pointer_ = pointer;
    return *this;
  }
  T** operator&() { return &pointer_; }
  T* operator->() const { return pointer_; }
  operator T*() const { return pointer_; }

 private:
  T* pointer_ = nullptr;
};

}  // namespace ATL

// Like ATL without _ATL_NO_AUTOMATIC_NAMESPACE.
using namespace ATL;
