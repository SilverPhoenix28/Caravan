// Linux stand-in for <d3d9.h>.
//
// The client's Direct3D 9 backend (Source/Render/DX9) is compiled on Linux
// against the port's Direct3D 9 implementation (Port/render/d3d9), so this
// header declares the same interfaces as the Windows SDK, method for method
// and in the same order, for IDirect3D9(Ex), IDirect3DDevice9(Ex),
// IDirect3DResource9, IDirect3DBaseTexture9, IDirect3DTexture9 and
// IDirect3DSurface9. Interfaces nothing uses (vertex buffers, shaders,
// queries, ...) are declared but left incomplete. Structures carry the fields
// Direct3D documents; D3DCAPS9 only those the port reports.
//
// Enumerations are DWORD typedefs and their values #defines, because some of
// the values are already defined by win32/Win32Constants.h (generated from the
// SDK for the units outside the backend).
#pragma once

#include "windows.h"

// --- COM base -------------------------------------------------------------------------
#ifndef STDMETHODCALLTYPE
#define STDMETHODCALLTYPE
#endif

#ifndef RODECOMP_PORT_IUNKNOWN_DEFINED
#define RODECOMP_PORT_IUNKNOWN_DEFINED
struct IUnknown {
  virtual HRESULT QueryInterface(REFIID riid, void** object) = 0;
  virtual ULONG AddRef() = 0;
  virtual ULONG Release() = 0;

 protected:
  ~IUnknown() = default;
};
#endif

// --- GDI / kernel types the interfaces use ------------------------------------------------
#ifndef RODECOMP_PORT_PALETTEENTRY_DEFINED
#define RODECOMP_PORT_PALETTEENTRY_DEFINED
struct PALETTEENTRY {
  BYTE peRed;
  BYTE peGreen;
  BYTE peBlue;
  BYTE peFlags;
};
struct RGNDATA;
struct LUID {
  DWORD LowPart;
  LONG HighPart;
};
#endif

// --- scalar types -----------------------------------------------------------------------
#define D3D_SDK_VERSION 32
#define D3DADAPTER_DEFAULT 0
#define MAX_DEVICE_IDENTIFIER_STRING 512

typedef DWORD D3DCOLOR;
#define D3DCOLOR_ARGB(a, r, g, b) ((D3DCOLOR)((((a) & 0xff) << 24) | (((r) & 0xff) << 16) | (((g) & 0xff) << 8) | ((b) & 0xff)))
#define D3DCOLOR_XRGB(r, g, b) D3DCOLOR_ARGB(0xff, r, g, b)
typedef DWORD D3DFORMAT;
typedef DWORD D3DPOOL;
typedef DWORD D3DRESOURCETYPE;
typedef DWORD D3DMULTISAMPLE_TYPE;
typedef DWORD D3DSWAPEFFECT;
typedef DWORD D3DDEVTYPE;
typedef DWORD D3DRENDERSTATETYPE;
typedef DWORD D3DTEXTURESTAGESTATETYPE;
typedef DWORD D3DSAMPLERSTATETYPE;
typedef DWORD D3DTRANSFORMSTATETYPE;
typedef DWORD D3DPRIMITIVETYPE;
typedef DWORD D3DBACKBUFFER_TYPE;
typedef DWORD D3DTEXTUREFILTERTYPE;
typedef DWORD D3DSTATEBLOCKTYPE;
typedef DWORD D3DQUERYTYPE;
typedef DWORD D3DSCANLINEORDERING;
typedef DWORD D3DDISPLAYROTATION;
typedef DWORD D3DCOMPOSERECTSOP;
typedef DWORD D3DLIGHTTYPE;
typedef DWORD D3DZBUFFERTYPE;
typedef DWORD D3DCULL;
typedef DWORD D3DCMPFUNC;
typedef DWORD D3DBLEND;
typedef DWORD D3DBLENDOP;
typedef DWORD D3DTEXTUREADDRESS;
typedef DWORD D3DFOGMODE;
typedef DWORD D3DTEXTUREOP;

// --- structures -------------------------------------------------------------------------
struct D3DVECTOR {
  float x, y, z;
};

struct D3DCOLORVALUE {
  float r, g, b, a;
};

struct D3DMATRIX {
  union {
    struct {
      float _11, _12, _13, _14;
      float _21, _22, _23, _24;
      float _31, _32, _33, _34;
      float _41, _42, _43, _44;
    };
    float m[4][4];
  };
};

struct D3DRECT {
  LONG x1, y1, x2, y2;
};

struct D3DVIEWPORT9 {
  DWORD X, Y, Width, Height;
  float MinZ, MaxZ;
};

struct D3DMATERIAL9 {
  D3DCOLORVALUE Diffuse, Ambient, Specular, Emissive;
  float Power;
};

struct D3DLIGHT9 {
  D3DLIGHTTYPE Type;
  D3DCOLORVALUE Diffuse, Specular, Ambient;
  D3DVECTOR Position, Direction;
  float Range, Falloff, Attenuation0, Attenuation1, Attenuation2, Theta, Phi;
};

struct D3DLOCKED_RECT {
  INT Pitch;
  void* pBits;
};

struct D3DSURFACE_DESC {
  D3DFORMAT Format;
  D3DRESOURCETYPE Type;
  DWORD Usage;
  D3DPOOL Pool;
  D3DMULTISAMPLE_TYPE MultiSampleType;
  DWORD MultiSampleQuality;
  UINT Width;
  UINT Height;
};

