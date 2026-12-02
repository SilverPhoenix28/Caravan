// The Granny 2.1 API the client imports from granny2.dll, implemented on the
// port's runtime (Runtime.h): 46 functions and 2 data exports, as declared in
// the client's Resource/Models/GrannyModelResource.h.
//
// The client header is not included here (it declares the functions
// __declspec(dllimport), and MSVC refuses definitions next to that); the
// functions are declared with C linkage and void* for the client's pointer
// types, which pass identically. Client structures with fields are bridged by
// GrannyClientStructs.cpp; the opaque handles point at runtime objects:
//   granny_file*             FileHandle (below)
//   granny_material*         MaterialData
//   granny_animation*        AnimationData
//   granny_model_instance*   ModelInstance
//   granny_control*          Control
//   granny_local_pose*       LocalPose
//   granny_world_pose*       WorldPose
//   granny_mesh_binding*     MeshBinding (below)
//   granny_mesh_deformer*    MeshDeformer (below)
//   granny_data_type_definition* (vertex types): the mesh itself, or the
//                            PNT332 marker; only passed back to the API.
//
// Model instances and controls are tracked, so a control freed together with
// its instance and then freed again by the client is ignored instead of
// corrupting memory.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "media/granny/GrannyClientStructs.h"
#include "media/granny/Runtime.h"
#include "platform/Log.h"

#if defined(_WIN32)
#define PORT_STDCALL __stdcall
#else
#define PORT_STDCALL
#endif

namespace {

using namespace port::granny;

struct FileHandle {
  std::unique_ptr<FileData> data;
  void* info = nullptr;  // granny_file_info
};

struct MeshBinding {
  std::vector<std::int32_t> boneIndices;
};

struct MeshDeformer {
  int unused = 0;
};

struct PortGrannyClock {
  std::uint32_t data[4];
};

// Live instances and controls (see the file comment). Never destroyed: the
// client's global GrannyAnimationLibrary frees its instance during static
// destruction, possibly after this file's statics.
struct Registry {
  std::mutex mutex;
  std::set<const ModelInstance*> instances;
  std::set<const Control*> controls;
};

Registry& Live() {
  static Registry* registry = new Registry;
  return *registry;
}

bool IsLiveControl(const void* control) {
  std::lock_guard lock(Live().mutex);
  return control != nullptr && Live().controls.count(static_cast<const Control*>(control)) != 0;
}

bool IsLiveInstance(const void* instance) {
  std::lock_guard lock(Live().mutex);
  return instance != nullptr && Live().instances.count(static_cast<const ModelInstance*>(instance)) != 0;
}

const int g_pnt332Marker = 0;
const int g_rgba8888Marker = 0;

const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

}  // namespace

