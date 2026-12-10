// Vulkan side of the port's Direct3D 9 implementation.
//
// The client's renderer (Source/Render/DX9) talks to IDirect3DDevice9; the
// objects in D3D9Device.h translate those calls into the small set of
// operations below. This class knows nothing about Direct3D: it owns the
// Vulkan instance, device and swapchain, GPU images, the command stream of the
// current frame and the fixed-function pipelines.
//
// Execution model: everything is recorded, in call order, into the current
// frame's command buffer. Render passes begin lazily at the first draw or clear
// for the current target and end before any transfer (texture upload, blit,
// readback), so the GPU sees operations in exactly the order the client issued
// them, as Direct3D 9 guarantees. Readbacks submit the work so far and wait.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include <volk.h>

#include "render/vulkan/FpsOverlay.h"

struct SDL_Window;

namespace port::vk {
class Swapchain;
class VulkanDevice;
class VulkanInstance;
}  // namespace port::vk

namespace port::d3d9vk {

// Push-constant block of the fixed-function shaders (shaders/FixedFunction.*).
// Keep in sync with the GLSL declaration.
struct FixedFunctionConstants {
  float targetWidth = 1.0f;
  float targetHeight = 1.0f;
  float alphaReference = 0.0f;  // D3DRS_ALPHAREF / 255
  float unused0 = 0.0f;
  // Texture stages: [stage 0 color, stage 0 alpha, stage 1 color, stage 1 alpha],
  // each `op | arg1 << 8 | arg2 << 16` with D3DTOP_* / D3DTA_* values.
  std::uint32_t stages[4] = {};
  std::uint32_t flags = 0;  // kFlag* below
  std::uint32_t unused1[3] = {};
  float fogColor[4] = {};
  float textureFactor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};
static_assert(sizeof(FixedFunctionConstants) == 80);

// FixedFunctionConstants::flags.
constexpr std::uint32_t kFlagAlphaTest = 1u << 0;
constexpr std::uint32_t kFlagAlphaFuncShift = 1;  // 4 bits, D3DCMP_*
constexpr std::uint32_t kFlagFog = 1u << 5;
constexpr std::uint32_t kFlagTexture0 = 1u << 6;
constexpr std::uint32_t kFlagTexture1 = 1u << 7;
constexpr std::uint32_t kFlagStage0Uv1 = 1u << 8;
constexpr std::uint32_t kFlagStage1Uv1 = 1u << 9;
constexpr std::uint32_t kFlagHasDiffuse = 1u << 10;
constexpr std::uint32_t kFlagHasSpecular = 1u << 11;
constexpr std::uint32_t kFlagSpecularAdd = 1u << 12;

// Sampler state of one texture stage.
struct SamplerDesc {
  VkFilter minFilter = VK_FILTER_LINEAR;
  VkFilter magFilter = VK_FILTER_LINEAR;
  VkSamplerAddressMode addressU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VkSamplerAddressMode addressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VkBorderColor border = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
  bool operator==(const SamplerDesc&) const = default;
};

// Vertex layout of a draw (from the D3D flexible vertex format).
struct VertexLayout {
  std::uint32_t stride = 0;
  std::uint32_t diffuseOffset = 0;   // 0xFFFFFFFF: absent
  std::uint32_t specularOffset = 0;  // 0xFFFFFFFF: absent
  std::uint32_t uv0Offset = 0;       // 0xFFFFFFFF: absent
  std::uint32_t uv1Offset = 0;       // 0xFFFFFFFF: absent
  bool operator==(const VertexLayout&) const = default;
};

// Fixed-function state that becomes part of a VkPipeline.
struct PipelineState {
  VertexLayout layout;
  VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  bool blend = false;
  VkBlendFactor sourceBlend = VK_BLEND_FACTOR_ONE;
  VkBlendFactor destinationBlend = VK_BLEND_FACTOR_ZERO;
  VkBlendOp blendOp = VK_BLEND_OP_ADD;
  bool depthTest = false;
  bool depthWrite = false;
  VkCompareOp depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL;
  VkCullModeFlags cullMode = VK_CULL_MODE_NONE;
  std::uint32_t colorWriteMask = 0xF;
  bool operator==(const PipelineState&) const = default;
};

class GpuImage;
struct MemoryBlock;
// A range of a MemoryBlock (VkBackend's device-memory suballocator).
struct MemoryAllocation {
  MemoryBlock* block = nullptr;
  std::uint64_t offset = 0;
  std::uint64_t size = 0;
};

struct DrawCall {
  PipelineState pipeline;
  FixedFunctionConstants constants;
  GpuImage* textures[2] = {};
  SamplerDesc samplers[2];
  const void* vertices = nullptr;
  std::uint32_t vertexCount = 0;
  const std::uint16_t* indices = nullptr;  // null: non-indexed
  std::uint32_t indexCount = 0;
};

struct Rect {
  std::int32_t left = 0;
  std::int32_t top = 0;
  std::int32_t right = 0;
  std::int32_t bottom = 0;
};

enum class ImageUsage { Texture, RenderTarget, Depth };

// Where the frames go: a native window (Windows HWND), an SDL window
// (Linux), or nowhere (headless: frames are rendered but not presented).
struct PresentTarget {
  void* win32Window = nullptr;
  SDL_Window* sdlWindow = nullptr;
};

class VkBackend {
 public:
  VkBackend(const PresentTarget& target, bool vsync);
  ~VkBackend();
  VkBackend(const VkBackend&) = delete;
  VkBackend& operator=(const VkBackend&) = delete;

  const char* DeviceName() const;
  std::uint32_t MaxImageDimension() const;

