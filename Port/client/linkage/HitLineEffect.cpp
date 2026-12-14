// Port replacement unit for Source/Contents/Effects/Skills/HitLineEffect.cpp
// (see RODECOMP_PORT_REPLACED in Port/sources.cmake): the original, without
// the embedded browser's COM header.
//
// CHitLineEffect::RenderParticle scales by g_effectScaleSeventyPercent, a
// float the original executable keeps next to the embedded browser's data, so
// upstream defines it in Client/Browser/BrowserPopupDispatch.cpp and declares
// it in BrowserPopupDispatch.h, which this unit includes. That header derives
// BrowserPopupDispatch from IDispatch (<ole2.h>), which the port's Windows
// headers on Linux and macOS do not provide, and the port does not compile
// Source/Client/Browser/ at all (replaced by stubs/ServiceStubs.cpp, which
// now also defines the float). Defining the header's include guard keeps it
// out of this unit; the declaration below is the only thing the unit used
// from it.
#define RAGNAROK_SOURCE_CLIENT_BROWSER_BROWSERPOPUPDISPATCH_H
extern float g_effectScaleSeventyPercent;

#include "Contents/Effects/Skills/HitLineEffect.cpp"