struct D3DPRESENT_PARAMETERS {
  UINT BackBufferWidth;
  UINT BackBufferHeight;
  D3DFORMAT BackBufferFormat;
  UINT BackBufferCount;
  D3DMULTISAMPLE_TYPE MultiSampleType;
  DWORD MultiSampleQuality;
  D3DSWAPEFFECT SwapEffect;
  HWND hDeviceWindow;
  BOOL Windowed;
  BOOL EnableAutoDepthStencil;
  D3DFORMAT AutoDepthStencilFormat;
  DWORD Flags;
  UINT FullScreen_RefreshRateInHz;
  UINT PresentationInterval;
};

struct D3DDISPLAYMODE {
  UINT Width;
  UINT Height;
  UINT RefreshRate;
  D3DFORMAT Format;
};

struct D3DDISPLAYMODEEX {
  UINT Size;
  UINT Width;
  UINT Height;
  UINT RefreshRate;
  D3DFORMAT Format;
  D3DSCANLINEORDERING ScanLineOrdering;
};

struct D3DDISPLAYMODEFILTER {
  UINT Size;
  D3DFORMAT Format;
  D3DSCANLINEORDERING ScanLineOrdering;
};

struct D3DADAPTER_IDENTIFIER9 {
  char Driver[MAX_DEVICE_IDENTIFIER_STRING];
  char Description[MAX_DEVICE_IDENTIFIER_STRING];
  char DeviceName[32];
  LARGE_INTEGER DriverVersion;
  DWORD VendorId;
  DWORD DeviceId;
  DWORD SubSysId;
  DWORD Revision;
  GUID DeviceIdentifier;
  DWORD WHQLLevel;
};

struct D3DDEVICE_CREATION_PARAMETERS {
  UINT AdapterOrdinal;
  D3DDEVTYPE DeviceType;
  HWND hFocusWindow;
  DWORD BehaviorFlags;
};

struct D3DRASTER_STATUS {
  BOOL InVBlank;
  UINT ScanLine;
};

struct D3DGAMMARAMP {
  WORD red[256];
  WORD green[256];
  WORD blue[256];
};

// The capabilities the port reports (see Port/render/d3d9/D3D9Direct3D.cpp).
struct D3DCAPS9 {
  D3DDEVTYPE DeviceType;
  UINT AdapterOrdinal;
  DWORD Caps;
  DWORD Caps2;
  DWORD Caps3;
  DWORD PresentationIntervals;
  DWORD CursorCaps;
  DWORD DevCaps;
  DWORD PrimitiveMiscCaps;
  DWORD RasterCaps;
  DWORD ZCmpCaps;
  DWORD SrcBlendCaps;
  DWORD DestBlendCaps;
  DWORD AlphaCmpCaps;
  DWORD ShadeCaps;
  DWORD TextureCaps;
  DWORD TextureFilterCaps;
  DWORD TextureAddressCaps;
  DWORD MaxTextureWidth;
  DWORD MaxTextureHeight;
  DWORD MaxTextureAspectRatio;
  DWORD FVFCaps;
  DWORD TextureOpCaps;
  DWORD MaxTextureBlendStages;
  DWORD MaxSimultaneousTextures;
  DWORD MaxActiveLights;
  DWORD MaxPrimitiveCount;
  DWORD MaxVertexIndex;
  DWORD MaxStreams;
  DWORD MaxStreamStride;
  DWORD NumSimultaneousRTs;
};

// Structures only unused methods take.
struct D3DCLIPSTATUS9;
struct D3DVERTEXELEMENT9;
struct D3DRECTPATCH_INFO;
struct D3DTRIPATCH_INFO;

// Interfaces only unused methods take.
struct IDirect3DSwapChain9;
struct IDirect3DVolumeTexture9;
struct IDirect3DCubeTexture9;
struct IDirect3DVertexBuffer9;
struct IDirect3DIndexBuffer9;
struct IDirect3DStateBlock9;
struct IDirect3DVertexDeclaration9;
struct IDirect3DVertexShader9;
struct IDirect3DPixelShader9;
struct IDirect3DQuery9;

// --- constants (values from the Direct3D 9 documentation) -----------------------------------
// Some constants are guarded: win32/Win32Constants.h already defines them.
#ifndef D3D_OK
#define D3D_OK S_OK
#endif
#ifndef _FACD3D
#define _FACD3D 0x876
#endif
#ifndef MAKE_D3DHRESULT
#define MAKE_D3DHRESULT(code) ((HRESULT)(((unsigned long)(1) << 31) | ((unsigned long)(_FACD3D) << 16) | ((unsigned long)(code))))
#endif
#ifndef MAKE_D3DSTATUS
#define MAKE_D3DSTATUS(code) ((HRESULT)(((unsigned long)(0) << 31) | ((unsigned long)(_FACD3D) << 16) | ((unsigned long)(code))))
#endif
#ifndef D3DERR_NOTFOUND
#define D3DERR_NOTFOUND MAKE_D3DHRESULT(2150)
#endif
#ifndef D3DERR_INVALIDCALL
#define D3DERR_INVALIDCALL MAKE_D3DHRESULT(2156)
#endif
#ifndef D3DERR_NOTAVAILABLE
#define D3DERR_NOTAVAILABLE MAKE_D3DHRESULT(2154)
#endif
#ifndef D3DERR_DEVICELOST
#define D3DERR_DEVICELOST MAKE_D3DHRESULT(2152)
#endif
#ifndef S_PRESENT_MODE_CHANGED
#define S_PRESENT_MODE_CHANGED MAKE_D3DSTATUS(2167)
#endif
#ifndef S_PRESENT_OCCLUDED
#define S_PRESENT_OCCLUDED MAKE_D3DSTATUS(2168)
#endif

