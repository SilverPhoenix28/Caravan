// The port's Direct3D 9: IDirect3D9Ex, IDirect3DDevice9Ex, IDirect3DTexture9
// and IDirect3DSurface9 on Vulkan (VkBackend).
//
// Only what the client's renderer (Source/Render/DX9, Render/Device) uses is
// implemented: fixed-function drawing of pretransformed vertices with user
// pointers (DrawPrimitiveUP / DrawIndexedPrimitiveUP), render / texture-stage /
// sampler states, textures and plain surfaces in the client's formats, render
// targets, StretchRect / UpdateSurface / GetRenderTargetData / ColorFill and
// GetDC. Every other method logs PORT_TODO once and returns
// D3DERR_INVALIDCALL.
//
// Windows compiles these classes against the Windows SDK's d3d9.h (they are
// handed to the client as the real interfaces); Linux uses the port's
// declaration of the same interfaces (Port/compat/linux/d3d9.h).
//
// Surfaces keep their pixels in system memory in their Direct3D format, which
// is what LockRect and GetDC expose. Textures are uploaded to a BGRA8 VkImage
// when they are next drawn after a change; render targets live on the GPU and
// are read back when locked.
#pragma once

#include <windows.h>

#include <d3d9.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "platform/DisplayModes.h"
#include "render/d3d9/VkBackend.h"

#ifndef STDMETHODCALLTYPE
#define STDMETHODCALLTYPE
#endif

namespace port::d3d9vk {

class Device9;
class Texture9;

// Bytes per pixel of a supported format, 0 for others.
UINT BytesPerPixel(D3DFORMAT format);
// Converts `count` pixels between a Direct3D format and BGRA8.
void ToBgra(D3DFORMAT format, const void* source, std::uint32_t* destination, UINT count);
void FromBgra(D3DFORMAT format, const std::uint32_t* source, void* destination, UINT count);
// D3DCOLOR (A8R8G8B8) in a format's bit layout.
std::uint32_t PackColor(D3DFORMAT format, D3DCOLOR color);
// Capabilities the device reports (GetDeviceCaps on both interfaces).
void FillCaps(D3DCAPS9* caps, UINT maxTextureSize);

// --- surfaces --------------------------------------------------------------------------

class Surface9 final : public IDirect3DSurface9 {
 public:
  // A standalone surface (offscreen plain, render target, depth stencil).
  Surface9(Device9* device, UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool);
  // A level of a texture; reference counting goes to the texture.
  Surface9(Device9* device, Texture9* container, UINT level, UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool);
  ~Surface9();

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;
  // IDirect3DResource9
  HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** device) override;
  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, CONST void* data, DWORD size, DWORD flags) override;
  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID guid, void* data, DWORD* size) override;
  HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID guid) override;
  DWORD STDMETHODCALLTYPE SetPriority(DWORD priority) override;
  DWORD STDMETHODCALLTYPE GetPriority() override;
  void STDMETHODCALLTYPE PreLoad() override;
  D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override;
  // IDirect3DSurface9
  HRESULT STDMETHODCALLTYPE GetContainer(REFIID riid, void** container) override;
  HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC* description) override;
  HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT* locked, CONST RECT* rect, DWORD flags) override;
  HRESULT STDMETHODCALLTYPE UnlockRect() override;
  HRESULT STDMETHODCALLTYPE GetDC(HDC* dc) override;
  HRESULT STDMETHODCALLTYPE ReleaseDC(HDC dc) override;

  // Port side.
  const D3DSURFACE_DESC& Desc() const { return desc_; }
  bool IsRenderTarget() const { return (desc_.Usage & D3DUSAGE_RENDERTARGET) != 0; }
  bool IsDepth() const { return (desc_.Usage & D3DUSAGE_DEPTHSTENCIL) != 0; }
  std::uint8_t* Memory() { return memory_.data(); }
  UINT Pitch() const { return pitch_; }
  // GPU image of this surface (created on demand; null for system memory).
  GpuImage* Image();
  // Pushes CPU changes to the GPU image before the GPU reads or writes it.
  void SyncToGpu();
  // Pulls GPU contents into memory before the CPU reads them (render targets).
  void SyncToCpu();
  // The GPU wrote the image: memory is stale until SyncToCpu.
  void MarkGpuWritten() { cpuValid_ = false; }
  // The CPU wrote memory: the GPU image is stale until SyncToGpu.
  void MarkCpuWritten() { cpuValid_ = true; gpuDirty_ = true; }

 private:
  void Allocate();

  Device9* device_;
  Texture9* container_ = nullptr;
  UINT level_ = 0;
  D3DSURFACE_DESC desc_{};
  std::vector<std::uint8_t> memory_;
  UINT pitch_ = 0;
  GpuImage* image_ = nullptr;  // standalone surfaces only
  std::atomic<ULONG> references_{1};
  bool cpuValid_ = true;
  bool gpuDirty_ = false;
  DWORD lockFlags_ = 0;
  // GetDC state.
  HDC dc_ = nullptr;
  HBITMAP dib_ = nullptr;
  HGDIOBJ previousBitmap_ = nullptr;
  void* dibBits_ = nullptr;
};

