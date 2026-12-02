// Bridge between the port's Granny runtime (Runtime.h) and the structures
// the client reads directly: granny_file_info, granny_texture,
// granny_skeleton, granny_model, granny_mesh (declared in the client's
// Resource/Models/GrannyModelResource.h).
//
// Implemented in GrannyClientStructs.cpp, which includes the client header;
// GrannyApi.cpp cannot (the header declares the API __declspec(dllimport),
// and MSVC refuses definitions of dllimport functions), so this interface
// uses void* for the client types.
//
// Every client structure is allocated with a pointer back to its runtime
// object; Runtime*() recovers it. Opaque client types (granny_material,
// granny_animation, granny_model_instance, ...) point at runtime objects
// directly and need no bridge.
#pragma once

#include "media/granny/Runtime.h"

namespace port::granny::client {

// Builds the client-layout structures of a loaded file (stored in the
// runtime objects' `client` fields). Returns the granny_file_info.
void* BuildFileInfo(FileData& data);
// Frees what BuildFileInfo allocated.
void FreeFileInfo(FileData& data);

TextureData* RuntimeTexture(const void* texture);
SkeletonData* RuntimeSkeleton(const void* skeleton);
MeshData* RuntimeMesh(const void* mesh);
ModelData* RuntimeModel(const void* model);

}  // namespace port::granny::client