// D3DFORMAT
#ifndef D3DFMT_UNKNOWN
#define D3DFMT_UNKNOWN 0
#endif
#ifndef D3DFMT_R8G8B8
#define D3DFMT_R8G8B8 20
#endif
#ifndef D3DFMT_A8R8G8B8
#define D3DFMT_A8R8G8B8 21
#endif
#ifndef D3DFMT_X8R8G8B8
#define D3DFMT_X8R8G8B8 22
#endif
#ifndef D3DFMT_R5G6B5
#define D3DFMT_R5G6B5 23
#endif
#ifndef D3DFMT_X1R5G5B5
#define D3DFMT_X1R5G5B5 24
#endif
#ifndef D3DFMT_A1R5G5B5
#define D3DFMT_A1R5G5B5 25
#endif
#ifndef D3DFMT_A4R4G4B4
#define D3DFMT_A4R4G4B4 26
#endif
#ifndef D3DFMT_D24S8
#define D3DFMT_D24S8 75
#endif
#ifndef D3DFMT_D24X8
#define D3DFMT_D24X8 77
#endif
#ifndef D3DFMT_D16
#define D3DFMT_D16 80
#endif
#ifndef D3DFMT_INDEX16
#define D3DFMT_INDEX16 101
#endif
#ifndef D3DFMT_INDEX32
#define D3DFMT_INDEX32 102
#endif

// D3DPOOL, D3DUSAGE, D3DRESOURCETYPE
#define D3DPOOL_DEFAULT 0
#define D3DPOOL_MANAGED 1
#define D3DPOOL_SYSTEMMEM 2
#define D3DPOOL_SCRATCH 3
#define D3DUSAGE_RENDERTARGET 0x00000001L
#define D3DUSAGE_DEPTHSTENCIL 0x00000002L
#define D3DUSAGE_DYNAMIC 0x00000200L
#define D3DUSAGE_AUTOGENMIPMAP 0x00000400L
#define D3DRTYPE_SURFACE 1
#define D3DRTYPE_VOLUME 2
#define D3DRTYPE_TEXTURE 3

// Device creation and presentation
#define D3DDEVTYPE_HAL 1
#define D3DMULTISAMPLE_NONE 0
#define D3DSWAPEFFECT_DISCARD 1
#define D3DBACKBUFFER_TYPE_MONO 0
#define D3DPRESENTFLAG_LOCKABLE_BACKBUFFER 0x00000001
#define D3DPRESENTFLAG_DISCARD_DEPTHSTENCIL 0x00000002
#define D3DPRESENT_INTERVAL_DEFAULT 0x00000000L
#define D3DPRESENT_INTERVAL_ONE 0x00000001L
#define D3DPRESENT_INTERVAL_IMMEDIATE 0x80000000L
#define D3DCREATE_MULTITHREADED 0x00000004L
#define D3DCREATE_SOFTWARE_VERTEXPROCESSING 0x00000020L
#define D3DCREATE_HARDWARE_VERTEXPROCESSING 0x00000040L
#define D3DSCANLINEORDERING_UNKNOWN 0
#define D3DSCANLINEORDERING_PROGRESSIVE 1
#define D3DSCANLINEORDERING_INTERLACED 2
#define D3DDISPLAYROTATION_IDENTITY 1

// Locking and clearing
#define D3DLOCK_READONLY 0x00000010L
#define D3DLOCK_DISCARD 0x00002000L
#define D3DLOCK_NOSYSLOCK 0x00000800L
#define D3DCLEAR_TARGET 0x00000001L
#define D3DCLEAR_ZBUFFER 0x00000002L
#define D3DCLEAR_STENCIL 0x00000004L

// Flexible vertex format
#define D3DFVF_XYZ 0x002
#define D3DFVF_XYZRHW 0x004
#define D3DFVF_POSITION_MASK 0x400E
#define D3DFVF_NORMAL 0x010
#define D3DFVF_PSIZE 0x020
#define D3DFVF_DIFFUSE 0x040
#define D3DFVF_SPECULAR 0x080
#define D3DFVF_TEXCOUNT_MASK 0xF00
#define D3DFVF_TEXCOUNT_SHIFT 8
#define D3DFVF_TEX1 0x100
#define D3DFVF_TEX2 0x200

// D3DPRIMITIVETYPE
#define D3DPT_POINTLIST 1
#define D3DPT_LINELIST 2
#define D3DPT_LINESTRIP 3
#ifndef D3DPT_TRIANGLELIST
#define D3DPT_TRIANGLELIST 4
#endif
#ifndef D3DPT_TRIANGLESTRIP
#define D3DPT_TRIANGLESTRIP 5
#endif
#define D3DPT_TRIANGLEFAN 6

// D3DTRANSFORMSTATETYPE, D3DLIGHTTYPE
#define D3DTS_VIEW 2
#define D3DTS_PROJECTION 3
#define D3DTS_TEXTURE0 16
#define D3DTS_WORLDMATRIX(index) (D3DTRANSFORMSTATETYPE)((index) + 256)
#define D3DTS_WORLD D3DTS_WORLDMATRIX(0)
#define D3DLIGHT_POINT 1
#define D3DLIGHT_SPOT 2
#define D3DLIGHT_DIRECTIONAL 3

