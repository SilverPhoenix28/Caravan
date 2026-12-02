// Client-layout Granny structures; see GrannyClientStructs.h.
#include "media/granny/GrannyClientStructs.h"

#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include "Resource/Models/GrannyModelResource.h"

namespace port::granny::client {
namespace {

// Each client structure comes first, so a pointer to it is a pointer to the
// wrapper (standard layout).
struct ClientTexture {
  granny_texture texture;
  TextureData* runtime;
};

struct ClientSkeleton {
  granny_skeleton skeleton;
  SkeletonData* runtime;
};

struct ClientMesh {
  granny_mesh mesh;
  MeshData* runtime;
};

struct ClientModel {
  granny_model model;
  ModelData* runtime;
};

struct ClientFile {
  granny_file_info info;
  std::vector<granny_texture*> textures;
  std::vector<granny_skeleton*> skeletons;
  std::vector<granny_model*> models;
  std::vector<granny_animation*> animations;
  std::vector<std::unique_ptr<ClientTexture>> ownedTextures;
  std::vector<std::unique_ptr<ClientSkeleton>> ownedSkeletons;
  std::vector<std::unique_ptr<ClientMesh>> ownedMeshes;
  std::vector<std::unique_ptr<ClientModel>> ownedModels;
  // Binding arrays of the meshes and models (kept out of the wrappers so
  // those stay standard layout).
  std::vector<std::unique_ptr<std::vector<granny_material_binding>>> materialBindings;
  std::vector<std::unique_ptr<std::vector<granny_model_mesh_binding>>> meshBindings;
};
static_assert(std::is_standard_layout_v<ClientTexture> && std::is_standard_layout_v<ClientSkeleton> &&
              std::is_standard_layout_v<ClientMesh> && std::is_standard_layout_v<ClientModel>);

}  // namespace

void* BuildFileInfo(FileData& data) {
  auto file = std::make_unique<ClientFile>();
  std::memset(&file->info, 0, sizeof(file->info));

  for (const auto& texture : data.textures) {
    auto client = std::make_unique<ClientTexture>();
    std::memset(&client->texture, 0, sizeof(client->texture));
    client->texture.fromFileName = texture->fromFileName.c_str();
    client->texture.textureType = texture->textureType;
    client->texture.width = texture->width;
    client->texture.height = texture->height;
    client->texture.encoding = texture->encoding;
    client->texture.subFormat = texture->subFormat;
    client->texture.layout.bytesPerPixel = texture->bytesPerPixel;
    for (int index = 0; index < 4; ++index) {
      client->texture.layout.shiftForComponent[index] = texture->shiftForComponent[index];
      client->texture.layout.bitsForComponent[index] = texture->bitsForComponent[index];
    }
    client->texture.imageCount = texture->imageCount;
    client->runtime = texture.get();
    texture->client = &client->texture;
    file->textures.push_back(&client->texture);
    file->ownedTextures.push_back(std::move(client));
  }

  for (const auto& skeleton : data.skeletons) {
    auto client = std::make_unique<ClientSkeleton>();
    std::memset(&client->skeleton, 0, sizeof(client->skeleton));
    client->skeleton.name = skeleton->name.c_str();
    client->skeleton.boneCount = static_cast<std::int32_t>(skeleton->bones.size());
    client->runtime = skeleton.get();
    skeleton->client = &client->skeleton;
    file->skeletons.push_back(&client->skeleton);
    file->ownedSkeletons.push_back(std::move(client));
  }

  for (const auto& mesh : data.meshes) {
    auto client = std::make_unique<ClientMesh>();
    std::memset(&client->mesh, 0, sizeof(client->mesh));
    client->runtime = mesh.get();
    auto& bindings = *file->materialBindings.emplace_back(std::make_unique<std::vector<granny_material_binding>>());
    for (MaterialData* material : mesh->materials) {
      granny_material_binding binding{};
      binding.material = reinterpret_cast<granny_material*>(material);
      bindings.push_back(binding);
    }
    client->mesh.name = mesh->name.c_str();
    client->mesh.materialBindingCount = static_cast<std::int32_t>(bindings.size());
    client->mesh.materialBindings = bindings.empty() ? nullptr : bindings.data();
    mesh->client = &client->mesh;
    file->ownedMeshes.push_back(std::move(client));
  }

  for (const auto& model : data.models) {
    auto client = std::make_unique<ClientModel>();
    std::memset(&client->model, 0, sizeof(client->model));
    client->runtime = model.get();
    auto& bindings = *file->meshBindings.emplace_back(std::make_unique<std::vector<granny_model_mesh_binding>>());
    for (MeshData* mesh : model->meshes) {
      granny_model_mesh_binding binding{};
      binding.mesh = static_cast<granny_mesh*>(mesh->client);
      bindings.push_back(binding);
    }
    client->model.name = model->name.c_str();
    client->model.skeleton = model->skeleton != nullptr ? static_cast<granny_skeleton*>(model->skeleton->client) : nullptr;
    // granny_transform: flags, position[3], orientation[4], scale/shear[9].
    const Transform& placement = model->initialPlacement;
    unsigned char* out = client->model.initialPlacement;
    std::memcpy(out, &placement.flags, 4);
    std::memcpy(out + 4, placement.position.data(), 12);
    std::memcpy(out + 16, placement.orientation.data(), 16);
    std::memcpy(out + 32, placement.scaleShear.data(), 36);
    client->model.meshBindingCount = static_cast<std::int32_t>(bindings.size());
    client->model.meshBindings = bindings.empty() ? nullptr : bindings.data();
    model->client = &client->model;
    file->models.push_back(&client->model);
    file->ownedModels.push_back(std::move(client));
  }

  for (const auto& animation : data.animations) {
    file->animations.push_back(reinterpret_cast<granny_animation*>(animation.get()));
  }

  granny_file_info& info = file->info;
  info.textureCount = static_cast<std::int32_t>(file->textures.size());
  info.textures = file->textures.empty() ? nullptr : file->textures.data();
  info.skeletonCount = static_cast<std::int32_t>(file->skeletons.size());
  info.skeletons = file->skeletons.empty() ? nullptr : file->skeletons.data();
  info.modelCount = static_cast<std::int32_t>(file->models.size());
  info.models = file->models.empty() ? nullptr : file->models.data();
  info.animationCount = static_cast<std::int32_t>(file->animations.size());
  info.animations = file->animations.empty() ? nullptr : file->animations.data();

  ClientFile* result = file.release();
  data.client = result;
  return &result->info;
}

void FreeFileInfo(FileData& data) {
  delete static_cast<ClientFile*>(data.client);
  data.client = nullptr;
}

TextureData* RuntimeTexture(const void* texture) {
  return texture != nullptr ? reinterpret_cast<const ClientTexture*>(texture)->runtime : nullptr;
}

SkeletonData* RuntimeSkeleton(const void* skeleton) {
  return skeleton != nullptr ? reinterpret_cast<const ClientSkeleton*>(skeleton)->runtime : nullptr;
}

MeshData* RuntimeMesh(const void* mesh) {
  return mesh != nullptr ? reinterpret_cast<const ClientMesh*>(mesh)->runtime : nullptr;
}

ModelData* RuntimeModel(const void* model) {
  return model != nullptr ? reinterpret_cast<const ClientModel*>(model)->runtime : nullptr;
}

}  // namespace port::granny::client
