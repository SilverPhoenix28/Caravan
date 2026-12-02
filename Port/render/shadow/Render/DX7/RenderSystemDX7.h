// Port shadow of Source/Render/DX7/RenderSystemDX7.h.
//
// The Direct3D 7 (DirectDraw) backend is not ported. The original header
// declares the DX7 render system and the display configuration globals; the
// globals stay (they are read all over the client and defined in
// Port/render/RenderSupport.cpp), and CRenderSystemDX7 becomes the Direct3D 9
// render system, so a configuration that still asks for DX7
// (RenderSystemHolder::Initialize in DCSurface.cpp) gets the Direct3D 9
// backend on Vulkan.
#pragma once

#include <windows.h>

#include "Render/DX9/RenderSystemDX9.h"

using CRenderSystemDX7 = CRenderSystemDX9;

extern int g_configuredFullscreen;
extern int g_configuredBitsPerPixel;
extern int g_configuredScreenWidth;
extern int g_configuredScreenHeight;
extern int g_configuredOldWidth;
extern int g_configuredOldHeight;
extern int g_configuredDeviceCount;
extern int g_configuredModeCount;
extern int g_renderSystemReset;
extern GUID g_configuredDeviceGuid;
extern char g_configuredDeviceName[0x20];
extern int g_viewportWidth;
extern int g_viewportHeight;

void ClearDirectDrawModes();