// D3DRENDERSTATETYPE
#define D3DRS_ZENABLE 7
#define D3DRS_FILLMODE 8
#define D3DRS_SHADEMODE 9
#define D3DRS_ZWRITEENABLE 14
#define D3DRS_ALPHATESTENABLE 15
#define D3DRS_LASTPIXEL 16
#define D3DRS_SRCBLEND 19
#define D3DRS_DESTBLEND 20
#define D3DRS_CULLMODE 22
#define D3DRS_ZFUNC 23
#define D3DRS_ALPHAREF 24
#define D3DRS_ALPHAFUNC 25
#define D3DRS_DITHERENABLE 26
#define D3DRS_ALPHABLENDENABLE 27
#define D3DRS_FOGENABLE 28
#define D3DRS_SPECULARENABLE 29
#define D3DRS_FOGCOLOR 34
#define D3DRS_FOGTABLEMODE 35
#define D3DRS_FOGSTART 36
#define D3DRS_FOGEND 37
#define D3DRS_FOGDENSITY 38
#define D3DRS_RANGEFOGENABLE 48
#define D3DRS_STENCILENABLE 52
#define D3DRS_STENCILFAIL 53
#define D3DRS_STENCILZFAIL 54
#define D3DRS_STENCILPASS 55
#define D3DRS_STENCILFUNC 56
#define D3DRS_STENCILREF 57
#define D3DRS_STENCILMASK 58
#define D3DRS_STENCILWRITEMASK 59
#define D3DRS_TEXTUREFACTOR 60
#define D3DRS_CLIPPING 136
#define D3DRS_LIGHTING 137
#define D3DRS_AMBIENT 139
#define D3DRS_FOGVERTEXMODE 140
#define D3DRS_COLORVERTEX 141
#define D3DRS_LOCALVIEWER 142
#define D3DRS_NORMALIZENORMALS 143
#define D3DRS_DIFFUSEMATERIALSOURCE 145
#define D3DRS_SPECULARMATERIALSOURCE 146
#define D3DRS_AMBIENTMATERIALSOURCE 147
#define D3DRS_EMISSIVEMATERIALSOURCE 148
#define D3DRS_POINTSIZE 154
#define D3DRS_POINTSIZE_MIN 155
#define D3DRS_POINTSCALE_A 158
#define D3DRS_MULTISAMPLEANTIALIAS 161
#define D3DRS_MULTISAMPLEMASK 162
#define D3DRS_POINTSIZE_MAX 166
#define D3DRS_COLORWRITEENABLE 168
#define D3DRS_BLENDOP 171
#define D3DRS_SCISSORTESTENABLE 174
#define D3DRS_SEPARATEALPHABLENDENABLE 206
#define D3DRS_SRCBLENDALPHA 207
#define D3DRS_DESTBLENDALPHA 208
#define D3DRS_BLENDOPALPHA 209

// Render state values
#define D3DZB_FALSE 0
#define D3DZB_TRUE 1
#define D3DFILL_SOLID 3
#define D3DSHADE_GOURAUD 2
#define D3DCULL_NONE 1
#define D3DCULL_CW 2
#define D3DCULL_CCW 3
#define D3DCMP_NEVER 1
#define D3DCMP_LESS 2
#define D3DCMP_EQUAL 3
#define D3DCMP_LESSEQUAL 4
#define D3DCMP_GREATER 5
#define D3DCMP_NOTEQUAL 6
#define D3DCMP_GREATEREQUAL 7
#define D3DCMP_ALWAYS 8
#define D3DBLEND_ZERO 1
#define D3DBLEND_ONE 2
#define D3DBLEND_SRCCOLOR 3
#define D3DBLEND_INVSRCCOLOR 4
#define D3DBLEND_SRCALPHA 5
#define D3DBLEND_INVSRCALPHA 6
#define D3DBLEND_DESTALPHA 7
#define D3DBLEND_INVDESTALPHA 8
#define D3DBLEND_DESTCOLOR 9
#define D3DBLEND_INVDESTCOLOR 10
#define D3DBLEND_SRCALPHASAT 11
#define D3DBLEND_BOTHSRCALPHA 12
#define D3DBLEND_BOTHINVSRCALPHA 13
#define D3DBLENDOP_ADD 1
#define D3DBLENDOP_SUBTRACT 2
#define D3DBLENDOP_REVSUBTRACT 3
#define D3DBLENDOP_MIN 4
#define D3DBLENDOP_MAX 5
#define D3DFOG_NONE 0
#define D3DFOG_EXP 1
#define D3DFOG_EXP2 2
#define D3DFOG_LINEAR 3
#define D3DSTENCILOP_KEEP 1
#define D3DMCS_COLOR1 1
#define D3DMCS_COLOR2 2

// D3DTEXTURESTAGESTATETYPE (some already in win32/Win32Constants.h)
#ifndef D3DTSS_COLOROP
#define D3DTSS_COLOROP 1
#endif
#ifndef D3DTSS_COLORARG1
#define D3DTSS_COLORARG1 2
#endif
#ifndef D3DTSS_COLORARG2
#define D3DTSS_COLORARG2 3
#endif
#ifndef D3DTSS_ALPHAOP
#define D3DTSS_ALPHAOP 4
#endif
#ifndef D3DTSS_ALPHAARG1
#define D3DTSS_ALPHAARG1 5
#endif
#ifndef D3DTSS_ALPHAARG2
#define D3DTSS_ALPHAARG2 6
#endif
#ifndef D3DTSS_TEXCOORDINDEX
#define D3DTSS_TEXCOORDINDEX 11
#endif
#define D3DTSS_CONSTANT 32

// D3DSAMPLERSTATETYPE and values
#define D3DSAMP_ADDRESSU 1
#define D3DSAMP_ADDRESSV 2
#define D3DSAMP_ADDRESSW 3
#define D3DSAMP_BORDERCOLOR 4
#define D3DSAMP_MAGFILTER 5
#define D3DSAMP_MINFILTER 6
#define D3DSAMP_MIPFILTER 7
#define D3DSAMP_MIPMAPLODBIAS 8
#define D3DSAMP_MAXMIPLEVEL 9
#define D3DSAMP_MAXANISOTROPY 10
#define D3DSAMP_DMAPOFFSET 13
#define D3DTEXF_NONE 0
#define D3DTEXF_POINT 1
#define D3DTEXF_LINEAR 2
#define D3DTEXF_ANISOTROPIC 3
#define D3DTADDRESS_WRAP 1
#define D3DTADDRESS_MIRROR 2
#define D3DTADDRESS_CLAMP 3
#define D3DTADDRESS_BORDER 4
#define D3DTADDRESS_MIRRORONCE 5

