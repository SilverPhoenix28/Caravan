// Reader for Granny2 (.gr2) files, format version 6, 32-bit little endian:
// the files the Ragnarok client ships (WoE guild flags, emperium, guardians,
// treasure boxes and their animations).
//
// Container: a 32-byte magic block, a file header, a section table, per
// section a table of pointer fixups and the (optionally Oodle0-compressed)
// section data. Objects inside the sections are described by type trees
// that the file itself carries (granny_data_type_definition lists), so the
// reader looks members up by name instead of hard-coding structure layouts.
//
// The file's pointers are 32-bit. Instead of patching them (impossible on a
// 64-bit host), pointers are resolved through the fixup table: a Ref names a
// (section, offset) position, ReadPointer follows the fixup recorded there.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace port::granny {

// A position inside a section. `section < 0` is the null reference.
struct Ref {
  std::int32_t section = -1;
  std::uint32_t offset = 0;

  bool IsNull() const { return section < 0; }
  Ref operator+(std::uint32_t delta) const { return Ref{section, offset + delta}; }
  bool operator<(const Ref& other) const { return section != other.section ? section < other.section : offset < other.offset; }
  bool operator==(const Ref& other) const = default;
};

// Member types of a type tree (granny_member_type).
enum class MemberType : std::uint32_t {
  End = 0,
  Inline = 1,
  Reference = 2,
  ReferenceToArray = 3,
  ArrayOfReferences = 4,
  VariantReference = 5,
  Unsupported = 6,
  ReferenceToVariantArray = 7,
  String = 8,
  Transform = 9,
  Real32 = 10,
  Int8 = 11,
  UInt8 = 12,
  BinormalInt8 = 13,
  NormalUInt8 = 14,
  Int16 = 15,
  UInt16 = 16,
  BinormalInt16 = 17,
  NormalUInt16 = 18,
  Int32 = 19,
  UInt32 = 20,
  Real16 = 21,
  EmptyReference = 22,
};

// One member of a type tree, with its offset inside the object.
struct Member {
  MemberType type = MemberType::End;
  std::string name;
  Ref referenceType;         // type tree of the referenced / inline object
  std::uint32_t arrayWidth;  // 0 or 1: a single value
  std::uint32_t offset = 0;  // inside the object
  std::uint32_t size = 0;    // total, arrayWidth included
};

class Gr2File {
 public:
  // Parses and decompresses a whole file. Returns false with `error` set
  // for files the reader does not handle.
  bool Load(std::span<const std::uint8_t> bytes, std::string& error);

  Ref RootType() const { return rootType_; }
  Ref RootObject() const { return rootObject_; }
  std::size_t SectionCount() const { return sections_.size(); }
  const std::vector<std::uint8_t>& Section(std::size_t index) const { return sections_[index]; }

  // Raw reads; out-of-range reads return 0 / null.
  std::uint8_t U8(Ref at) const;
  std::uint16_t U16(Ref at) const;
  std::uint32_t U32(Ref at) const;
  std::int32_t I32(Ref at) const { return static_cast<std::int32_t>(U32(at)); }
  float F32(Ref at) const;
  // Follows the pointer stored at `at` (null if there is none).
  Ref ReadPointer(Ref at) const;
  // The NUL-terminated string a pointer at `at` points to.
  std::string ReadString(Ref at) const;
  // Pointer to the bytes at `at` and how many remain in its section.
  const std::uint8_t* Bytes(Ref at, std::size_t* available = nullptr) const;

  // The members of the type tree at `type`, with offsets (cached).
  const std::vector<Member>& Members(Ref type) const;
  // Size of an object of the type tree at `type`.
  std::uint32_t TypeSize(Ref type) const;
  // The member called `name` (case-sensitive, as Granny), or null.
  const Member* FindMember(Ref type, std::string_view name) const;

 private:
  std::uint32_t MemberSize(const Member& member) const;

  std::vector<std::vector<std::uint8_t>> sections_;
  std::map<Ref, Ref> fixups_;  // pointer location -> target
  Ref rootType_;
  Ref rootObject_;
  mutable std::map<Ref, std::vector<Member>> typeCache_;
};

// Typed view of one object: a file, the object's type tree and position.
// Accessors return defaults for members that do not exist, which keeps the
// model builder tolerant of the small layout differences between Granny
// versions.
class Object {
 public:
  Object() = default;
  Object(const Gr2File* file, Ref type, Ref at) : file_(file), type_(type), at_(at) {}

  bool IsNull() const { return file_ == nullptr || at_.IsNull(); }
  Ref At() const { return at_; }
  Ref Type() const { return type_; }
  const Gr2File* File() const { return file_; }
  bool Has(std::string_view name) const;

  std::int32_t Int(std::string_view name, std::int32_t fallback = 0) const;
  float Float(std::string_view name, std::uint32_t index = 0, float fallback = 0.0f) const;
  std::string String(std::string_view name) const;
  // Member position (for arrays of scalars and transforms).
  Ref MemberAt(std::string_view name) const;
  // An inline member as an object.
  Object Inline(std::string_view name) const;
  // A Reference member.
  Object Reference(std::string_view name) const;
  // A ReferenceToArray member: count and element type / first element.
  std::int32_t ArrayCount(std::string_view name) const;
  Object ArrayElement(std::string_view name, std::int32_t index) const;
  // An ArrayOfReferences member: count, and element `index` (dereferenced).
  Object ReferenceElement(std::string_view name, std::int32_t index) const;
  // A VariantReference member: its type tree and object.
  Object Variant(std::string_view name) const;

 private:
  const Member* Find(std::string_view name) const;

  const Gr2File* file_ = nullptr;
  Ref type_;
  Ref at_;
};

}  // namespace port::granny
