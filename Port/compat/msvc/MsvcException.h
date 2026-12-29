// MSVC's std::exception has a constructor that takes the message; the standard
// one does not. A unit that throws std::exception("...") gets this header from
// its port prelude: std::exception then names a derived class with that
// constructor, so `catch (const std::exception&)` elsewhere still catches it.
#pragma once

#if !defined(_MSC_VER)
#include <exception>
#include <stdexcept>
// Every standard header the unit uses must come before the macro.
#include <algorithm>
#include <chrono>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace std {
class rodecomp_port_msvc_exception : public runtime_error {
 public:
  using runtime_error::runtime_error;
};
}  // namespace std
#define exception rodecomp_port_msvc_exception
#endif