// D3DTEXTUREOP / D3DTA (most already in win32/Win32Constants.h)
#ifndef D3DTOP_DISABLE
#define D3DTOP_DISABLE 1
#endif
#ifndef D3DTOP_SELECTARG1
#define D3DTOP_SELECTARG1 2
#endif
#ifndef D3DTOP_SELECTARG2
#define D3DTOP_SELECTARG2 3
#endif
#ifndef D3DTOP_MODULATE
#define D3DTOP_MODULATE 4
#endif
#ifndef D3DTOP_MODULATE2X
#define D3DTOP_MODULATE2X 5
#endif
#ifndef D3DTOP_ADD
#define D3DTOP_ADD 7
#endif
#ifndef D3DTOP_ADDSIGNED
#define D3DTOP_ADDSIGNED 8
#endif
#ifndef D3DTOP_BLENDDIFFUSEALPHA
#define D3DTOP_BLENDDIFFUSEALPHA 12
#endif
#ifndef D3DTOP_BLENDTEXTUREALPHA
#define D3DTOP_BLENDTEXTUREALPHA 13
#endif
#ifndef D3DTOP_MODULATEALPHA_ADDCOLOR
#define D3DTOP_MODULATEALPHA_ADDCOLOR 18
#endif
#ifndef D3DTA_DIFFUSE
#define D3DTA_DIFFUSE 0x00000000
#endif
#ifndef D3DTA_CURRENT
#define D3DTA_CURRENT 0x00000001
#endif
#ifndef D3DTA_TEXTURE
#define D3DTA_TEXTURE 0x00000002
#endif
#ifndef D3DTA_COMPLEMENT
#define D3DTA_COMPLEMENT 0x00000010
#endif
#ifndef D3DTA_ALPHAREPLICATE
#define D3DTA_ALPHAREPLICATE 0x00000020
#endif

// Capability bits the port reports or the client tests
#define D3DCAPS_READ_SCANLINE 0x00020000L
#define D3DCAPS2_FULLSCREENGAMMA 0x00020000L
#define D3DCAPS2_DYNAMICTEXTURES 0x20000000L
#define D3DCAPS2_CANAUTOGENMIPMAP 0x40000000L
#define D3DDEVCAPS_DRAWPRIMTLVERTEX 0x00000400L
#define D3DDEVCAPS_HWTRANSFORMANDLIGHT 0x00010000L
#define D3DPMISCCAPS_CULLNONE 0x00000010L
#define D3DPMISCCAPS_CULLCW 0x00000020L
#define D3DPMISCCAPS_CULLCCW 0x00000040L
#define D3DPMISCCAPS_COLORWRITEENABLE 0x00000080L
#define D3DPMISCCAPS_BLENDOP 0x00000800L
#define D3DPRASTERCAPS_ZTEST 0x00000010L
#define D3DPRASTERCAPS_FOGVERTEX 0x00000080L
#define D3DPRASTERCAPS_FOGTABLE 0x00000100L
#define D3DPRASTERCAPS_FOGRANGE 0x00010000L
#define D3DPSHADECAPS_COLORGOURAUDRGB 0x00000008L
#define D3DPSHADECAPS_ALPHAGOURAUDBLEND 0x00004000L
#define D3DPSHADECAPS_FOGGOURAUD 0x00080000L
#define D3DPTEXTURECAPS_ALPHA 0x00000004L
#define D3DPTEXTURECAPS_MIPMAP 0x00004000L
#define D3DPTFILTERCAPS_MINFPOINT 0x00000100L
#define D3DPTFILTERCAPS_MINFLINEAR 0x00000200L
#define D3DPTFILTERCAPS_MIPFPOINT 0x00010000L
#define D3DPTFILTERCAPS_MIPFLINEAR 0x00020000L
#define D3DPTFILTERCAPS_MAGFPOINT 0x01000000L
#define D3DPTFILTERCAPS_MAGFLINEAR 0x02000000L
#define D3DPTADDRESSCAPS_WRAP 0x00000001L
#define D3DPTADDRESSCAPS_MIRROR 0x00000002L
#define D3DPTADDRESSCAPS_CLAMP 0x00000004L
#define D3DPTADDRESSCAPS_BORDER 0x00000008L

// --- interfaces (same methods, same order as the Windows SDK) ---------------------------------

struct IDirect3D9;
struct IDirect3DDevice9;

struct IDirect3DResource9 : IUnknown {
  virtual HRESULT GetDevice(IDirect3DDevice9** device) = 0;
  virtual HRESULT SetPrivateData(REFGUID guid, CONST void* data, DWORD size, DWORD flags) = 0;
  virtual HRESULT GetPrivateData(REFGUID guid, void* data, DWORD* size) = 0;
  virtual HRESULT FreePrivateData(REFGUID guid) = 0;
  virtual DWORD SetPriority(DWORD priority) = 0;
  virtual DWORD GetPriority() = 0;
  virtual void PreLoad() = 0;
  virtual D3DRESOURCETYPE GetType() = 0;

 protected:
  ~IDirect3DResource9() = default;
};

struct IDirect3DSurface9 : IDirect3DResource9 {
  virtual HRESULT GetContainer(REFIID riid, void** container) = 0;
  virtual HRESULT GetDesc(D3DSURFACE_DESC* description) = 0;
  virtual HRESULT LockRect(D3DLOCKED_RECT* locked, CONST RECT* rect, DWORD flags) = 0;
  virtual HRESULT UnlockRect() = 0;
  virtual HRESULT GetDC(HDC* dc) = 0;
  virtual HRESULT ReleaseDC(HDC dc) = 0;

 protected:
  ~IDirect3DSurface9() = default;
};

