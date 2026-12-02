// port_gr2_probe: loads .gr2 files with the port's Granny reader
// (Port/media/granny) and prints the sections and the object tree, as
// described by the type trees inside the file. A development tool for the
// Granny loader.
//
// Usage: port_gr2_probe [--depth N] [--elements N] file.gr2...
//   --depth N      how deep to follow references (default 6)
//   --elements N   array elements printed per array (default 3)
//   --textures DIR also decode the textures to DIR/<file>.tex<N>.png
//   --summary      print the runtime view (models, meshes, animations) and
//                  a sampled pose instead of the object tree
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "media/granny/Gr2File.h"
#include "media/granny/Runtime.h"
#include "media/granny/Texture.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

using port::granny::Gr2File;
using port::granny::Member;
using port::granny::MemberType;
using port::granny::Ref;

namespace {

int g_maxDepth = 6;
int g_maxElements = 3;
const char* g_textureDirectory = nullptr;
bool g_summary = false;

void PrintSummary(const std::vector<std::uint8_t>& bytes) {
  std::string error;
  const auto data = port::granny::FileData::Load(bytes, error);
  if (!data) {
    std::printf("  runtime load FAILED: %s\n", error.c_str());
    return;
  }
  for (const auto& model : data->models) {
    std::printf("  model \"%s\" skeleton \"%s\" (%zu bones) meshes %zu\n", model->name.c_str(),
                model->skeleton ? model->skeleton->name.c_str() : "-", model->skeleton ? model->skeleton->bones.size() : 0,
                model->meshes.size());
    for (const port::granny::MeshData* mesh : model->meshes) {
      const auto* material = mesh->materials.empty() ? nullptr : mesh->materials[mesh->groups[0].materialIndex];
      const auto* texture = material ? material->TextureByType(2) : nullptr;
      std::printf("    mesh \"%s\" %s vertices %zu triangles %zu groups %zu bindings %zu material \"%s\" texture \"%s\"\n",
                  mesh->name.c_str(), mesh->rigid ? "rigid" : "skinned", mesh->vertices.size(), mesh->indices.size() / 3,
                  mesh->groups.size(), mesh->boneBindings.size(), material ? material->name.c_str() : "-",
                  texture ? texture->fromFileName.c_str() : "-");
    }
  }
  for (const auto& animation : data->animations) {
    std::size_t tracks = 0;
    for (const auto& group : animation->trackGroups) tracks += group.transformTracks.size();
    std::printf("  animation \"%s\" duration %g groups %zu tracks %zu\n", animation->name.c_str(), animation->duration,
                animation->trackGroups.size(), tracks);
  }
  if (data->models.empty() || data->models[0]->skeleton == nullptr) return;
  // Pose check: rest pose composites must be identity; then sample the
  // file's animation (if any) at half its duration.
  const port::granny::ModelData& model = *data->models[0];
  port::granny::ModelInstance instance(model);
  port::granny::LocalPose local;
  port::granny::WorldPose world;
  const auto bones = static_cast<std::int32_t>(model.skeleton->bones.size());
  port::granny::SampleModelAnimations(instance, 0, bones, local);
  port::granny::BuildWorldPose(*model.skeleton, 0, bones, local, nullptr, world);
  double worst = 0.0;
  for (const auto& composite : world.composite) {
    for (int index = 0; index < 16; ++index) {
      worst = std::max(worst, std::abs(composite[index] - ((index % 5) == 0 ? 1.0 : 0.0)));
    }
  }
  std::printf("  rest pose: largest deviation of a composite from identity %.6g\n", worst);
  if (!data->animations.empty()) {
    port::granny::Control* control = instance.Play(*data->animations[0], 0.0f);
    control->loopCount = 0;
    instance.clock = data->animations[0]->duration * 0.5f;
    port::granny::SampleModelAnimations(instance, 0, bones, local);
    port::granny::BuildWorldPose(*model.skeleton, 0, bones, local, nullptr, world);
    int bound = 0;
    for (std::int32_t track : control->trackForBone) bound += track >= 0 ? 1 : 0;
    const auto& w = world.world[static_cast<std::size_t>(bones - 1)];
    std::printf("  animated at %gs: %d/%d bones bound; last bone world position %g %g %g\n", instance.clock, bound, bones, w[12], w[13],
                w[14]);
  }
}

void DumpTextures(const Gr2File& file, const std::string& path) {
  const port::granny::Object root(&file, file.RootType(), file.RootObject());
  const std::string base = path.substr(path.find_last_of("/\\") + 1);
  for (std::int32_t index = 0; index < root.ArrayCount("Textures"); ++index) {
    port::granny::DecodedTexture texture;
    std::string error;
    const port::granny::Object object = root.ReferenceElement("Textures", index);
    if (!port::granny::DecodeTexture(object, texture, error)) {
      std::printf("  texture %d (%s): FAILED: %s\n", index, object.String("FromFileName").c_str(), error.c_str());
      continue;
    }
    const std::string out = std::string(g_textureDirectory) + "/" + base + ".tex" + std::to_string(index) + ".png";
    stbi_write_png(out.c_str(), static_cast<int>(texture.width), static_cast<int>(texture.height), 4, texture.rgba.data(),
                   static_cast<int>(texture.width * 4));
    std::printf("  texture %d: %ux%u alpha=%d encoding=%d -> %s\n", index, texture.width, texture.height, texture.hasAlpha ? 1 : 0,
                object.Int("Encoding"), out.c_str());
  }
}

const char* TypeName(MemberType type) {
  static const char* const names[] = {"end",    "inline", "ref",    "ref[]",  "refs[]", "variant", "unsupported", "variant[]",
                                      "string", "xform",  "real32", "int8",   "uint8",  "bnint8",  "nuint8",      "int16",
                                      "uint16", "bnint16", "nuint16", "int32", "uint32", "real16",  "emptyref"};
  const auto index = static_cast<std::size_t>(type);
  return index < std::size(names) ? names[index] : "?";
}

void Indent(int depth) {
  std::printf("%*s", depth * 2, "");
}

void DumpObject(const Gr2File& file, Ref type, Ref at, int depth, std::set<Ref>& seen);

void DumpScalars(const Gr2File& file, const Member& member, Ref at) {
  const std::uint32_t count = std::max<std::uint32_t>(member.arrayWidth, 1);
  const std::uint32_t shown = std::min<std::uint32_t>(count, 16);
  for (std::uint32_t index = 0; index < shown; ++index) {
    switch (member.type) {
      case MemberType::Real32: std::printf(" %g", file.F32(at + index * 4)); break;
      case MemberType::Int32: std::printf(" %d", file.I32(at + index * 4)); break;
      case MemberType::UInt32: std::printf(" %u", file.U32(at + index * 4)); break;
      case MemberType::Int16: std::printf(" %d", static_cast<std::int16_t>(file.U16(at + index * 2))); break;
      case MemberType::UInt16:
      case MemberType::NormalUInt16:
      case MemberType::BinormalInt16:
      case MemberType::Real16: std::printf(" %u", file.U16(at + index * 2)); break;
      default: std::printf(" %u", file.U8(at + index)); break;
    }
  }
  if (shown < count) std::printf(" ...");
}

void DumpMember(const Gr2File& file, const Member& member, Ref object, int depth, std::set<Ref>& seen) {
  const Ref at = object + member.offset;
  Indent(depth);
  std::printf("%s %s", TypeName(member.type), member.name.c_str());
  if (member.arrayWidth > 1) std::printf("[%u]", member.arrayWidth);
  std::printf(" @%u:", member.offset);
  switch (member.type) {
    case MemberType::String: std::printf(" \"%s\"\n", file.ReadString(at).c_str()); return;
    case MemberType::Transform: {
      std::printf(" flags %u pos", file.U32(at));
      for (int i = 0; i < 3; ++i) std::printf(" %g", file.F32(at + 4 + i * 4));
      std::printf(" rot");
      for (int i = 0; i < 4; ++i) std::printf(" %g", file.F32(at + 16 + i * 4));
      std::printf(" scale");
      for (int i = 0; i < 9; ++i) std::printf(" %g", file.F32(at + 32 + i * 4));
      std::printf("\n");
      return;
    }
    case MemberType::Inline:
      std::printf("\n");
      for (std::uint32_t index = 0; index < std::max<std::uint32_t>(member.arrayWidth, 1) && index < 4; ++index) {
        DumpObject(file, member.referenceType, at + index * file.TypeSize(member.referenceType), depth + 1, seen);
      }
      return;
    case MemberType::Reference: {
      const Ref target = file.ReadPointer(at);
      std::printf(" -> %d:%u\n", target.section, target.offset);
      if (!target.IsNull()) DumpObject(file, member.referenceType, target, depth + 1, seen);
      return;
    }
    case MemberType::ReferenceToArray: {
      const std::int32_t count = file.I32(at);
      const Ref first = file.ReadPointer(at + 4);
      const std::uint32_t size = file.TypeSize(member.referenceType);
      std::printf(" count %d -> %d:%u (element %u bytes)\n", count, first.section, first.offset, size);
      for (std::int32_t index = 0; index < count && index < g_maxElements && !first.IsNull(); ++index) {
        Indent(depth + 1);
        std::printf("[%d]\n", index);
        DumpObject(file, member.referenceType, first + static_cast<std::uint32_t>(index) * size, depth + 2, seen);
      }
      return;
    }
    case MemberType::ArrayOfReferences: {
      const std::int32_t count = file.I32(at);
      const Ref array = file.ReadPointer(at + 4);
      std::printf(" count %d -> %d:%u\n", count, array.section, array.offset);
      for (std::int32_t index = 0; index < count && index < g_maxElements && !array.IsNull(); ++index) {
        const Ref element = file.ReadPointer(array + static_cast<std::uint32_t>(index) * 4);
        Indent(depth + 1);
        std::printf("[%d] -> %d:%u\n", index, element.section, element.offset);
        if (!element.IsNull()) DumpObject(file, member.referenceType, element, depth + 2, seen);
      }
      return;
    }
    case MemberType::VariantReference: {
      const Ref type = file.ReadPointer(at);
      const Ref target = file.ReadPointer(at + 4);
      std::printf(" type %d:%u -> %d:%u\n", type.section, type.offset, target.section, target.offset);
      if (!target.IsNull() && !type.IsNull()) DumpObject(file, type, target, depth + 1, seen);
      return;
    }
    case MemberType::ReferenceToVariantArray: {
      const Ref type = file.ReadPointer(at);
      const std::int32_t count = file.I32(at + 4);
      const Ref first = file.ReadPointer(at + 8);
      std::printf(" type %d:%u count %d -> %d:%u\n", type.section, type.offset, count, first.section, first.offset);
      if (!type.IsNull() && !first.IsNull()) {
        const std::uint32_t size = file.TypeSize(type);
        for (std::int32_t index = 0; index < count && index < g_maxElements; ++index) {
          Indent(depth + 1);
          std::printf("[%d]\n", index);
          DumpObject(file, type, first + static_cast<std::uint32_t>(index) * size, depth + 2, seen);
        }
      }
      return;
    }
    case MemberType::EmptyReference: {
      const Ref target = file.ReadPointer(at);
      std::printf(" -> %d:%u\n", target.section, target.offset);
      return;
    }
    default:
      DumpScalars(file, member, at);
      std::printf("\n");
      return;
  }
}

void DumpObject(const Gr2File& file, Ref type, Ref at, int depth, std::set<Ref>& seen) {
  if (depth > g_maxDepth * 2) {
    Indent(depth);
    std::printf("...\n");
    return;
  }
  if (!seen.insert(at).second && file.TypeSize(type) > 0) {
    Indent(depth);
    std::printf("(seen %d:%u)\n", at.section, at.offset);
    return;
  }
  for (const Member& member : file.Members(type)) {
    DumpMember(file, member, at, depth, seen);
  }
}

}  // namespace