// --- textures --------------------------------------------------------------------------

class Texture9 final : public IDirect3DTexture9 {
 public:
  Texture9(Device9* device, UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool);
  ~Texture9();

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;
  // IDirect3DResource9
  HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** device) override;
  HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, CONST void* data, DWORD size, DWORD flags) override;
  HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID guid, void* data, DWORD* size) override;
  HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID guid) override;
  DWORD STDMETHODCALLTYPE SetPriority(DWORD priority) override;
  DWORD STDMETHODCALLTYPE GetPriority() override;
  void STDMETHODCALLTYPE PreLoad() override;
  D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override;
  // IDirect3DBaseTexture9
  DWORD STDMETHODCALLTYPE SetLOD(DWORD lod) override;
  DWORD STDMETHODCALLTYPE GetLOD() override;
  DWORD STDMETHODCALLTYPE GetLevelCount() override;
  HRESULT STDMETHODCALLTYPE SetAutoGenFilterType(D3DTEXTUREFILTERTYPE filter) override;
  D3DTEXTUREFILTERTYPE STDMETHODCALLTYPE GetAutoGenFilterType() override;
  void STDMETHODCALLTYPE GenerateMipSubLevels() override;
  // IDirect3DTexture9
  HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DSURFACE_DESC* description) override;
  HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT level, IDirect3DSurface9** surface) override;
  HRESULT STDMETHODCALLTYPE LockRect(UINT level, D3DLOCKED_RECT* locked, CONST RECT* rect, DWORD flags) override;
  HRESULT STDMETHODCALLTYPE UnlockRect(UINT level) override;
  HRESULT STDMETHODCALLTYPE AddDirtyRect(CONST RECT* rect) override;

  // Port side.
  Surface9* Level(UINT level) { return level < levels_.size() ? levels_[level].get() : nullptr; }
  UINT LevelCount() const { return static_cast<UINT>(levels_.size()); }
  // The GPU image of level 0 (mip levels are not used on the GPU), null for
  // system-memory textures.
  GpuImage* Image();
  // Uploads pending changes; returns the image to sample.
  GpuImage* PrepareForSampling();

 private:
  Device9* device_;
  D3DPOOL pool_;
  DWORD usage_;
  std::vector<std::unique_ptr<Surface9>> levels_;
  GpuImage* image_ = nullptr;
  std::atomic<ULONG> references_{1};
};

// --- device ------------------------------------------------------------------------------

class Direct3D9;

class Device9 final : public IDirect3DDevice9Ex {
 public:
  Device9(Direct3D9* parent, HWND window, const D3DPRESENT_PARAMETERS& parameters);
  ~Device9();

