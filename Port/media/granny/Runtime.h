// The port's Granny runtime: the data and operations behind the Granny 2.1
// API calls the client makes (Port/stubs/GrannyApi.cpp), without granny2.dll.
//
// A loaded file is turned into plain C++ objects at load time (textures,
// materials, skeletons, meshes, models, animations), so the file sections
// can be "freed" at any point like the original allows. Animation follows
// Granny's model: a model instance owns controls (one per played animation),
// each with a start time on the instance's clock and a loop count; sampling
// blends the active controls into a local pose, BuildWorldPose turns that into
// world and composite (skinning) matrices, DeformVertices skins meshes.
//
// Matrices are Granny's: 4x4 row-major, row vectors (v' = v * M), the
// translation in the last row.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "media/granny/Gr2File.h"
#include "media/granny/Texture.h"

namespace port::granny {

using Matrix4 = std::array<float, 16>;

// granny_transform: position, orientation (x, y, z, w), 3x3 scale/shear.
struct Transform {
  std::uint32_t flags = 0;
  std::array<float, 3> position{0.0f, 0.0f, 0.0f};
  std::array<float, 4> orientation{0.0f, 0.0f, 0.0f, 1.0f};
  std::array<float, 9> scaleShear{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};

  Matrix4 ToMatrix() const;
};

struct TextureData {
  std::string fromFileName;
  std::int32_t textureType = 0;
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::int32_t encoding = 0;
  std::int32_t subFormat = 0;
  std::int32_t bytesPerPixel = 4;
  std::array<std::int32_t, 4> shiftForComponent{};
  std::array<std::int32_t, 4> bitsForComponent{};
  std::int32_t imageCount = 0;
  Object source;                 // for decoding on first use
  bool decoded = false;
  bool decodeFailed = false;
  DecodedTexture pixels;
  void* client = nullptr;        // the client-layout mirror (GrannyClientStructs.cpp)

  bool HasAlpha() const { return bitsForComponent[3] > 0; }
  // Decodes on first use; null if the texture cannot be decoded.
  const DecodedTexture* Pixels();
};

struct MaterialData {
  std::string name;
  TextureData* texture = nullptr;  // granny_material::Texture
  struct Map {
    std::string usage;
    MaterialData* material = nullptr;
  };
  std::vector<Map> maps;

  // GrannyGetMaterialTextureByType.
  TextureData* TextureByType(std::int32_t type, int depth = 0) const;
};

struct Bone {
  std::string name;
  std::int32_t parent = -1;
  Transform local;          // rest pose, relative to the parent
  Matrix4 inverseWorld{};   // inverse of the rest world matrix
};

struct SkeletonData {
  std::string name;
  std::vector<Bone> bones;
  void* client = nullptr;
};

// Source vertex of a mesh, whatever the file's vertex type.
struct SourceVertex {
  std::array<float, 3> position{};
  std::array<float, 3> normal{};
  std::array<float, 2> uv{};
  std::array<std::uint8_t, 4> boneIndices{};
  std::array<float, 4> boneWeights{};  // 0..1
};

// granny_tri_material_group, as the client reads it.
struct TriangleGroup {
  std::int32_t materialIndex = 0;
  std::int32_t triangleFirst = 0;
  std::int32_t triangleCount = 0;
};

struct MeshData {
  std::string name;
  bool rigid = true;                   // no per-vertex bone weights
  std::vector<SourceVertex> vertices;
  std::vector<std::uint32_t> indices;
  std::vector<TriangleGroup> groups;
  std::vector<std::string> boneBindings;  // names of the bones the vertices index
  std::vector<MaterialData*> materials;
  void* client = nullptr;
};

struct ModelData {
  std::string name;
  SkeletonData* skeleton = nullptr;
  Transform initialPlacement;
  std::vector<MeshData*> meshes;
  void* client = nullptr;
};

// A B-spline curve in Granny 2.1's form: one knot per control point.
struct Curve {
  std::int32_t degree = 0;
  std::int32_t dimension = 0;
  std::vector<float> knots;
  std::vector<float> controls;  // knots.size() * dimension

