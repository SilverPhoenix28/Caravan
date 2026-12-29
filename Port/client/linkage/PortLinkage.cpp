// Out-of-line copies the client links against but no unit emits in the port.
//
// CTokenizer::operator[] is defined inline in Utility/Text/Tokenizer.h, but
// Client/Session/Session.cpp declares its own CTokenizer with a non-inline
// operator[] and calls it. MSVC happens to emit an out-of-line copy elsewhere;
// GCC and Clang inline every use. Taking the address from a global with
// external linkage forces the (inline, COMDAT) definition to be emitted.
//
// std::list<CGameObject*>::push_back: Contents/Actors/GameObject.cpp includes
// the matching build's linkage prelude of EffectPrim.cpp, which declares it
// `extern template` (the original instantiates it in World/WorldActors.cpp's
// prelude, which the port does not use). libstdc++ still gets a copy from the
// units that use it implicitly. libc++ (macOS) marks its members hidden and
// excluded from explicit instantiation, so they are only emitted where they
// are inlined away, and GameObject.cpp's call is left unresolved. An explicit
// instantiation here provides it.
//
// EquipmentProperties::CEquipmentPropertiesMgr::GetInstance (fn_05654) is
// defined inline in Contents/Messenger/EquipmentProperties.h, while
// Client/Application/Launcher.cpp and Client/Mode/GameModePackets.cpp call it
// through the plain declaration in EquipmentPropertiesMgr.h. Since the rodecomp
// sync up to c27a36f03 moved its callers into EquipmentPropertyStore.cpp, GCC
// inlines every use there and emits no copy (Clang still does). Kept the same
// way as CTokenizer::operator[].
//
// ITEM_INFO::GetItemId is inline in Contents/Items/ItemInfoInline.h, which only
// some of the units that call it include. Kept the same way.
#include <list>
#include <string>

#include "Contents/Items/ItemInfoInline.h"
#include "Contents/Messenger/EquipmentProperties.h"
#include "Utility/Text/Tokenizer.h"

class CGameObject;
#if defined(_LIBCPP_VERSION)
template void std::list<CGameObject*>::push_back(CGameObject*&&);
#endif

std::string& (CTokenizer::*volatile g_portKeepTokenizerIndex)(int) = &CTokenizer::operator[];

EquipmentProperties::CEquipmentPropertiesMgr* (*volatile g_portKeepEquipmentPropertiesInstance)() =
    &EquipmentProperties::CEquipmentPropertiesMgr::GetInstance;

int (ITEM_INFO::*volatile g_portKeepItemInfoGetItemId)() const = &ITEM_INFO::GetItemId;