struct IDirect3DBaseTexture9 : IDirect3DResource9 {
  virtual DWORD SetLOD(DWORD lod) = 0;
  virtual DWORD GetLOD() = 0;
  virtual DWORD GetLevelCount() = 0;
  virtual HRESULT SetAutoGenFilterType(D3DTEXTUREFILTERTYPE filter) = 0;
  virtual D3DTEXTUREFILTERTYPE GetAutoGenFilterType() = 0;
  virtual void GenerateMipSubLevels() = 0;

 protected:
  ~IDirect3DBaseTexture9() = default;
};

struct IDirect3DTexture9 : IDirect3DBaseTexture9 {
  virtual HRESULT GetLevelDesc(UINT level, D3DSURFACE_DESC* description) = 0;
  virtual HRESULT GetSurfaceLevel(UINT level, IDirect3DSurface9** surface) = 0;
  virtual HRESULT LockRect(UINT level, D3DLOCKED_RECT* locked, CONST RECT* rect, DWORD flags) = 0;
  virtual HRESULT UnlockRect(UINT level) = 0;
  virtual HRESULT AddDirtyRect(CONST RECT* rect) = 0;

 protected:
  ~IDirect3DTexture9() = default;
};

struct IDirect3DDevice9 : IUnknown {
  virtual HRESULT TestCooperativeLevel() = 0;
  virtual UINT GetAvailableTextureMem() = 0;
  virtual HRESULT EvictManagedResources() = 0;
  virtual HRESULT GetDirect3D(IDirect3D9** direct3D) = 0;
  virtual HRESULT GetDeviceCaps(D3DCAPS9* caps) = 0;
  virtual HRESULT GetDisplayMode(UINT swapChain, D3DDISPLAYMODE* mode) = 0;
  virtual HRESULT GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) = 0;
  virtual HRESULT SetCursorProperties(UINT x, UINT y, IDirect3DSurface9* bitmap) = 0;
  virtual void SetCursorPosition(int x, int y, DWORD flags) = 0;
  virtual BOOL ShowCursor(BOOL show) = 0;
  virtual HRESULT CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS* parameters, IDirect3DSwapChain9** swapChain) = 0;
  virtual HRESULT GetSwapChain(UINT index, IDirect3DSwapChain9** swapChain) = 0;
  virtual UINT GetNumberOfSwapChains() = 0;
  virtual HRESULT Reset(D3DPRESENT_PARAMETERS* parameters) = 0;
  virtual HRESULT Present(CONST RECT* source, CONST RECT* destination, HWND window, CONST RGNDATA* dirty) = 0;
  virtual HRESULT GetBackBuffer(UINT swapChain, UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface9** surface) = 0;
  virtual HRESULT GetRasterStatus(UINT swapChain, D3DRASTER_STATUS* status) = 0;
  virtual HRESULT SetDialogBoxMode(BOOL enable) = 0;
  virtual void SetGammaRamp(UINT swapChain, DWORD flags, CONST D3DGAMMARAMP* ramp) = 0;
  virtual void GetGammaRamp(UINT swapChain, D3DGAMMARAMP* ramp) = 0;
  virtual HRESULT CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                IDirect3DTexture9** texture, HANDLE* shared) = 0;
  virtual HRESULT CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                      IDirect3DVolumeTexture9** texture, HANDLE* shared) = 0;
  virtual HRESULT CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DCubeTexture9** texture,
                                    HANDLE* shared) = 0;
  virtual HRESULT CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** buffer, HANDLE* shared) = 0;
  virtual HRESULT CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** buffer,
                                    HANDLE* shared) = 0;
  virtual HRESULT CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample, DWORD quality,
                                     BOOL lockable, IDirect3DSurface9** surface, HANDLE* shared) = 0;
  virtual HRESULT CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample, DWORD quality,
                                            BOOL discard, IDirect3DSurface9** surface, HANDLE* shared) = 0;
  virtual HRESULT UpdateSurface(IDirect3DSurface9* source, CONST RECT* sourceRect, IDirect3DSurface9* destination,
                                CONST POINT* destinationPoint) = 0;
  virtual HRESULT UpdateTexture(IDirect3DBaseTexture9* source, IDirect3DBaseTexture9* destination) = 0;
  virtual HRESULT GetRenderTargetData(IDirect3DSurface9* renderTarget, IDirect3DSurface9* destination) = 0;
  virtual HRESULT GetFrontBufferData(UINT swapChain, IDirect3DSurface9* destination) = 0;
  virtual HRESULT StretchRect(IDirect3DSurface9* source, CONST RECT* sourceRect, IDirect3DSurface9* destination, CONST RECT* destinationRect,
                              D3DTEXTUREFILTERTYPE filter) = 0;
  virtual HRESULT ColorFill(IDirect3DSurface9* surface, CONST RECT* rect, D3DCOLOR color) = 0;
  virtual HRESULT CreateOffscreenPlainSurface(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** surface,
                                              HANDLE* shared) = 0;
  virtual HRESULT SetRenderTarget(DWORD index, IDirect3DSurface9* surface) = 0;
  virtual HRESULT GetRenderTarget(DWORD index, IDirect3DSurface9** surface) = 0;
  virtual HRESULT SetDepthStencilSurface(IDirect3DSurface9* surface) = 0;
  virtual HRESULT GetDepthStencilSurface(IDirect3DSurface9** surface) = 0;
  virtual HRESULT BeginScene() = 0;
  virtual HRESULT EndScene() = 0;
  virtual HRESULT Clear(DWORD count, CONST D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) = 0;
  virtual HRESULT SetTransform(D3DTRANSFORMSTATETYPE state, CONST D3DMATRIX* matrix) = 0;
  virtual HRESULT GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* matrix) = 0;
  virtual HRESULT MultiplyTransform(D3DTRANSFORMSTATETYPE state, CONST D3DMATRIX* matrix) = 0;
  virtual HRESULT SetViewport(CONST D3DVIEWPORT9* viewport) = 0;
  virtual HRESULT GetViewport(D3DVIEWPORT9* viewport) = 0;
  virtual HRESULT SetMaterial(CONST D3DMATERIAL9* material) = 0;
  virtual HRESULT GetMaterial(D3DMATERIAL9* material) = 0;
  virtual HRESULT SetLight(DWORD index, CONST D3DLIGHT9* light) = 0;
  virtual HRESULT GetLight(DWORD index, D3DLIGHT9* light) = 0;
  virtual HRESULT LightEnable(DWORD index, BOOL enable) = 0;
  virtual HRESULT GetLightEnable(DWORD index, BOOL* enable) = 0;
  virtual HRESULT SetClipPlane(DWORD index, CONST float* plane) = 0;
  virtual HRESULT GetClipPlane(DWORD index, float* plane) = 0;
  virtual HRESULT SetRenderState(D3DRENDERSTATETYPE state, DWORD value) = 0;
  virtual HRESULT GetRenderState(D3DRENDERSTATETYPE state, DWORD* value) = 0;
  virtual HRESULT CreateStateBlock(D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9** block) = 0;
  virtual HRESULT BeginStateBlock() = 0;
  virtual HRESULT EndStateBlock(IDirect3DStateBlock9** block) = 0;
  virtual HRESULT SetClipStatus(CONST D3DCLIPSTATUS9* status) = 0;
  virtual HRESULT GetClipStatus(D3DCLIPSTATUS9* status) = 0;
  virtual HRESULT GetTexture(DWORD stage, IDirect3DBaseTexture9** texture) = 0;
  virtual HRESULT SetTexture(DWORD stage, IDirect3DBaseTexture9* texture) = 0;
  virtual HRESULT GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD* value) = 0;
  virtual HRESULT SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) = 0;
  virtual HRESULT GetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD* value) = 0;
  virtual HRESULT SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) = 0;
  virtual HRESULT ValidateDevice(DWORD* passes) = 0;
  virtual HRESULT SetPaletteEntries(UINT palette, CONST PALETTEENTRY* entries) = 0;
  virtual HRESULT GetPaletteEntries(UINT palette, PALETTEENTRY* entries) = 0;
  virtual HRESULT SetCurrentTexturePalette(UINT palette) = 0;
  virtual HRESULT GetCurrentTexturePalette(UINT* palette) = 0;
  virtual HRESULT SetScissorRect(CONST RECT* rect) = 0;
  virtual HRESULT GetScissorRect(RECT* rect) = 0;
  virtual HRESULT SetSoftwareVertexProcessing(BOOL software) = 0;
  virtual BOOL GetSoftwareVertexProcessing() = 0;
  virtual HRESULT SetNPatchMode(float segments) = 0;
  virtual float GetNPatchMode() = 0;
  virtual HRESULT DrawPrimitive(D3DPRIMITIVETYPE type, UINT startVertex, UINT primitives) = 0;
  virtual HRESULT DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT baseVertex, UINT minIndex, UINT vertices, UINT startIndex,
                                       UINT primitives) = 0;
  virtual HRESULT DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primitives, CONST void* data, UINT stride) = 0;
  virtual HRESULT DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT primitives, CONST void* indices,
                                         D3DFORMAT indexFormat, CONST void* data, UINT stride) = 0;
  virtual HRESULT ProcessVertices(UINT sourceStart, UINT destinationIndex, UINT count, IDirect3DVertexBuffer9* destination,
                                  IDirect3DVertexDeclaration9* declaration, DWORD flags) = 0;
  virtual HRESULT CreateVertexDeclaration(CONST D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** declaration) = 0;
  virtual HRESULT SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration) = 0;
  virtual HRESULT GetVertexDeclaration(IDirect3DVertexDeclaration9** declaration) = 0;
  virtual HRESULT SetFVF(DWORD fvf) = 0;
  virtual HRESULT GetFVF(DWORD* fvf) = 0;
  virtual HRESULT CreateVertexShader(CONST DWORD* function, IDirect3DVertexShader9** shader) = 0;
  virtual HRESULT SetVertexShader(IDirect3DVertexShader9* shader) = 0;
  virtual HRESULT GetVertexShader(IDirect3DVertexShader9** shader) = 0;
  virtual HRESULT SetVertexShaderConstantF(UINT start, CONST float* data, UINT count) = 0;
  virtual HRESULT GetVertexShaderConstantF(UINT start, float* data, UINT count) = 0;
  virtual HRESULT SetVertexShaderConstantI(UINT start, CONST int* data, UINT count) = 0;
  virtual HRESULT GetVertexShaderConstantI(UINT start, int* data, UINT count) = 0;
  virtual HRESULT SetVertexShaderConstantB(UINT start, CONST BOOL* data, UINT count) = 0;
  virtual HRESULT GetVertexShaderConstantB(UINT start, BOOL* data, UINT count) = 0;
  virtual HRESULT SetStreamSource(UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride) = 0;
  virtual HRESULT GetStreamSource(UINT stream, IDirect3DVertexBuffer9** buffer, UINT* offset, UINT* stride) = 0;
  virtual HRESULT SetStreamSourceFreq(UINT stream, UINT setting) = 0;
  virtual HRESULT GetStreamSourceFreq(UINT stream, UINT* setting) = 0;
  virtual HRESULT SetIndices(IDirect3DIndexBuffer9* indices) = 0;
  virtual HRESULT GetIndices(IDirect3DIndexBuffer9** indices) = 0;
  virtual HRESULT CreatePixelShader(CONST DWORD* function, IDirect3DPixelShader9** shader) = 0;
  virtual HRESULT SetPixelShader(IDirect3DPixelShader9* shader) = 0;
  virtual HRESULT GetPixelShader(IDirect3DPixelShader9** shader) = 0;
  virtual HRESULT SetPixelShaderConstantF(UINT start, CONST float* data, UINT count) = 0;
  virtual HRESULT GetPixelShaderConstantF(UINT start, float* data, UINT count) = 0;
  virtual HRESULT SetPixelShaderConstantI(UINT start, CONST int* data, UINT count) = 0;
  virtual HRESULT GetPixelShaderConstantI(UINT start, int* data, UINT count) = 0;
  virtual HRESULT SetPixelShaderConstantB(UINT start, CONST BOOL* data, UINT count) = 0;
  virtual HRESULT GetPixelShaderConstantB(UINT start, BOOL* data, UINT count) = 0;
  virtual HRESULT DrawRectPatch(UINT handle, CONST float* segments, CONST D3DRECTPATCH_INFO* info) = 0;
  virtual HRESULT DrawTriPatch(UINT handle, CONST float* segments, CONST D3DTRIPATCH_INFO* info) = 0;
  virtual HRESULT DeletePatch(UINT handle) = 0;
  virtual HRESULT CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** query) = 0;

 protected:
  ~IDirect3DDevice9() = default;
};

