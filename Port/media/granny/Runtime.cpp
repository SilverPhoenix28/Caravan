// The port's Granny runtime; see Runtime.h.
//
// Object layouts are read through the type trees inside the file (member
// names as in the Granny 2.1 exporter's files):
//   file info: Textures, Materials, Skeletons, Meshes, Models, TrackGroups,
//              Animations (arrays of references)
//   skeleton:  Name, Bones[] (Name, ParentIndex, Transform,
//              InverseWorldTransform[16])
//   mesh:      Name, PrimaryVertexData (Vertices: variant array),
//              PrimaryTopology (Groups[], Indices[] / Indices16[]),
//              MaterialBindings[] (Material), BoneBindings[] (BoneName)
//   model:     Name, Skeleton, InitialPlacement, MeshBindings[] (Mesh)
//   animation: Name, Duration, TimeStep, TrackGroups[] (Name,
//              TransformTracks[]: Name, PositionCurve, OrientationCurve,
//              ScaleShearCurve; curves: Degree, Knots[], Controls[])
//
// Curve sampling and pose composition follow granny-ro-js
// (https://github.com/stitchuuuu/granny-ro-js, MIT licence), which matches
// granny2.dll's poses to within 2e-6.
#include "media/granny/Runtime.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <map>

namespace port::granny {
namespace {

// --- reading ---------------------------------------------------------------------------

Transform ReadTransform(const Gr2File& file, Ref at) {
  Transform transform;
  if (at.IsNull()) {
    return transform;
  }
  transform.flags = file.U32(at);
  for (int index = 0; index < 3; ++index) transform.position[index] = file.F32(at + 4 + index * 4);
  for (int index = 0; index < 4; ++index) transform.orientation[index] = file.F32(at + 16 + index * 4);
  for (int index = 0; index < 9; ++index) transform.scaleShear[index] = file.F32(at + 32 + index * 4);
  return transform;
}

std::vector<float> ReadFloatArray(const Object& owner, std::string_view name) {
  std::vector<float> values;
  const std::int32_t count = owner.ArrayCount(name);
  const Object first = owner.ArrayElement(name, 0);
  if (count <= 0 || first.IsNull()) {
    return values;
  }
  values.resize(static_cast<std::size_t>(count));
  for (std::int32_t index = 0; index < count; ++index) {
    values[index] = owner.File()->F32(first.At() + static_cast<std::uint32_t>(index) * 4);
  }
  return values;
}

Curve ReadCurve(const Object& curveObject) {
  Curve curve;
  if (curveObject.IsNull()) {
    return curve;
  }
  curve.degree = curveObject.Int("Degree");
  curve.knots = ReadFloatArray(curveObject, "Knots");
  curve.controls = ReadFloatArray(curveObject, "Controls");
  if (!curve.knots.empty()) {
    curve.dimension = static_cast<std::int32_t>(curve.controls.size() / curve.knots.size());
  }
  return curve;
}

// Reads one numeric member of a vertex as floats (Real32 or normalized
// 8 / 16-bit integers).
void ReadVertexFloats(const Gr2File& file, const Member& member, Ref vertex, float* out, int count) {
  for (int index = 0; index < count; ++index) {
    if (index >= static_cast<int>(std::max<std::uint32_t>(member.arrayWidth, 1))) {
      out[index] = 0.0f;
      continue;
    }
    switch (member.type) {
      case MemberType::Real32: out[index] = file.F32(vertex + member.offset + index * 4); break;
      case MemberType::NormalUInt8:
      case MemberType::UInt8: out[index] = file.U8(vertex + member.offset + index) / 255.0f; break;
      case MemberType::BinormalInt8:
      case MemberType::Int8: out[index] = static_cast<std::int8_t>(file.U8(vertex + member.offset + index)) / 127.0f; break;
      case MemberType::NormalUInt16:
      case MemberType::UInt16: out[index] = file.U16(vertex + member.offset + index * 2) / 65535.0f; break;
      case MemberType::BinormalInt16:
      case MemberType::Int16: out[index] = static_cast<std::int16_t>(file.U16(vertex + member.offset + index * 2)) / 32767.0f; break;
      default: out[index] = 0.0f; break;
    }
  }
}

void ReadVertexBytes(const Gr2File& file, const Member& member, Ref vertex, std::uint8_t* out, int count) {
  for (int index = 0; index < count; ++index) {
    if (index >= static_cast<int>(std::max<std::uint32_t>(member.arrayWidth, 1))) {
      out[index] = 0;
      continue;
    }
    switch (member.type) {
      case MemberType::Int32:
      case MemberType::UInt32: out[index] = static_cast<std::uint8_t>(file.U32(vertex + member.offset + index * 4)); break;
      case MemberType::Int16:
      case MemberType::UInt16: out[index] = static_cast<std::uint8_t>(file.U16(vertex + member.offset + index * 2)); break;
      default: out[index] = file.U8(vertex + member.offset + index); break;
    }
  }
}

double SafeDivide(double numerator, double denominator) {
  return std::fabs(denominator) < 1e-12 ? 0.0 : numerator / denominator;
}

// First knot strictly after t (or the last one).
std::size_t KnotAfter(const std::vector<float>& knots, float t) {
  for (std::size_t index = 0; index < knots.size(); ++index) {
    if (knots[index] > t) {
      return index;
    }
  }
  return knots.empty() ? 0 : knots.size() - 1;
}

}  // namespace

// --- transforms ----------------------------------------------------------------------------

Matrix4 Transform::ToMatrix() const {
  const double x = orientation[0], y = orientation[1], z = orientation[2], w = orientation[3];
  const double xx = x * x, yy = y * y, zz = z * z, xy = x * y, xz = x * z, yz = y * z, wx = w * x, wy = w * y, wz = w * z;
  const double r[9] = {1 - 2 * (yy + zz), 2 * (xy - wz),     2 * (xz + wy),  //
                       2 * (xy + wz),     1 - 2 * (xx + zz), 2 * (yz - wx),  //
                       2 * (xz - wy),     2 * (yz + wx),     1 - 2 * (xx + yy)};
  const auto& s = scaleShear;
  // (rotation * scaleShear), stored transposed: rows are basis vectors.
  Matrix4 m{};
  for (int row = 0; row < 3; ++row) {
    for (int column = 0; column < 3; ++column) {
      const double value = r[row * 3 + 0] * s[0 * 3 + column] + r[row * 3 + 1] * s[1 * 3 + column] + r[row * 3 + 2] * s[2 * 3 + column];
      m[column * 4 + row] = static_cast<float>(value);
    }
  }
  m[3] = m[7] = m[11] = 0.0f;
  m[12] = position[0];
  m[13] = position[1];
  m[14] = position[2];
  m[15] = 1.0f;
  return m;
}

Matrix4 Multiply(const Matrix4& left, const Matrix4& right) {
  Matrix4 result{};
  for (int row = 0; row < 4; ++row) {
    for (int column = 0; column < 4; ++column) {
      result[row * 4 + column] = left[row * 4 + 0] * right[0 * 4 + column] + left[row * 4 + 1] * right[1 * 4 + column] +
                                 left[row * 4 + 2] * right[2 * 4 + column] + left[row * 4 + 3] * right[3 * 4 + column];
    }
  }
  return result;
}

// --- curves ----------------------------------------------------------------------------------

bool Curve::Sample(float t, float* out) const {
  if (Empty() || dimension <= 0) {
    return false;
  }
  const std::size_t controlCount = controls.size() / static_cast<std::size_t>(dimension);
  const auto control = [&](std::size_t index) { return controls.data() + std::min(index, controlCount - 1) * dimension; };
  const std::size_t knotCount = knots.size();
  std::vector<double> value(static_cast<std::size_t>(dimension), 0.0);
  if (degree <= 0 || knotCount == 1) {
    const float* c = control(KnotAfter(knots, t));
    for (int d = 0; d < dimension; ++d) value[d] = c[d];
  } else {
    const std::size_t after = std::min(KnotAfter(knots, t), knotCount - 1);
    const auto window = [&](int offset) {
      std::int64_t index = static_cast<std::int64_t>(after) - degree + offset;
      index = std::clamp<std::int64_t>(index, 0, static_cast<std::int64_t>(knotCount) - 1);
      return static_cast<std::size_t>(index);
    };
    if (degree == 1) {
      const double u0 = knots[window(0)], u1 = knots[window(1)];
      const double r = SafeDivide(t - u0, u1 - u0);
      const float* c0 = control(window(0));
      const float* c1 = control(window(1));
      for (int d = 0; d < dimension; ++d) value[d] = (1 - r) * c0[d] + r * c1[d];
    } else if (degree == 2) {
      const double u0 = knots[window(0)], u1 = knots[window(1)], u2 = knots[window(2)], u3 = knots[window(3)];
      const double a = SafeDivide(t - u1, u2 - u1);
      const double b = SafeDivide(t - u0, u2 - u0);
      const double s = SafeDivide(t - u1, u3 - u1);
      const double c = b + a - a * b;
      const double l = a * s;
      const double weights[3] = {1 - c, c - l, l};
      const float* c0 = control(window(0));
      const float* c1 = control(window(1));
      const float* c2 = control(window(2));
      for (int d = 0; d < dimension; ++d) value[d] = weights[0] * c0[d] + weights[1] * c1[d] + weights[2] * c2[d];
    } else {
      // Higher degrees do not occur in the Ragnarok files; take the control
      // point at the knot like the reference.
      const float* c = control(window(degree));
      for (int d = 0; d < dimension; ++d) value[d] = c[d];
    }
  }
  if (dimension == 4) {
    // Granny's one-step Newton renormalization of quaternions.
    const double lengthSquared = value[0] * value[0] + value[1] * value[1] + value[2] * value[2] + value[3] * value[3];
    const double factor = (3 - lengthSquared) * 0.5;
    for (int d = 0; d < 4; ++d) value[d] *= factor;
  }
  for (int d = 0; d < dimension; ++d) out[d] = static_cast<float>(value[d]);
  return true;
}

Transform TransformTrack::Sample(float t) const {
  Transform transform;
  float buffer[16];
  if (position.dimension == 3 && position.Sample(t, buffer)) {
    std::copy(buffer, buffer + 3, transform.position.begin());
  }
  if (orientation.dimension == 4 && orientation.Sample(t, buffer)) {
    std::copy(buffer, buffer + 4, transform.orientation.begin());
  }
  if (scaleShear.dimension == 9 && scaleShear.Sample(t, buffer)) {
    std::copy(buffer, buffer + 9, transform.scaleShear.begin());
  } else if (scaleShear.dimension == 3 && scaleShear.Sample(t, buffer)) {
    transform.scaleShear = {buffer[0], 0, 0, 0, buffer[1], 0, 0, 0, buffer[2]};
  }
  return transform;
}

// --- textures and materials -------------------------------------------------------------

const DecodedTexture* TextureData::Pixels() {
  if (!decoded && !decodeFailed) {
    std::string error;
    if (DecodeTexture(source, pixels, error)) {
      decoded = true;
    } else {
      decodeFailed = true;
    }
  }
  return decoded ? &pixels : nullptr;
}

TextureData* MaterialData::TextureByType(std::int32_t type, int depth) const {
  // Granny's material texture types: 2 = diffuse colour ("Diffuse Color" map).
  const char* usage = type == 2 ? "diffuse color" : nullptr;
  if (usage != nullptr && depth < 8) {
    for (const Map& map : maps) {
      std::string lower = map.usage;
      std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (lower == usage && map.material != nullptr) {
        if (map.material->texture != nullptr) {
          return map.material->texture;
        }
        if (TextureData* nested = map.material->TextureByType(type, depth + 1)) {
          return nested;
        }
      }
    }
  }
  return maps.empty() ? texture : nullptr;
}

// --- loading ---------------------------------------------------------------------------------

std::unique_ptr<FileData> FileData::Load(std::span<const std::uint8_t> bytes, std::string& error) {
  auto data = std::make_unique<FileData>();
  if (!data->file.Load(bytes, error) || !data->Build(error)) {
    return nullptr;
  }
  return data;
}

bool FileData::Build(std::string& error) {
  const Object root(&file, file.RootType(), file.RootObject());
  if (root.IsNull() || file.Members(file.RootType()).empty()) {
    error = "file without root object";
    return false;
  }

  std::map<Ref, TextureData*> textureByRef;
  std::map<Ref, MaterialData*> materialByRef;
  std::map<Ref, SkeletonData*> skeletonByRef;
  std::map<Ref, MeshData*> meshByRef;

  const auto texture = [&](const Object& object) -> TextureData* {
    if (object.IsNull()) return nullptr;
    if (auto found = textureByRef.find(object.At()); found != textureByRef.end()) return found->second;
    auto created = std::make_unique<TextureData>();
    created->fromFileName = object.String("FromFileName");
    created->textureType = object.Int("TextureType");
    created->width = object.Int("Width");
    created->height = object.Int("Height");
    created->encoding = object.Int("Encoding");
    created->subFormat = object.Int("SubFormat");
    const Object layout = object.Inline("Layout");
    created->bytesPerPixel = layout.Int("BytesPerPixel", 4);
    for (std::uint32_t index = 0; index < 4; ++index) {
      created->shiftForComponent[index] = static_cast<std::int32_t>(file.U32(layout.MemberAt("ShiftForComponent") + index * 4));
      created->bitsForComponent[index] = static_cast<std::int32_t>(file.U32(layout.MemberAt("BitsForComponent") + index * 4));
    }
    created->imageCount = object.ArrayCount("Images");
    created->source = object;
    TextureData* result = created.get();
    textures.push_back(std::move(created));
    textureByRef[object.At()] = result;
    return result;
  };

  // Materials reference each other through maps; resolve recursively.
  std::function<MaterialData*(const Object&, int)> material = [&](const Object& object, int depth) -> MaterialData* {
    if (object.IsNull() || depth > 8) return nullptr;
    if (auto found = materialByRef.find(object.At()); found != materialByRef.end()) return found->second;
    auto created = std::make_unique<MaterialData>();
    MaterialData* result = created.get();
    materials.push_back(std::move(created));
    materialByRef[object.At()] = result;
    result->name = object.String("Name");
    result->texture = texture(object.Reference("Texture"));
    for (std::int32_t index = 0; index < object.ArrayCount("Maps"); ++index) {
      const Object map = object.ArrayElement("Maps", index);
      result->maps.push_back(MaterialData::Map{map.String("Usage"), material(map.Reference("Map"), depth + 1)});
    }
    return result;
  };

  const auto skeleton = [&](const Object& object) -> SkeletonData* {
    if (object.IsNull()) return nullptr;
    if (auto found = skeletonByRef.find(object.At()); found != skeletonByRef.end()) return found->second;
    auto created = std::make_unique<SkeletonData>();
    created->name = object.String("Name");
    for (std::int32_t index = 0; index < object.ArrayCount("Bones"); ++index) {
      const Object boneObject = object.ArrayElement("Bones", index);
      Bone bone;
      bone.name = boneObject.String("Name");
      bone.parent = boneObject.Int("ParentIndex", -1);
      bone.local = ReadTransform(file, boneObject.MemberAt("Transform"));
      const Ref inverse = boneObject.MemberAt("InverseWorldTransform");
      for (std::uint32_t element = 0; element < 16; ++element) {
        bone.inverseWorld[element] = inverse.IsNull() ? ((element % 5) == 0 ? 1.0f : 0.0f) : file.F32(inverse + element * 4);
      }
      created->bones.push_back(std::move(bone));
    }
    SkeletonData* result = created.get();
    skeletons.push_back(std::move(created));
    skeletonByRef[object.At()] = result;
    return result;
  };

  const auto mesh = [&](const Object& object) -> MeshData* {
    if (object.IsNull()) return nullptr;
    if (auto found = meshByRef.find(object.At()); found != meshByRef.end()) return found->second;
    auto created = std::make_unique<MeshData>();
    created->name = object.String("Name");

    // Vertices: a variant array (type tree, count, data).
    const Object vertexData = object.Reference("PrimaryVertexData");
    if (const Member* verticesMember = vertexData.IsNull() ? nullptr : file.FindMember(vertexData.Type(), "Vertices");
        verticesMember != nullptr && verticesMember->type == MemberType::ReferenceToVariantArray) {
      const Ref at = vertexData.At() + verticesMember->offset;
      const Ref vertexType = file.ReadPointer(at);
      const std::int32_t count = file.I32(at + 4);
      const Ref first = file.ReadPointer(at + 8);
      const std::uint32_t stride = file.TypeSize(vertexType);
      const Member* position = file.FindMember(vertexType, "Position");
      const Member* normal = file.FindMember(vertexType, "Normal");
      const Member* uv = file.FindMember(vertexType, "TextureCoordinates0");
      const Member* weights = file.FindMember(vertexType, "BoneWeights");
      const Member* indices = file.FindMember(vertexType, "BoneIndices");
      created->rigid = weights == nullptr && indices == nullptr;
      if (count > 0 && !first.IsNull() && stride > 0) {
        created->vertices.resize(static_cast<std::size_t>(count));
        for (std::int32_t index = 0; index < count; ++index) {
          SourceVertex& vertex = created->vertices[index];
          const Ref v = first + static_cast<std::uint32_t>(index) * stride;
          if (position) ReadVertexFloats(file, *position, v, vertex.position.data(), 3);
          if (normal) ReadVertexFloats(file, *normal, v, vertex.normal.data(), 3);
          if (uv) ReadVertexFloats(file, *uv, v, vertex.uv.data(), 2);
          if (indices) ReadVertexBytes(file, *indices, v, vertex.boneIndices.data(), 4);
          if (weights) {
            ReadVertexFloats(file, *weights, v, vertex.boneWeights.data(), 4);
          } else {
            vertex.boneWeights = {1.0f, 0.0f, 0.0f, 0.0f};
          }
        }
      }
    }

    const Object topology = object.Reference("PrimaryTopology");
    for (std::int32_t index = 0; index < topology.ArrayCount("Groups"); ++index) {
      const Object group = topology.ArrayElement("Groups", index);
      created->groups.push_back(TriangleGroup{group.Int("MaterialIndex"), group.Int("TriFirst"), group.Int("TriCount")});
    }
    if (const std::int32_t count = topology.ArrayCount("Indices"); count > 0) {
      const Object first = topology.ArrayElement("Indices", 0);
      for (std::int32_t index = 0; index < count && !first.IsNull(); ++index) {
        created->indices.push_back(file.U32(first.At() + static_cast<std::uint32_t>(index) * 4));
      }
    } else if (const std::int32_t count16 = topology.ArrayCount("Indices16"); count16 > 0) {
      const Object first = topology.ArrayElement("Indices16", 0);
      for (std::int32_t index = 0; index < count16 && !first.IsNull(); ++index) {
        created->indices.push_back(file.U16(first.At() + static_cast<std::uint32_t>(index) * 2));
      }
    }
    if (created->groups.empty()) {
      created->groups.push_back(TriangleGroup{0, 0, static_cast<std::int32_t>(created->indices.size() / 3)});
    }
    for (std::int32_t index = 0; index < object.ArrayCount("MaterialBindings"); ++index) {
      created->materials.push_back(material(object.ArrayElement("MaterialBindings", index).Reference("Material"), 0));
    }
    for (std::int32_t index = 0; index < object.ArrayCount("BoneBindings"); ++index) {
      created->boneBindings.push_back(object.ArrayElement("BoneBindings", index).String("BoneName"));
    }
    MeshData* result = created.get();
    meshes.push_back(std::move(created));
    meshByRef[object.At()] = result;
    return result;
  };

  for (std::int32_t index = 0; index < root.ArrayCount("Textures"); ++index) texture(root.ReferenceElement("Textures", index));
  for (std::int32_t index = 0; index < root.ArrayCount("Materials"); ++index) material(root.ReferenceElement("Materials", index), 0);
  for (std::int32_t index = 0; index < root.ArrayCount("Skeletons"); ++index) skeleton(root.ReferenceElement("Skeletons", index));
  for (std::int32_t index = 0; index < root.ArrayCount("Meshes"); ++index) mesh(root.ReferenceElement("Meshes", index));
  for (std::int32_t index = 0; index < root.ArrayCount("Models"); ++index) {
    const Object object = root.ReferenceElement("Models", index);
    auto created = std::make_unique<ModelData>();
    created->name = object.String("Name");
    created->skeleton = skeleton(object.Reference("Skeleton"));
    created->initialPlacement = ReadTransform(file, object.MemberAt("InitialPlacement"));
    for (std::int32_t binding = 0; binding < object.ArrayCount("MeshBindings"); ++binding) {
      if (MeshData* bound = mesh(object.ArrayElement("MeshBindings", binding).Reference("Mesh"))) {
        created->meshes.push_back(bound);
      }
    }
    models.push_back(std::move(created));
  }
  for (std::int32_t index = 0; index < root.ArrayCount("Animations"); ++index) {
    const Object object = root.ReferenceElement("Animations", index);
    auto created = std::make_unique<AnimationData>();
    created->name = object.String("Name");
    created->duration = object.Float("Duration");
    created->timeStep = object.Float("TimeStep");
    for (std::int32_t group = 0; group < object.ArrayCount("TrackGroups"); ++group) {
      const Object groupObject = object.ReferenceElement("TrackGroups", group);
      TrackGroup trackGroup;
      trackGroup.name = groupObject.String("Name");
      for (std::int32_t track = 0; track < groupObject.ArrayCount("TransformTracks"); ++track) {
        const Object trackObject = groupObject.ArrayElement("TransformTracks", track);
        TransformTrack transformTrack;
        transformTrack.name = trackObject.String("Name");
        transformTrack.position = ReadCurve(trackObject.Inline("PositionCurve"));
        transformTrack.orientation = ReadCurve(trackObject.Inline("OrientationCurve"));
        transformTrack.scaleShear = ReadCurve(trackObject.Inline("ScaleShearCurve"));
        trackGroup.transformTracks.push_back(std::move(transformTrack));
      }
      created->trackGroups.push_back(std::move(trackGroup));
    }
    animations.push_back(std::move(created));
  }
  return true;
}

// --- animation ---------------------------------------------------------------------------

Control::Control(const AnimationData& animation, ModelInstance& owner, float startTime)
    : animation(animation), owner(owner), startTime(startTime) {
  // The track group for the model: same name, else the only / first one.
  for (const TrackGroup& group : animation.trackGroups) {
    if (group.name == owner.model.name) {
      trackGroup = &group;
      break;
    }
  }
  if (trackGroup == nullptr && !animation.trackGroups.empty()) {
    trackGroup = &animation.trackGroups.front();
  }
  const SkeletonData* skeleton = owner.model.skeleton;
  const std::size_t boneCount = skeleton != nullptr ? skeleton->bones.size() : 0;
  trackForBone.assign(boneCount, -1);
  if (trackGroup != nullptr) {
    for (std::size_t bone = 0; bone < boneCount; ++bone) {
      for (std::size_t track = 0; track < trackGroup->transformTracks.size(); ++track) {
        if (trackGroup->transformTracks[track].name == skeleton->bones[bone].name) {
          trackForBone[bone] = static_cast<std::int32_t>(track);
          break;
        }
      }
    }
  }
}

float Control::LocalClock() const {
  return owner.clock - startTime;
}

float Control::SampleTime() const {
  const float duration = animation.duration;
  const float local = LocalClock();
  if (duration <= 0.0f || local <= 0.0f) {
    return 0.0f;
  }
  if (loopCount > 0 && local >= duration * static_cast<float>(loopCount)) {
    return duration;
  }
  return std::fmod(local, duration);
}

float Control::DurationLeft() const {
  if (loopCount <= 0) {
    return 1.0e30f;  // loops forever
  }
  return animation.duration * static_cast<float>(loopCount) - LocalClock();
}

ModelInstance::~ModelInstance() {
  for (Control* control : controls) {
    delete control;
  }
}

Control* ModelInstance::Play(const AnimationData& animation, float startTime) {
  auto* control = new Control(animation, *this, startTime);
  controls.push_back(control);
  return control;
}

void ModelInstance::Free(Control* control) {
  const auto found = std::find(controls.begin(), controls.end(), control);
  if (found != controls.end()) {
    controls.erase(found);
    delete control;
  }
}

void SampleModelAnimations(const ModelInstance& instance, std::int32_t firstBone, std::int32_t boneCount, LocalPose& pose) {
  const SkeletonData* skeleton = instance.model.skeleton;
  if (skeleton == nullptr) {
    return;
  }
  const std::int32_t end = std::min<std::int32_t>(firstBone + boneCount, static_cast<std::int32_t>(skeleton->bones.size()));
  if (static_cast<std::int32_t>(pose.transforms.size()) < end) {
    pose.transforms.resize(static_cast<std::size_t>(end));
  }
  for (std::int32_t bone = std::max(firstBone, 0); bone < end; ++bone) {
    // Weighted sum of the active controls that animate this bone (all weights
    // are 1), quaternions aligned to the first contribution.
    double position[3] = {0, 0, 0};
    double orientation[4] = {0, 0, 0, 0};
    double scaleShear[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    int contributions = 0;
    Transform single;
    for (const Control* control : instance.controls) {
      if (!control->active || control->trackGroup == nullptr || bone >= static_cast<std::int32_t>(control->trackForBone.size())) {
        continue;
      }
      const std::int32_t track = control->trackForBone[bone];
      if (track < 0) {
        continue;
      }
      const Transform sampled = control->trackGroup->transformTracks[track].Sample(control->SampleTime());
      if (contributions == 0) {
        single = sampled;
      }
      double sign = 1.0;
      if (contributions > 0) {
        const double dot = orientation[0] * sampled.orientation[0] + orientation[1] * sampled.orientation[1] +
                           orientation[2] * sampled.orientation[2] + orientation[3] * sampled.orientation[3];
        sign = dot < 0.0 ? -1.0 : 1.0;
      }
      for (int index = 0; index < 3; ++index) position[index] += sampled.position[index];
      for (int index = 0; index < 4; ++index) orientation[index] += sign * sampled.orientation[index];
      for (int index = 0; index < 9; ++index) scaleShear[index] += sampled.scaleShear[index];
      ++contributions;
    }
    if (contributions == 0) {
      pose.transforms[bone] = skeleton->bones[bone].local;
    } else if (contributions == 1) {
      pose.transforms[bone] = single;
    } else {
      Transform blended;
      for (int index = 0; index < 3; ++index) blended.position[index] = static_cast<float>(position[index] / contributions);
      const double length = std::sqrt(orientation[0] * orientation[0] + orientation[1] * orientation[1] +
                                      orientation[2] * orientation[2] + orientation[3] * orientation[3]);
      for (int index = 0; index < 4; ++index) {
        blended.orientation[index] = static_cast<float>(length > 0.0 ? orientation[index] / length : (index == 3 ? 1.0 : 0.0));
      }
      for (int index = 0; index < 9; ++index) blended.scaleShear[index] = static_cast<float>(scaleShear[index] / contributions);
      pose.transforms[bone] = blended;
    }
  }
}

void BuildWorldPose(const SkeletonData& skeleton, std::int32_t firstBone, std::int32_t boneCount, const LocalPose& local,
                    const float* offset, WorldPose& world) {
  const std::int32_t total = static_cast<std::int32_t>(skeleton.bones.size());
  if (static_cast<std::int32_t>(world.world.size()) < total) {
    world.world.resize(static_cast<std::size_t>(total));
    world.composite.resize(static_cast<std::size_t>(total));
  }
  Matrix4 offsetMatrix{};
  if (offset != nullptr) {
    std::copy(offset, offset + 16, offsetMatrix.begin());
  }
  const std::int32_t end = std::min(firstBone + boneCount, total);
  for (std::int32_t bone = std::max(firstBone, 0); bone < end; ++bone) {
    const Matrix4 matrix = bone < static_cast<std::int32_t>(local.transforms.size()) ? local.transforms[bone].ToMatrix()
                                                                                      : skeleton.bones[bone].local.ToMatrix();
    const std::int32_t parent = skeleton.bones[bone].parent;
    if (parent >= 0 && parent < bone) {
      world.world[bone] = Multiply(matrix, world.world[parent]);
    } else if (offset != nullptr) {
      world.world[bone] = Multiply(matrix, offsetMatrix);
    } else {
      world.world[bone] = matrix;
    }
    world.composite[bone] = Multiply(skeleton.bones[bone].inverseWorld, world.world[bone]);
  }
}

// --- meshes ---------------------------------------------------------------------------------

std::vector<std::int32_t> BindMesh(const MeshData& mesh, const SkeletonData& skeleton) {
  std::vector<std::int32_t> indices;
  indices.reserve(mesh.boneBindings.size());
  for (const std::string& name : mesh.boneBindings) {
    std::int32_t found = 0;
    for (std::size_t bone = 0; bone < skeleton.bones.size(); ++bone) {
      if (skeleton.bones[bone].name == name) {
        found = static_cast<std::int32_t>(bone);
        break;
      }
    }
    indices.push_back(found);
  }
  if (indices.empty()) {
    indices.push_back(0);
  }
  return indices;
}

void CopyVertices(const MeshData& mesh, Pnt332Vertex* out) {
  for (std::size_t index = 0; index < mesh.vertices.size(); ++index) {
    const SourceVertex& vertex = mesh.vertices[index];
    std::copy(vertex.position.begin(), vertex.position.end(), out[index].position);
    std::copy(vertex.normal.begin(), vertex.normal.end(), out[index].normal);
    std::copy(vertex.uv.begin(), vertex.uv.end(), out[index].uv);
  }
}

void DeformVertices(const MeshData& mesh, const std::int32_t* boneIndices, const float* composites, std::int32_t vertexCount,
                    Pnt332Vertex* out) {
  const std::int32_t count = std::min<std::int32_t>(vertexCount, static_cast<std::int32_t>(mesh.vertices.size()));
  const std::int32_t bindingCount = static_cast<std::int32_t>(std::max<std::size_t>(mesh.boneBindings.size(), 1));
  for (std::int32_t index = 0; index < count; ++index) {
    const SourceVertex& vertex = mesh.vertices[index];
    float position[3] = {0, 0, 0};
    float normal[3] = {0, 0, 0};
    for (int influence = 0; influence < 4; ++influence) {
      const float weight = vertex.boneWeights[influence];
      if (weight == 0.0f) {
        continue;
      }
      const std::int32_t binding = std::min<std::int32_t>(vertex.boneIndices[influence], bindingCount - 1);
      const float* m = composites + static_cast<std::size_t>(boneIndices[binding]) * 16;
      const auto& p = vertex.position;
      const auto& n = vertex.normal;
      for (int column = 0; column < 3; ++column) {
        position[column] += weight * (p[0] * m[0 * 4 + column] + p[1] * m[1 * 4 + column] + p[2] * m[2 * 4 + column] + m[3 * 4 + column]);
        normal[column] += weight * (n[0] * m[0 * 4 + column] + n[1] * m[1 * 4 + column] + n[2] * m[2 * 4 + column]);
      }
    }
    std::copy(position, position + 3, out[index].position);
    std::copy(normal, normal + 3, out[index].normal);
    std::copy(vertex.uv.begin(), vertex.uv.end(), out[index].uv);
  }
}

}  // namespace port::granny