int main(int argc, char** argv) {
  int failures = 0;
  for (int index = 1; index < argc; ++index) {
    if (std::strcmp(argv[index], "--depth") == 0 && index + 1 < argc) {
      g_maxDepth = std::atoi(argv[++index]);
      continue;
    }
    if (std::strcmp(argv[index], "--summary") == 0) {
      g_summary = true;
      continue;
    }
    if (std::strcmp(argv[index], "--textures") == 0 && index + 1 < argc) {
      g_textureDirectory = argv[++index];
      continue;
    }
    if (std::strcmp(argv[index], "--elements") == 0 && index + 1 < argc) {
      g_maxElements = std::atoi(argv[++index]);
      continue;
    }
    std::ifstream stream(argv[index], std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    Gr2File file;
    std::string error;
    if (!file.Load(bytes, error)) {
      std::printf("%s: FAILED: %s\n", argv[index], error.c_str());
      ++failures;
      continue;
    }
    std::printf("%s: ok, %zu sections", argv[index], file.SectionCount());
    for (std::size_t section = 0; section < file.SectionCount(); ++section) {
      std::printf(" [%zu]=%zu", section, file.Section(section).size());
    }
    std::printf("\n");
    if (g_summary) {
      PrintSummary(bytes);
      continue;
    }
    if (g_textureDirectory != nullptr) {
      DumpTextures(file, argv[index]);
      continue;
    }
    std::set<Ref> seen;
    DumpObject(file, file.RootType(), file.RootObject(), 1, seen);
  }
  return failures == 0 ? 0 : 1;
}