struct IDirect3DDevice9Ex : IDirect3DDevice9 {
  virtual HRESULT SetConvolutionMonoKernel(UINT width, UINT height, float* rows, float* columns) = 0;
  virtual HRESULT ComposeRects(IDirect3DSurface9* source, IDirect3DSurface9* destination, IDirect3DVertexBuffer9* sourceRects, UINT count,
                               IDirect3DVertexBuffer9* destinationRects, D3DCOMPOSERECTSOP operation, int x, int y) = 0;
  virtual HRESULT PresentEx(CONST RECT* source, CONST RECT* destination, HWND window, CONST RGNDATA* dirty, DWORD flags) = 0;
  virtual HRESULT GetGPUThreadPriority(INT* priority) = 0;
  virtual HRESULT SetGPUThreadPriority(INT priority) = 0;
  virtual HRESULT WaitForVBlank(UINT swapChain) = 0;
  virtual HRESULT CheckResourceResidency(IDirect3DResource9** resources, UINT32 count) = 0;
  virtual HRESULT SetMaximumFrameLatency(UINT latency) = 0;
  virtual HRESULT GetMaximumFrameLatency(UINT* latency) = 0;
  virtual HRESULT CheckDeviceState(HWND window) = 0;
  virtual HRESULT CreateRenderTargetEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample, DWORD quality,
                                       BOOL lockable, IDirect3DSurface9** surface, HANDLE* shared, DWORD usage) = 0;
  virtual HRESULT CreateOffscreenPlainSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** surface,
                                                HANDLE* shared, DWORD usage) = 0;
  virtual HRESULT CreateDepthStencilSurfaceEx(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multisample, DWORD quality,
                                              BOOL discard, IDirect3DSurface9** surface, HANDLE* shared, DWORD usage) = 0;
  virtual HRESULT ResetEx(D3DPRESENT_PARAMETERS* parameters, D3DDISPLAYMODEEX* mode) = 0;
  virtual HRESULT GetDisplayModeEx(UINT swapChain, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) = 0;

 protected:
  ~IDirect3DDevice9Ex() = default;
};

