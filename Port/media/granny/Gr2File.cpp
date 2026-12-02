// Granny2 container reader; see Gr2File.h.
//
// Layout (all little-endian u32 unless noted):
//   0     magic, 16 bytes: b8 67 b0 ca f8 6d b1 0f 84 72 8c 7e ...
//   16    header size, header format, 8 reserved bytes
//   32    version (6), total size, CRC, section table offset (from 32),
//         section count, root type (section, offset), root object
//         (section, offset), type tag, 4 extra tags
//   section table, 44 bytes per section:
//         compression (0 none, 1 Oodle0), data offset, compressed size,
//         expanded size, alignment, Oodle0 stops (first16Bit, first8Bit),
//         fixup table offset, fixup count, marshalling offset, marshalling count
//   fixups, 12 bytes each: source offset in this section, target section,
//         target offset; each one is a 32-bit pointer stored at the source.
// Marshalling records describe byte swapping for big-endian hosts and are
// not needed here.
#include "media/granny/Gr2File.h"

#include <algorithm>
#include <cstring>

#include "media/granny/Oodle0.h"

namespace port::granny {
namespace {

// First 12 bytes of the magic of 32-bit little-endian files (as in the
// Ragnarok files).
constexpr std::uint8_t kMagic32Le[12] = {0xb8, 0x67, 0xb0, 0xca, 0xf8, 0x6d, 0xb1, 0x0f, 0x84, 0x72, 0x8c, 0x7e};

std::uint32_t ReadU32(std::span<const std::uint8_t> bytes, std::size_t at) {
  if (at + 4 > bytes.size()) {
    return 0;
  }
  return bytes[at] | (bytes[at + 1] << 8) | (bytes[at + 2] << 16) | (static_cast<std::uint32_t>(bytes[at + 3]) << 24);
}

constexpr std::uint32_t kPointerSize = 4;
constexpr std::uint32_t kTransformSize = 68;  // flags + position[3] + orientation[4] + scale/shear[3][3]

}  // namespace

bool Gr2File::Load(std::span<const std::uint8_t> bytes, std::string& error) {
  if (bytes.size() < 104 || std::memcmp(bytes.data(), kMagic32Le, 12) != 0) {
    error = "not a 32-bit little-endian Granny2 file";
    return false;
  }
  const std::uint32_t version = ReadU32(bytes, 32);
  if (version != 6 && version != 7) {
    error = "unsupported Granny2 version " + std::to_string(version);
    return false;
  }
  const std::uint32_t tableOffset = 32 + ReadU32(bytes, 44);
  const std::uint32_t sectionCount = ReadU32(bytes, 48);
  if (sectionCount == 0 || sectionCount > 64 || tableOffset + sectionCount * 44ull > bytes.size()) {
    error = "bad section table";
    return false;
  }
  rootType_ = Ref{static_cast<std::int32_t>(ReadU32(bytes, 52)), ReadU32(bytes, 56)};
  rootObject_ = Ref{static_cast<std::int32_t>(ReadU32(bytes, 60)), ReadU32(bytes, 64)};

  sections_.assign(sectionCount, {});
  fixups_.clear();
  typeCache_.clear();
  for (std::uint32_t index = 0; index < sectionCount; ++index) {
    const std::size_t entry = tableOffset + index * 44;
    const std::uint32_t compression = ReadU32(bytes, entry + 0);
    const std::uint32_t dataOffset = ReadU32(bytes, entry + 4);
    const std::uint32_t dataSize = ReadU32(bytes, entry + 8);
    const std::uint32_t expandedSize = ReadU32(bytes, entry + 12);
    const std::uint32_t first16Bit = ReadU32(bytes, entry + 20);
    const std::uint32_t first8Bit = ReadU32(bytes, entry + 24);
    const std::uint32_t fixupOffset = ReadU32(bytes, entry + 28);
    const std::uint32_t fixupCount = ReadU32(bytes, entry + 32);
    if (static_cast<std::uint64_t>(dataOffset) + dataSize > bytes.size() ||
        static_cast<std::uint64_t>(fixupOffset) + fixupCount * 12ull > bytes.size()) {
      error = "section " + std::to_string(index) + " out of the file";
      return false;
    }
    const std::span<const std::uint8_t> data = bytes.subspan(dataOffset, dataSize);
    std::vector<std::uint8_t>& section = sections_[index];
    if (compression == 0) {
      section.assign(data.begin(), data.end());
      section.resize(std::max<std::size_t>(section.size(), expandedSize), 0);
    } else if (compression == 1) {
      if (!DecompressOodle0(Oodle0Section{expandedSize, first16Bit, first8Bit}, data, section, error)) {
        error = "section " + std::to_string(index) + ": " + error;
        return false;
      }
    } else {
      error = "section " + std::to_string(index) + ": unsupported compression " + std::to_string(compression);
      return false;
    }
    for (std::uint32_t fixup = 0; fixup < fixupCount; ++fixup) {
      const std::size_t at = fixupOffset + fixup * 12ull;
      const std::uint32_t source = ReadU32(bytes, at);
      const std::uint32_t targetSection = ReadU32(bytes, at + 4);
      const std::uint32_t targetOffset = ReadU32(bytes, at + 8);
      if (targetSection >= sectionCount) {
        error = "fixup to a missing section";
        return false;
      }
      fixups_[Ref{static_cast<std::int32_t>(index), source}] = Ref{static_cast<std::int32_t>(targetSection), targetOffset};
    }
  }
  return true;
}

const std::uint8_t* Gr2File::Bytes(Ref at, std::size_t* available) const {
  if (at.IsNull() || static_cast<std::size_t>(at.section) >= sections_.size() || at.offset > sections_[at.section].size()) {
    if (available != nullptr) *available = 0;
    return nullptr;
  }
  if (available != nullptr) *available = sections_[at.section].size() - at.offset;
  return sections_[at.section].data() + at.offset;
}

std::uint8_t Gr2File::U8(Ref at) const {
  std::size_t available = 0;
  const std::uint8_t* data = Bytes(at, &available);
  return available >= 1 ? data[0] : 0;
}

std::uint16_t Gr2File::U16(Ref at) const {
  std::size_t available = 0;
  const std::uint8_t* data = Bytes(at, &available);
  return available >= 2 ? static_cast<std::uint16_t>(data[0] | (data[1] << 8)) : 0;
}

std::uint32_t Gr2File::U32(Ref at) const {
  std::size_t available = 0;
  const std::uint8_t* data = Bytes(at, &available);
  return available >= 4 ? (data[0] | (data[1] << 8) | (data[2] << 16) | (static_cast<std::uint32_t>(data[3]) << 24)) : 0;
}

float Gr2File::F32(Ref at) const {
  const std::uint32_t bits = U32(at);
  float value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

Ref Gr2File::ReadPointer(Ref at) const {
  const auto found = fixups_.find(at);
  return found != fixups_.end() ? found->second : Ref{};
}

std::string Gr2File::ReadString(Ref at) const {
  const Ref target = ReadPointer(at);
  std::size_t available = 0;
  const std::uint8_t* data = Bytes(target, &available);
  if (data == nullptr) {
    return {};
  }
  const auto* end = static_cast<const std::uint8_t*>(std::memchr(data, 0, available));
  return std::string(reinterpret_cast<const char*>(data), end != nullptr ? static_cast<std::size_t>(end - data) : available);
}

std::uint32_t Gr2File::MemberSize(const Member& member) const {
  std::uint32_t one = 0;
  switch (member.type) {
    case MemberType::Inline: one = TypeSize(member.referenceType); break;
    case MemberType::Reference:
    case MemberType::String:
    case MemberType::EmptyReference: one = kPointerSize; break;
    case MemberType::ReferenceToArray:
    case MemberType::ArrayOfReferences: one = 4 + kPointerSize; break;
    case MemberType::VariantReference: one = 2 * kPointerSize; break;
    case MemberType::ReferenceToVariantArray: one = kPointerSize + 4 + kPointerSize; break;
    case MemberType::Transform: one = kTransformSize; break;
    case MemberType::Real32:
    case MemberType::Int32:
    case MemberType::UInt32: one = 4; break;
    case MemberType::Int8:
    case MemberType::UInt8:
    case MemberType::BinormalInt8:
    case MemberType::NormalUInt8: one = 1; break;
    case MemberType::Int16:
    case MemberType::UInt16:
    case MemberType::BinormalInt16:
    case MemberType::NormalUInt16:
    case MemberType::Real16: one = 2; break;
    default: one = 0; break;
  }
  return one * std::max<std::uint32_t>(member.arrayWidth, 1);
}

const std::vector<Member>& Gr2File::Members(Ref type) const {
  const auto cached = typeCache_.find(type);
  if (cached != typeCache_.end()) {
    return cached->second;
  }
  // Reserve the entry first: recursive types (a type referencing itself)
  // then see an empty list instead of recursing forever.
  std::vector<Member>& members = typeCache_[type];
  std::vector<Member> result;
  std::uint32_t offset = 0;
  // Member records: type, name pointer, reference type pointer, array width,
  // 3 extra words, one ignored word: 32 bytes.
  for (Ref at = type; !at.IsNull() && result.size() < 512; at = at + 32) {
    Member member;
    member.type = static_cast<MemberType>(U32(at));
    if (member.type == MemberType::End) {
      break;
    }
    member.name = ReadString(at + 4);
    member.referenceType = ReadPointer(at + 8);
    member.arrayWidth = U32(at + 12);
    member.offset = offset;
    result.push_back(member);
    // Inline members need the size of their type, computed after the
    // reservation above.
    result.back().size = MemberSize(result.back());
    offset += result.back().size;
  }
  members = std::move(result);
  return members;
}

std::uint32_t Gr2File::TypeSize(Ref type) const {
  const std::vector<Member>& members = Members(type);
  return members.empty() ? 0 : members.back().offset + members.back().size;
}

const Member* Gr2File::FindMember(Ref type, std::string_view name) const {
  for (const Member& member : Members(type)) {
    if (member.name == name) {
      return &member;
    }
  }
  return nullptr;
}

// --- Object ------------------------------------------------------------------------------

const Member* Object::Find(std::string_view name) const {
  return IsNull() ? nullptr : file_->FindMember(type_, name);
}

bool Object::Has(std::string_view name) const {
  return Find(name) != nullptr;
}

std::int32_t Object::Int(std::string_view name, std::int32_t fallback) const {
  const Member* member = Find(name);
  if (member == nullptr) {
    return fallback;
  }
  const Ref at = at_ + member->offset;
  switch (member->type) {
    case MemberType::Int8: return static_cast<std::int8_t>(file_->U8(at));
    case MemberType::UInt8: return file_->U8(at);
    case MemberType::Int16: return static_cast<std::int16_t>(file_->U16(at));
    case MemberType::UInt16: return file_->U16(at);
    case MemberType::Int32:
    case MemberType::UInt32: return file_->I32(at);
    case MemberType::Real32: return static_cast<std::int32_t>(file_->F32(at));
    default: return fallback;
  }
}

float Object::Float(std::string_view name, std::uint32_t index, float fallback) const {
  const Member* member = Find(name);
  if (member == nullptr || member->type != MemberType::Real32) {
    return fallback;
  }
  return file_->F32(at_ + member->offset + index * 4);
}

std::string Object::String(std::string_view name) const {
  const Member* member = Find(name);
  if (member == nullptr || member->type != MemberType::String) {
    return {};
  }
  return file_->ReadString(at_ + member->offset);
}

Ref Object::MemberAt(std::string_view name) const {
  const Member* member = Find(name);
  return member != nullptr ? at_ + member->offset : Ref{};
}

Object Object::Inline(std::string_view name) const {
  const Member* member = Find(name);
  if (member == nullptr || member->type != MemberType::Inline) {
    return {};
  }
  return Object(file_, member->referenceType, at_ + member->offset);
}

Object Object::Reference(std::string_view name) const {
  const Member* member = Find(name);
  if (member == nullptr || member->type != MemberType::Reference) {
    return {};
  }
  return Object(file_, member->referenceType, file_->ReadPointer(at_ + member->offset));
}

std::int32_t Object::ArrayCount(std::string_view name) const {
  const Member* member = Find(name);
  if (member == nullptr ||
      (member->type != MemberType::ReferenceToArray && member->type != MemberType::ArrayOfReferences &&
       member->type != MemberType::ReferenceToVariantArray)) {
    return 0;
  }
  // Variant arrays store the type pointer first.
  const std::uint32_t countOffset = member->type == MemberType::ReferenceToVariantArray ? kPointerSize : 0;
  return file_->I32(at_ + member->offset + countOffset);
}

Object Object::ArrayElement(std::string_view name, std::int32_t index) const {
  const Member* member = Find(name);
  if (member == nullptr || member->type != MemberType::ReferenceToArray || index < 0 || index >= ArrayCount(name)) {
    return {};
  }
  const Ref first = file_->ReadPointer(at_ + member->offset + 4);
  if (first.IsNull()) {
    return {};
  }
  return Object(file_, member->referenceType, first + static_cast<std::uint32_t>(index) * file_->TypeSize(member->referenceType));
}

Object Object::ReferenceElement(std::string_view name, std::int32_t index) const {
  const Member* member = Find(name);
  if (member == nullptr || member->type != MemberType::ArrayOfReferences || index < 0 || index >= ArrayCount(name)) {
    return {};
  }
  const Ref array = file_->ReadPointer(at_ + member->offset + 4);
  if (array.IsNull()) {
    return {};
  }
  return Object(file_, member->referenceType, file_->ReadPointer(array + static_cast<std::uint32_t>(index) * kPointerSize));
}

Object Object::Variant(std::string_view name) const {
  const Member* member = Find(name);
  if (member == nullptr || member->type != MemberType::VariantReference) {
    return {};
  }
  const Ref type = file_->ReadPointer(at_ + member->offset);
  const Ref object = file_->ReadPointer(at_ + member->offset + kPointerSize);
  return Object(file_, type, object);
}

}  // namespace port::granny
