// Linux stand-in for <t2embapi.h>: types for Render/Text/EmbedFont, which binds
// t2embed.dll at run time. The port's GetProcAddress returns null for it, and
// embedded fonts are loaded by FreeType instead (phase 4).
#pragma once

#include "windows.h"

#define TTLOAD_PRIVATE 0x00000001
#define TTDELETE_DONTREMOVEFONT 0x00000001
#define LICENSE_EDITABLE 0x0008

// Result codes, as in the Windows SDK.
#define E_ERRORCOMPRESSINGFONTDATA 0x0100L
#define E_FONTDATAINVALID 0x0102L
#define E_FONTALREADYEXISTS 0x010EL
#define E_FONTNAMEALREADYEXISTS 0x010FL
#define E_SUBSTRING_TEST_FAIL 0x011AL

struct TTLOADINFO {
  USHORT usStructSize;
  USHORT usRefStrSize;
  USHORT* pusRefStr;
};

typedef unsigned long (*READEMBEDPROC)(void* stream, void* buffer, unsigned long size);

// Declared so the unit can name their types (decltype) when binding them.
LONG TTLoadEmbeddedFont(HANDLE* fontReference, ULONG flags, ULONG* privStatus, ULONG privileges, ULONG* status,
                        READEMBEDPROC read, LPVOID stream, LPWSTR familyName, LPSTR macFamilyName, TTLOADINFO* loadInfo);
LONG TTDeleteEmbeddedFont(HANDLE fontReference, ULONG flags, ULONG* status);