  VkBackend& Backend() { return *backend_; }
  std::recursive_mutex& Mutex() { return mutex_; }
  void ResourceReleased(GpuImage* image);
  // Resources keep the device alive with a private count (so the device can
  // own its back buffer without a reference cycle). The device is deleted
  // once both counts are zero.
  void AddPrivateReference() { ++privateReferences_; }
  void ReleasePrivateReference();

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;
  // IDirect3DDevice9
  HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override;
  UINT STDMETHODCALLTYPE GetAvailableTextureMem() override;
  HRESULT STDMETHODCALLTYPE EvictManagedResources() override;
  HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9** direct3D) override;
  HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9* caps) override;
  HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT swapChain, D3DDISPLAYMODE* mode) override;
  HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) override;
  HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT x, UINT y, IDirect3DSurface9* bitmap) override;
  void STDMETHODCALLTYPE SetCursorPosition(int x, int y, DWORD flags) override;
  BOOL STDMETHODCALLTYPE ShowCursor(BOOL show) override;
  HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* parameters, IDirect3DSwapChain9** swapChain) override;
  HRESULT STDMETHODCALLTYPE GetSwapChain(UINT index, IDirect3DSwapChain9** swapChain) override;
  UINT STDMETHODCALLTYPE GetNumberOfSwapChains() override;
  HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS* parameters) override;
  HRESULT STDMETHODCALLTYPE Present(CONST RECT* source, CONST RECT* destination, HWND window, CONST RGNDATA* dirty) override;
  HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT swapChain, UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface9** surface) override;
  HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT swapChain, D3DRASTER_STATUS* status) override;
  HRESULT STDMETHODCALLTYPE SetDialogBoxMode(BOOL enable) override;
  void STDMETHODCALLTYPE SetGammaRamp(UINT swapChain, DWORD flags, CONST D3DGAMMARAMP* ramp) override;
  void STDMETHODCALLTYPE GetGammaRamp(UINT swapChain, D3DGAMMARAMP* ramp) override;
  HRESULT STDMETHODCALLTYPE CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                          IDirect3DTexture9** texture, HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format,
                                                D3DPOOL pool, IDirect3DVolumeTexture9** texture, HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                              IDirect3DCubeTexture9** texture, HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** buffer,
                                               HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** buffer,
                                              HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample,
                                               DWORD quality, BOOL lockable, IDirect3DSurface9** surface, HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample,
                                                      DWORD quality, BOOL discard, IDirect3DSurface9** surface, HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9* source, CONST RECT* sourceRect, IDirect3DSurface9* destination,
                                          CONST POINT* destinationPoint) override;
  HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9* source, IDirect3DBaseTexture9* destination) override;
  HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9* renderTarget, IDirect3DSurface9* destination) override;
  HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT swapChain, IDirect3DSurface9* destination) override;
  HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9* source, CONST RECT* sourceRect, IDirect3DSurface9* destination,
                                        CONST RECT* destinationRect, D3DTEXTUREFILTERTYPE filter) override;
  HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9* surface, CONST RECT* rect, D3DCOLOR color) override;
  HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool,
                                                        IDirect3DSurface9** surface, HANDLE* shared) override;
  HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD index, IDirect3DSurface9* surface) override;
  HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD index, IDirect3DSurface9** surface) override;
  HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9* surface) override;
  HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9** surface) override;
  HRESULT STDMETHODCALLTYPE BeginScene() override;
  HRESULT STDMETHODCALLTYPE EndScene() override;
  HRESULT STDMETHODCALLTYPE Clear(DWORD count, CONST D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override;
  HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE state, CONST D3DMATRIX* matrix) override;
  HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* matrix) override;
  HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE state, CONST D3DMATRIX* matrix) override;
  HRESULT STDMETHODCALLTYPE SetViewport(CONST D3DVIEWPORT9* viewport) override;
  HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9* viewport) override;
  HRESULT STDMETHODCALLTYPE SetMaterial(CONST D3DMATERIAL9* material) override;
  HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9* material) override;
  HRESULT STDMETHODCALLTYPE SetLight(DWORD index, CONST D3DLIGHT9* light) override;
  HRESULT STDMETHODCALLTYPE GetLight(DWORD index, D3DLIGHT9* light) override;
  HRESULT STDMETHODCALLTYPE LightEnable(DWORD index, BOOL enable) override;
  HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD index, BOOL* enable) override;
  HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD index, CONST float* plane) override;
  HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD index, float* plane) override;
  HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE state, DWORD value) override;
  HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE state, DWORD* value) override;
  HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9** block) override;
  HRESULT STDMETHODCALLTYPE BeginStateBlock() override;
  HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9** block) override;
  HRESULT STDMETHODCALLTYPE SetClipStatus(CONST D3DCLIPSTATUS9* status) override;
  HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS9* status) override;
  HRESULT STDMETHODCALLTYPE GetTexture(DWORD stage, IDirect3DBaseTexture9** texture) override;
  HRESULT STDMETHODCALLTYPE SetTexture(DWORD stage, IDirect3DBaseTexture9* texture) override;
  HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) override;
  HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) override;
  HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* value) override;
  HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) override;
  HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD* passes) override;
  HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT palette, CONST PALETTEENTRY* entries) override;
  HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT palette, PALETTEENTRY* entries) override;
  HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT palette) override;
  HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT* palette) override;
  HRESULT STDMETHODCALLTYPE SetScissorRect(CONST RECT* rect) override;
  HRESULT STDMETHODCALLTYPE GetScissorRect(RECT* rect) override;
  HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL software) override;
  BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing() override;
  HRESULT STDMETHODCALLTYPE SetNPatchMode(float segments) override;
  float STDMETHODCALLTYPE GetNPatchMode() override;
  HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE type, UINT startVertex, UINT primitives) override;
  HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT baseVertex, UINT minIndex, UINT vertices, UINT startIndex,
                                                 UINT primitives) override;
  HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primitives, CONST void* data, UINT stride) override;
  HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT primitives,
                                                   CONST void* indices, D3DFORMAT indexFormat, CONST void* data, UINT stride) override;
  HRESULT STDMETHODCALLTYPE ProcessVertices(UINT sourceStart, UINT destinationIndex, UINT count, IDirect3DVertexBuffer9* destination,
                                            IDirect3DVertexDeclaration9* declaration, DWORD flags) override;
  HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(CONST D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** declaration) override;
  HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration) override;
  HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9** declaration) override;
  HRESULT STDMETHODCALLTYPE SetFVF(DWORD fvf) override;
  HRESULT STDMETHODCALLTYPE GetFVF(DWORD* fvf) override;
  HRESULT STDMETHODCALLTYPE CreateVertexShader(CONST DWORD* function, IDirect3DVertexShader9** shader) override;
  HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9* shader) override;
  HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9** shader) override;
  HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT start, CONST float* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT start, float* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT start, CONST int* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT start, int* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT start, CONST BOOL* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT start, BOOL* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE SetStreamSource(UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride) override;
  HRESULT STDMETHODCALLTYPE GetStreamSource(UINT stream, IDirect3DVertexBuffer9** buffer, UINT* offset, UINT* stride) override;
  HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT stream, UINT setting) override;
  HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT stream, UINT* setting) override;
  HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9* indices) override;
  HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9** indices) override;
  HRESULT STDMETHODCALLTYPE CreatePixelShader(CONST DWORD* function, IDirect3DPixelShader9** shader) override;
  HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9* shader) override;
  HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9** shader) override;
  HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT start, CONST float* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT start, float* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT start, CONST int* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT start, int* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT start, CONST BOOL* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT start, BOOL* data, UINT count) override;
  HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT handle, CONST float* segments, CONST D3DRECTPATCH_INFO* info) override;
  HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT handle, CONST float* segments, CONST D3DTRIPATCH_INFO* info) override;
  HRESULT STDMETHODCALLTYPE DeletePatch(UINT handle) override;
  HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** query) override;
  // IDirect3DDevice9Ex
  HRESULT STDMETHODCALLTYPE SetConvolutionMonoKernel(UINT width, UINT height, float* rows, float* columns) override;
  HRESULT STDMETHODCALLTYPE ComposeRects(IDirect3DSurface9* source, IDirect3DSurface9* destination, IDirect3DVertexBuffer9* sourceRects,
                                         UINT count, IDirect3DVertexBuffer9* destinationRects, D3DCOMPOSERECTSOP operation, int x,
                                         int y) override;
  HRESULT STDMETHODCALLTYPE PresentEx(CONST RECT* source, CONST RECT* destination, HWND window, CONST RGNDATA* dirty, DWORD flags) override;
  HRESULT STDMETHODCALLTYPE GetGPUThreadPriority(INT* priority) override;
  HRESULT STDMETHODCALLTYPE SetGPUThreadPriority(INT priority) override;
  HRESULT STDMETHODCALLTYPE WaitForVBlank(UINT swapChain) override;
  HRESULT STDMETHODCALLTYPE CheckResourceResidency(IDirect3DResource9** resources, UINT32 count) override;
  HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT latency) override;
  HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT* latency) override;
  HRESULT STDMETHODCALLTYPE CheckDeviceState(HWND window) override;
  HRESULT STDMETHODCALLTYPE CreateRenderTargetEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample, DWORD quality,
                                                 BOOL lockable, IDirect3DSurface9** surface, HANDLE* shared, DWORD usage) override;
  HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool,
                                                          IDirect3DSurface9** surface, HANDLE* shared, DWORD usage) override;
  HRESULT STDMETHODCALLTYPE CreateDepthStencilSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample,
                                                        DWORD quality, BOOL discard, IDirect3DSurface9** surface, HANDLE* shared,
                                                        DWORD usage) override;
  HRESULT STDMETHODCALLTYPE ResetEx(D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX* mode) override;
  HRESULT STDMETHODCALLTYPE GetDisplayModeEx(UINT swapChain, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) override;

 private:
  void CreateSwapChainSurfaces();
  HRESULT Draw(D3DPRIMITIVETYPE type, UINT primitives, CONST void* data, UINT stride, UINT vertexCount, CONST void* indices,
               UINT indexCount);
  void BindTarget();

  Direct3D9* parent_;
  HWND window_;
  D3DPRESENT_PARAMETERS parameters_{};
  std::unique_ptr<VkBackend> backend_;
  std::recursive_mutex mutex_;
  std::atomic<ULONG> references_{1};
  std::atomic<ULONG> privateReferences_{0};

  Surface9* backBuffer_ = nullptr;
  Surface9* autoDepth_ = nullptr;
  Surface9* renderTarget_ = nullptr;
  Surface9* depthStencil_ = nullptr;

  DWORD fvf_ = 0;
  DWORD renderStates_[256] = {};
  DWORD stageStates_[8][33] = {};
  DWORD samplerStates_[8][14] = {};
  IDirect3DBaseTexture9* textures_[8] = {};
  D3DMATRIX transforms_[512] = {};
  D3DVIEWPORT9 viewport_{};
  D3DMATERIAL9 material_{};
  D3DLIGHT9 lights_[8] = {};
  BOOL lightEnabled_[8] = {};
  RECT scissor_{};
  // The display mode was switched for fullscreen (restored on reset / release).
  bool displayModeChanged_ = false;
  // Debug screenshot (RODECOMP_SCREENSHOT / RODECOMP_SCREENSHOT_FRAME).
  const char* screenshotPath_ = nullptr;
  std::vector<std::uint64_t> screenshotFrames_;
};