struct IDirect3D9 : IUnknown {
  virtual HRESULT RegisterSoftwareDevice(void* function) = 0;
  virtual UINT GetAdapterCount() = 0;
  virtual HRESULT GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER9* identifier) = 0;
  virtual UINT GetAdapterModeCount(UINT adapter, D3DFORMAT format) = 0;
  virtual HRESULT EnumAdapterModes(UINT adapter, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* displayMode) = 0;
  virtual HRESULT GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* mode) = 0;
  virtual HRESULT CheckDeviceType(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, D3DFORMAT backBufferFormat, BOOL windowed) = 0;
  virtual HRESULT CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, DWORD usage, D3DRESOURCETYPE resource,
                                    D3DFORMAT format) = 0;
  virtual HRESULT CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT format, BOOL windowed, D3DMULTISAMPLE_TYPE multisample,
                                             DWORD* levels) = 0;
  virtual HRESULT CheckDepthStencilMatch(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, D3DFORMAT renderTargetFormat,
                                         D3DFORMAT depthFormat) = 0;
  virtual HRESULT CheckDeviceFormatConversion(UINT adapter, D3DDEVTYPE type, D3DFORMAT source, D3DFORMAT target) = 0;
  virtual HRESULT GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS9* caps) = 0;
  virtual HMONITOR GetAdapterMonitor(UINT adapter) = 0;
  virtual HRESULT CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters,
                               IDirect3DDevice9** device) = 0;

 protected:
  ~IDirect3D9() = default;
};

struct IDirect3D9Ex : IDirect3D9 {
  virtual UINT GetAdapterModeCountEx(UINT adapter, CONST D3DDISPLAYMODEFILTER* filter) = 0;
  virtual HRESULT EnumAdapterModesEx(UINT adapter, CONST D3DDISPLAYMODEFILTER* filter, UINT mode, D3DDISPLAYMODEEX* displayMode) = 0;
  virtual HRESULT GetAdapterDisplayModeEx(UINT adapter, D3DDISPLAYMODEEX* mode, D3DDISPLAYROTATION* rotation) = 0;
  virtual HRESULT CreateDeviceEx(UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS* parameters,
                                 D3DDISPLAYMODEEX* mode, IDirect3DDevice9Ex** device) = 0;
  virtual HRESULT GetAdapterLUID(UINT adapter, LUID* luid) = 0;

 protected:
  ~IDirect3D9Ex() = default;
};

extern "C" HRESULT Direct3DCreate9Ex(UINT sdkVersion, IDirect3D9Ex** direct3D);