  bool Empty() const { return knots.empty() || controls.empty(); }
  // Samples at time `t`; false if the curve is empty.
  bool Sample(float t, float* out) const;
};

struct TransformTrack {
  std::string name;
  Curve position;
  Curve orientation;
  Curve scaleShear;

  // The local transform at `t`. An empty curve gives the identity value for
  // its part (zero position, identity orientation / scale).
  Transform Sample(float t) const;
};

struct TrackGroup {
  std::string name;
  std::vector<TransformTrack> transformTracks;
};

struct AnimationData {
  std::string name;
  float duration = 0.0f;
  float timeStep = 0.0f;
  std::vector<TrackGroup> trackGroups;
};

// Everything a .gr2 file defines.
class FileData {
 public:
  static std::unique_ptr<FileData> Load(std::span<const std::uint8_t> bytes, std::string& error);

  Gr2File file;
  std::vector<std::unique_ptr<TextureData>> textures;
  std::vector<std::unique_ptr<MaterialData>> materials;
  std::vector<std::unique_ptr<SkeletonData>> skeletons;
  std::vector<std::unique_ptr<MeshData>> meshes;
  std::vector<std::unique_ptr<ModelData>> models;
  std::vector<std::unique_ptr<AnimationData>> animations;
  void* client = nullptr;  // granny_file_info mirror

 private:
  bool Build(std::string& error);
};

class ModelInstance;

class Control {
 public:
  Control(const AnimationData& animation, ModelInstance& owner, float startTime);

  float LocalClock() const;
  // Time inside the animation for the current clock (loops wrap, a finished
  // control holds its last frame).
  float SampleTime() const;
  float DurationLeft() const;

  const AnimationData& animation;
  ModelInstance& owner;
  float startTime;
  std::int32_t loopCount = 1;
  bool active = true;
  const TrackGroup* trackGroup = nullptr;
  std::vector<std::int32_t> trackForBone;  // per skeleton bone, -1: none
};

class ModelInstance {
 public:
  explicit ModelInstance(const ModelData& model) : model(model) {}
  ~ModelInstance();

  Control* Play(const AnimationData& animation, float startTime);
  void Free(Control* control);

  const ModelData& model;
  float clock = 0.0f;
  std::vector<Control*> controls;
};

struct LocalPose {
  std::vector<Transform> transforms;
};

struct WorldPose {
  std::vector<Matrix4> world;
  std::vector<Matrix4> composite;
};

// GrannySampleModelAnimations.
void SampleModelAnimations(const ModelInstance& instance, std::int32_t firstBone, std::int32_t boneCount, LocalPose& pose);
// GrannyBuildWorldPose (offset: optional 4x4 for root bones).
void BuildWorldPose(const SkeletonData& skeleton, std::int32_t firstBone, std::int32_t boneCount, const LocalPose& local,
                    const float* offset, WorldPose& world);

// Granny's PNT332 vertex, the client's render format.
struct Pnt332Vertex {
  float position[3];
  float normal[3];
  float uv[2];
};
static_assert(sizeof(Pnt332Vertex) == 32);

// GrannyDeformVertices with position + normal deformation: `boneIndices`
// maps the mesh's bone bindings to skeleton bones, `composites` holds a 4x4
// per skeleton bone.
void DeformVertices(const MeshData& mesh, const std::int32_t* boneIndices, const float* composites, std::int32_t vertexCount,
                    Pnt332Vertex* out);
// GrannyCopyMeshVertices to PNT332.
void CopyVertices(const MeshData& mesh, Pnt332Vertex* out);

// GrannyNewMeshBinding: mesh bone-binding index -> skeleton bone index.
std::vector<std::int32_t> BindMesh(const MeshData& mesh, const SkeletonData& skeleton);

Matrix4 Multiply(const Matrix4& left, const Matrix4& right);  // row vectors: left then right

}  // namespace port::granny