class Direct3D9 final : public IDirect3D9Ex {
 public:
  Direct3D9() = default;

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;
  // IDirect3D9
  HRESULT STDMETHODCALLTYPE RegisterSoftwareDevice(void* function) override;
  UINT STDMETHODCALLTYPE GetAdapterCount() override;
  HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER9* identifier) override;
  UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT adapter, D3DFORMAT format) override;
  HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT adapter, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* displayMode) override;
  HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode) override;
  HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, D3DFORMAT backBufferFormat,
                                            BOOL windowed) override;
  HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, DWORD usage, D3DRESOURCETYPE resource,
                                              D3DFORMAT format) override;
  HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT format, BOOL windowed,
                                                       D3DMULTISAMPLE_TYPE multisample, DWORD* levels) override;
  HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, D3DFORMAT renderTargetFormat,
                                                   D3DFORMAT depthFormat) override;
  HRESULT STDMETHODCALLTYPE CheckDeviceFormatConversion(UINT adapter, D3DDEVTYPE type, D3DFORMAT source, D3DFORMAT target) override;
  HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS9* caps) override;
  HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT adapter) override;
  HRESULT STDMETHODCALLTYPE CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters,
                                         IDirect3DDevice9** device) override;
  // IDirect3D9Ex
  UINT STDMETHODCALLTYPE GetAdapterModeCountEx(UINT adapter, CONST D3DDISPLAYMODEFILTER* filter) override;
  HRESULT STDMETHODCALLTYPE EnumAdapterModesEx(UINT adapter, CONST D3DDISPLAYMODEFILTER* filter, UINT mode, D3DDISPLAYMODEEX* displayMode) override;
  HRESULT STDMETHODCALLTYPE GetAdapterDisplayModeEx(UINT adapter, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) override;
  HRESULT STDMETHODCALLTYPE CreateDeviceEx(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters,
                                           D3DDISPLAYMODEEX* mode, IDirect3DDevice9Ex** device) override;
  HRESULT STDMETHODCALLTYPE GetAdapterLUID(UINT adapter, LUID* luid) override;

 private:
  // The adapter's mode list, enumerated again when `refresh` is set (or when
  // there is none yet). See D3D9Direct3D.cpp.
  const std::vector<DisplaySize>& AdapterModes(bool refresh);

  std::atomic<ULONG> references_{1};
  std::vector<DisplaySize> modes_;
};

}  // namespace port::d3d9vk