  // Images are BGRA8 (color) or the depth format chosen at start-up. Destroy
  // is deferred until the GPU no longer uses the image.
  GpuImage* CreateImage(std::uint32_t width, std::uint32_t height, ImageUsage usage);
  void DestroyImage(GpuImage* image);
  std::uint32_t Width(const GpuImage* image) const;
  std::uint32_t Height(const GpuImage* image) const;

  // Copies BGRA8 pixels (`pitch` bytes per row) into a region of a color image.
  void Upload(GpuImage* image, const Rect& region, const void* pixels, std::uint32_t pitch);
  // Reads a whole color image back as BGRA8 (`width * 4` bytes per row). Waits.
  void Read(GpuImage* image, void* pixels);
  void Blit(GpuImage* source, const Rect& sourceRect, GpuImage* destination, const Rect& destinationRect, bool linear);
  // Fills a region of a color image (outside any render pass semantics).
  void Fill(GpuImage* image, const Rect& region, std::uint32_t argb);

  // Render target for following clears and draws (depth may be null).
  void SetTarget(GpuImage* color, GpuImage* depth);
  void Clear(const Rect* rects, std::uint32_t count, bool color, std::uint32_t argb, bool depth, float z, bool stencil, std::uint32_t stencilValue);
  void Draw(const DrawCall& draw);

  // Shows `backBuffer` in the window and starts the next frame.
  void Present(GpuImage* backBuffer);
  // Number of Present calls so far.
  std::uint64_t FrameNumber() const { return frameNumber_; }

 private:
  using Allocation = MemoryAllocation;
  struct Frame;
  struct PipelineKey {
    PipelineState state;
    bool depthAttachment = false;
    bool operator==(const PipelineKey&) const = default;
  };
  struct PipelineKeyHash {
    std::size_t operator()(const PipelineKey& key) const;
  };

  void CreateSurface(const PresentTarget& target);
  void CreateDeviceObjects();
  void CreatePipelineLayout();
  void CreateRenderPasses();
  Allocation Allocate(const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties);
  void Free(const Allocation& allocation);

  // Command stream.
  void BeginRecording();
  void SubmitAndWait();
  void EndPass();
  void BeginPass();
  void Transition(GpuImage* image, VkImageLayout layout);
  // Host-visible scratch memory valid until this frame's commands complete.
  struct Scratch {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0;
    void* data = nullptr;
  };
  Scratch AllocateScratch(VkDeviceSize size, VkDeviceSize alignment);
  // Index list of the last triangle fan drawn as a list (Draw), reused.
  std::vector<std::uint16_t> fanIndices_;

  VkPipeline Pipeline(const PipelineState& state, bool depthAttachment);
  VkSampler Sampler(const SamplerDesc& desc);
  VkFramebuffer Framebuffer(GpuImage* color, GpuImage* depth);
  VkDescriptorSet DescriptorSet(GpuImage* texture0, VkSampler sampler0, GpuImage* texture1, VkSampler sampler1);
  void DestroyImageNow(GpuImage* image);
  void RecreateSwapchain();
  // Copies the frame rate counter into the swapchain image (CARAVAN_FPS_COUNTER),
  // which is in TRANSFER_DST layout after the back buffer blit.
  void DrawFpsOverlay(VkCommandBuffer commands, VkImage swapImage, const GpuImage* backBuffer);

  std::unique_ptr<vk::VulkanInstance> instance_;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  std::unique_ptr<vk::VulkanDevice> device_;
  std::unique_ptr<vk::Swapchain> swapchain_;
  bool vsync_ = true;
  bool swapchainDirty_ = false;
  // vk::PresentModeGeneration() when the swapchain was last built.
  std::uint32_t presentModeGeneration_ = 0;
  VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
  VkImageAspectFlags depthAspect_ = 0;

  std::vector<std::unique_ptr<MemoryBlock>> memoryBlocks_;

  VkDescriptorSetLayout descriptorLayout_ = VK_NULL_HANDLE;
  VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
  VkShaderModule vertexShader_ = VK_NULL_HANDLE;
  VkShaderModule fragmentShader_ = VK_NULL_HANDLE;
  VkRenderPass colorPass_ = VK_NULL_HANDLE;
  VkRenderPass colorDepthPass_ = VK_NULL_HANDLE;
  VkPipelineCache pipelineCache_ = VK_NULL_HANDLE;
  std::unordered_map<PipelineKey, VkPipeline, PipelineKeyHash> pipelines_;
  std::vector<std::pair<SamplerDesc, VkSampler>> samplers_;
  GpuImage* whiteTexture_ = nullptr;

  std::vector<std::unique_ptr<Frame>> frames_;
  std::uint32_t frameIndex_ = 0;
  std::uint64_t frameNumber_ = 0;
  // Frame rate counter (vk::FpsOverlay.h): counted at every present, drawn
  // only while shown. The text image is redrawn when the value or scale changes.
  vk::FpsCounter fpsCounter_;
  vk::OverlayImage fpsImage_;
  int fpsImageValue_ = -1;
  std::uint32_t fpsImageScale_ = 0;
  bool recording_ = false;
  std::vector<VkSemaphore> renderFinished_;  // one per swapchain image

  GpuImage* targetColor_ = nullptr;
  GpuImage* targetDepth_ = nullptr;
  GpuImage* passDepth_ = nullptr;  // depth attachment of the active pass
  bool passActive_ = false;
  struct FramebufferEntry {
    GpuImage* color;
    GpuImage* depth;
    VkFramebuffer framebuffer;
  };
  std::vector<FramebufferEntry> framebuffers_;
  VkPipeline boundPipeline_ = VK_NULL_HANDLE;
  std::vector<GpuImage*> liveImages_;
};

}  // namespace port::d3d9vk
