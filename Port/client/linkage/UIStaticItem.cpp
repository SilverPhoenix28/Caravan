// Port replacement unit for Source/UI/Buttons/UIStaticItem.cpp on macOS (see
// RODECOMP_PORT_REPLACED in Port/sources.cmake): the original, with
// UIStaticItem's destructor out of line.
//
// The destructor is the class's first non-inline virtual function as declared,
// so under the generic Itanium C++ ABI it is the key function and this unit
// (which defines it, __forceinline) emits the vtable. The Apple arm64 C++ ABI
// differs: a key function that turns out to be defined inline stops being the
// key function, and the next one takes its place (UIStaticItem::Paint, in
// UI/Buttons/UITextButton.cpp). But UITextButton.cpp never sees the inline
// definition, still takes the destructor as the key function and leaves the
// vtable to this unit; no unit emits it and the link fails ("vtable for
// UIStaticItem"). Compiling the destructor without `inline` here makes it the
// key function in every unit again.
//
// The class's header (and everything it includes) is read first with the
// normal __forceinline, so only the destructor defined in the .cpp is affected.
#include "UI/Buttons/UIStaticItem.h"

#pragma push_macro("__forceinline")
#undef __forceinline
#define __forceinline
#include "UI/Buttons/UIStaticItem.cpp"
#pragma pop_macro("__forceinline")