extern "C" {

// Data exports: markers, only passed back to the API.
const void* GrannyRGBA8888PixelFormat = &g_rgba8888Marker;
void* GrannyPNT332VertexType = const_cast<int*>(&g_pnt332Marker);

// --- files -----------------------------------------------------------------------------------

// The client checks against the SDK version it was built with (2.1.0.5), the
// version of the Ragnarok files' exporter.
bool PORT_STDCALL GrannyVersionsMatch_(std::int32_t, std::int32_t, std::int32_t, std::int32_t) {
  return true;
}

void* PORT_STDCALL GrannyReadEntireFileFromMemory(std::int32_t size, void* memory) {
  if (memory == nullptr || size <= 0) {
    return nullptr;
  }
  std::string error;
  auto data = FileData::Load(std::span<const std::uint8_t>(static_cast<const std::uint8_t*>(memory), static_cast<std::size_t>(size)), error);
  if (!data) {
    PORT_LOG_WARN("Granny file not loaded: %s", error.c_str());
    return nullptr;
  }
  auto* handle = new FileHandle;
  handle->info = client::BuildFileInfo(*data);
  handle->data = std::move(data);
  return handle;
}

void* PORT_STDCALL GrannyGetFileInfo(void* file) {
  return file != nullptr ? static_cast<FileHandle*>(file)->info : nullptr;
}

// Everything was copied out at load time; sections need no freeing.
void PORT_STDCALL GrannyFreeFileSection(void*, std::int32_t) {}

void PORT_STDCALL GrannyFreeFile(void* file) {
  if (file == nullptr) {
    return;
  }
  auto* handle = static_cast<FileHandle*>(file);
  client::FreeFileInfo(*handle->data);
  delete handle;
}

// --- textures and materials --------------------------------------------------------------

bool PORT_STDCALL GrannyTextureHasAlpha(const void* texture) {
  const TextureData* data = client::RuntimeTexture(texture);
  return data != nullptr && data->HasAlpha();
}

// Copies image `imageIndex`, MIP `mipIndex` (only 0 / 0 exist in the Ragnarok
// files) as RGBA8888 (R first), the only layout the client asks for.
void PORT_STDCALL GrannyCopyTextureImage(const void* texture, std::int32_t, std::int32_t, const void*, std::int32_t width,
                                         std::int32_t height, std::int32_t stride, void* pixels) {
  TextureData* data = client::RuntimeTexture(texture);
  if (pixels == nullptr || width <= 0 || height <= 0) {
    return;
  }
  const DecodedTexture* decoded = data != nullptr ? data->Pixels() : nullptr;
  auto* out = static_cast<std::uint8_t*>(pixels);
  for (std::int32_t row = 0; row < height; ++row) {
    std::uint8_t* line = out + static_cast<std::size_t>(row) * stride;
    if (decoded == nullptr || row >= static_cast<std::int32_t>(decoded->height)) {
      std::memset(line, 0, static_cast<std::size_t>(width) * 4);
      continue;
    }
    const std::int32_t columns = std::min<std::int32_t>(width, static_cast<std::int32_t>(decoded->width));
    std::memcpy(line, decoded->rgba.data() + static_cast<std::size_t>(row) * decoded->width * 4, static_cast<std::size_t>(columns) * 4);
    if (columns < width) {
      std::memset(line + static_cast<std::size_t>(columns) * 4, 0, static_cast<std::size_t>(width - columns) * 4);
    }
  }
  if (decoded == nullptr && data != nullptr) {
    PORT_LOG_WARN("Granny texture %s could not be decoded", data->fromFileName.c_str());
  }
}

void* PORT_STDCALL GrannyGetMaterialTextureByType(const void* material, std::int32_t type) {
  if (material == nullptr) {
    return nullptr;
  }
  TextureData* texture = static_cast<const MaterialData*>(material)->TextureByType(type);
  return texture != nullptr ? texture->client : nullptr;
}

// --- models and instances ----------------------------------------------------------------

void* PORT_STDCALL GrannyInstantiateModel(const void* model) {
  const ModelData* data = client::RuntimeModel(model);
  if (data == nullptr) {
    return nullptr;
  }
  auto* instance = new ModelInstance(*data);
  std::lock_guard lock(Live().mutex);
  Live().instances.insert(instance);
  return instance;
}

void PORT_STDCALL GrannyFreeModelInstance(void* instance) {
  if (!IsLiveInstance(instance)) {
    return;
  }
  auto* data = static_cast<ModelInstance*>(instance);
  {
    std::lock_guard lock(Live().mutex);
    Live().instances.erase(data);
    for (const Control* control : data->controls) {
      Live().controls.erase(control);
    }
  }
  delete data;
}

void* PORT_STDCALL GrannyGetSourceSkeleton(const void* instance) {
  if (instance == nullptr) {
    return nullptr;
  }
  const SkeletonData* skeleton = static_cast<const ModelInstance*>(instance)->model.skeleton;
  return skeleton != nullptr ? skeleton->client : nullptr;
}

void PORT_STDCALL GrannySetModelClock(void* instance, float seconds) {
  if (instance != nullptr) {
    static_cast<ModelInstance*>(instance)->clock = seconds;
  }
}

// Controls are only freed by the client (it keeps their pointers), so there is
// nothing to free automatically.
void PORT_STDCALL GrannyFreeCompletedModelControls(void*) {}

// --- controls ----------------------------------------------------------------------------------

void* PORT_STDCALL GrannyPlayControlledAnimation(float startTime, const void* animation, void* instance) {
  if (animation == nullptr || !IsLiveInstance(instance)) {
    return nullptr;
  }
  Control* control = static_cast<ModelInstance*>(instance)->Play(*static_cast<const AnimationData*>(animation), startTime);
  std::lock_guard lock(Live().mutex);
  Live().controls.insert(control);
  return control;
}

void PORT_STDCALL GrannySetControlLoopCount(void* control, std::int32_t loopCount) {
  if (IsLiveControl(control)) {
    static_cast<Control*>(control)->loopCount = loopCount;
  }
}

void PORT_STDCALL GrannySetControlActive(void* control, bool active) {
  if (IsLiveControl(control)) {
    static_cast<Control*>(control)->active = active;
  }
}

float PORT_STDCALL GrannyGetControlDurationLeft(void* control) {
  return IsLiveControl(control) ? static_cast<Control*>(control)->DurationLeft() : 0.0f;
}

void PORT_STDCALL GrannyFreeControl(void* control) {
  if (!IsLiveControl(control)) {
    return;
  }
  auto* data = static_cast<Control*>(control);
  {
    std::lock_guard lock(Live().mutex);
    Live().controls.erase(data);
  }
  data->owner.Free(data);
}

// --- poses ---------------------------------------------------------------------------------------

void* PORT_STDCALL GrannyNewLocalPose(std::int32_t boneCount) {
  auto* pose = new LocalPose;
  pose->transforms.resize(static_cast<std::size_t>(std::max(boneCount, 0)));
  return pose;
}

void PORT_STDCALL GrannyFreeLocalPose(void* pose) {
  delete static_cast<LocalPose*>(pose);
}

void* PORT_STDCALL GrannyNewWorldPose(std::int32_t boneCount) {
  auto* pose = new WorldPose;
  Matrix4 identity;
  std::copy(kIdentity, kIdentity + 16, identity.begin());
  pose->world.assign(static_cast<std::size_t>(std::max(boneCount, 0)), identity);
  pose->composite.assign(static_cast<std::size_t>(std::max(boneCount, 0)), identity);
  return pose;
}

void PORT_STDCALL GrannyFreeWorldPose(void* pose) {
  delete static_cast<WorldPose*>(pose);
}

void PORT_STDCALL GrannySampleModelAnimations(void* instance, std::int32_t firstBone, std::int32_t boneCount, void* pose) {
  if (instance != nullptr && pose != nullptr) {
    SampleModelAnimations(*static_cast<const ModelInstance*>(instance), firstBone, boneCount, *static_cast<LocalPose*>(pose));
  }
}

void PORT_STDCALL GrannyBuildWorldPose(const void* skeleton, std::int32_t firstBone, std::int32_t boneCount, const void* localPose,
                                       const float* offset, void* worldPose) {
  const SkeletonData* data = client::RuntimeSkeleton(skeleton);
  if (data != nullptr && localPose != nullptr && worldPose != nullptr) {
    BuildWorldPose(*data, firstBone, boneCount, *static_cast<const LocalPose*>(localPose), offset, *static_cast<WorldPose*>(worldPose));
  }
}

// The decompiled client calls the composite-matrix array accessor by this name
// (GrannyGetWorldPoseComposite4x4Array in the SDK): one 4x4 per bone.
const float* PORT_STDCALL GrannyControlModelsNext(const void* pose) {
  const auto* data = static_cast<const WorldPose*>(pose);
  return data != nullptr && !data->composite.empty() ? data->composite.front().data() : kIdentity;
}

const float* PORT_STDCALL GrannyGetWorldPoseComposite4x4(const void* pose, std::int32_t bone) {
  const auto* data = static_cast<const WorldPose*>(pose);
  if (data == nullptr || bone < 0 || static_cast<std::size_t>(bone) >= data->composite.size()) {
    return kIdentity;
  }
  return data->composite[static_cast<std::size_t>(bone)].data();
}

// --- meshes --------------------------------------------------------------------------------------

std::int32_t PORT_STDCALL GrannyGetMeshIndexCount(const void* mesh) {
  const MeshData* data = client::RuntimeMesh(mesh);
  return data != nullptr ? static_cast<std::int32_t>(data->indices.size()) : 0;
}

void PORT_STDCALL GrannyCopyMeshIndices(const void* mesh, std::int32_t bytesPerIndex, void* indices) {
  const MeshData* data = client::RuntimeMesh(mesh);
  if (data == nullptr || indices == nullptr) {
    return;
  }
  for (std::size_t index = 0; index < data->indices.size(); ++index) {
    if (bytesPerIndex == 2) {
      static_cast<std::uint16_t*>(indices)[index] = static_cast<std::uint16_t>(data->indices[index]);
    } else {
      static_cast<std::uint32_t*>(indices)[index] = data->indices[index];
    }
  }
}

std::int32_t PORT_STDCALL GrannyGetMeshBytesPerIndex(const void*) {
  return 4;
}

const void* PORT_STDCALL GrannyGetMeshIndices(const void* mesh) {
  const MeshData* data = client::RuntimeMesh(mesh);
  return data != nullptr && !data->indices.empty() ? data->indices.data() : nullptr;
}

std::int32_t PORT_STDCALL GrannyGetMeshVertexCount(const void* mesh) {
  const MeshData* data = client::RuntimeMesh(mesh);
  return data != nullptr ? static_cast<std::int32_t>(data->vertices.size()) : 0;
}

bool PORT_STDCALL GrannyMeshIsRigid(const void* mesh) {
  const MeshData* data = client::RuntimeMesh(mesh);
  return data == nullptr || data->rigid;
}

void* PORT_STDCALL GrannyGetMeshVertexType(const void* mesh) {
  return const_cast<MeshData*>(client::RuntimeMesh(mesh));
}

// The source vertices for GrannyDeformVertices: the runtime mesh itself.
const void* PORT_STDCALL GrannyGetMeshVertices(const void* mesh) {
  return client::RuntimeMesh(mesh);
}

const void* PORT_STDCALL GrannyGetMeshTriangleGroups(const void* mesh) {
  // TriangleGroup has granny_tri_material_group's layout (3 x int32).
  static const TriangleGroup empty{};
  const MeshData* data = client::RuntimeMesh(mesh);
  return data != nullptr && !data->groups.empty() ? data->groups.data() : &empty;
}

void PORT_STDCALL GrannyCopyMeshVertices(const void* mesh, const void*, void* vertices) {
  const MeshData* data = client::RuntimeMesh(mesh);
  if (data != nullptr && vertices != nullptr) {
    CopyVertices(*data, static_cast<Pnt332Vertex*>(vertices));
  }
}

void* PORT_STDCALL GrannyNewMeshBinding(const void* mesh, const void*, const void* toSkeleton) {
  const MeshData* data = client::RuntimeMesh(mesh);
  const SkeletonData* skeleton = client::RuntimeSkeleton(toSkeleton);
  auto* binding = new MeshBinding;
  if (data != nullptr && skeleton != nullptr) {
    binding->boneIndices = BindMesh(*data, *skeleton);
  } else {
    binding->boneIndices.push_back(0);
  }
  return binding;
}

void PORT_STDCALL GrannyFreeMeshBinding(void* binding) {
  delete static_cast<MeshBinding*>(binding);
}

const std::int32_t* PORT_STDCALL GrannyGetMeshBindingToBoneIndices(const void* binding) {
  static const std::int32_t zero = 0;
  const auto* data = static_cast<const MeshBinding*>(binding);
  return data != nullptr && !data->boneIndices.empty() ? data->boneIndices.data() : &zero;
}

// Position + normal deformation into PNT332, the only kind the client asks for.
void* PORT_STDCALL GrannyNewMeshDeformer(const void* inputLayout, const void*, std::int32_t) {
  return inputLayout != nullptr ? new MeshDeformer : nullptr;
}

void PORT_STDCALL GrannyFreeMeshDeformer(void* deformer) {
  delete static_cast<MeshDeformer*>(deformer);
}

void PORT_STDCALL GrannyDeformVertices(const void* deformer, const std::int32_t* boneIndices, const float* matrices,
                                       std::int32_t vertexCount, const void* source, void* destination) {
  if (deformer == nullptr || boneIndices == nullptr || matrices == nullptr || source == nullptr || destination == nullptr) {
    return;
  }
  DeformVertices(*static_cast<const MeshData*>(source), boneIndices, matrices, vertexCount, static_cast<Pnt332Vertex*>(destination));
}

// --- time ------------------------------------------------------------------------------------------

PortGrannyClock PORT_STDCALL GrannyGetSystemSeconds() {
  const auto ticks = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
  PortGrannyClock clock{};
  clock.data[0] = static_cast<std::uint32_t>(ticks);
  clock.data[1] = static_cast<std::uint32_t>(ticks >> 32);
  return clock;
}

float PORT_STDCALL GrannyGetSecondsElapsed(const PortGrannyClock* start, const PortGrannyClock* end) {
  if (start == nullptr || end == nullptr) {
    return 0.0f;
  }
  const std::uint64_t from = start->data[0] | (static_cast<std::uint64_t>(start->data[1]) << 32);
  const std::uint64_t to = end->data[0] | (static_cast<std::uint64_t>(end->data[1]) << 32);
  return static_cast<float>(static_cast<double>(static_cast<std::int64_t>(to - from)) * 1e-9);
}

}  // extern "C"
