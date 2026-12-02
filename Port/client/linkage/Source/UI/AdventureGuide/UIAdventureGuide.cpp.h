// Port linkage prelude for Source/UI/AdventureGuide/UIAdventureGuide.cpp,
// force-included before the unit like the matching build's
// Source/Linkage/Source/UI/AdventureGuide/UIAdventureGuide.cpp.h.
//
// CUIListBoxEx<T, D>::OnCreate is a template member defined in this .cpp only.
// The class's vtable is emitted by other units, which therefore reference
// these specialisations without being able to instantiate them. The original
// prelude requests them explicitly; the port keeps only those lines (the rest
// of the original steers MSVC 14.29 STL internals).
#pragma once

#include "Contents/AdventureGuide/AdventureGuideMgr.h"
#include "UI/AdventureGuide/UIAdventureGuide.h"
#include "UI/Lists/UIListBoxTemplate.h"

template void CUIListBoxEx<AdventureGuide::CUIItemInfo, AdventureGuide::CItemData>::OnCreate(int, int);
template void CUIListBoxEx<AdventureGuide::CUIMonsterInfo, AdventureGuide::CMonsterData>::OnCreate(int, int);
template void CUIListBoxEx<AdventureGuide::CUIQuestInfo, AdventureGuide::CQuestInfo>::OnCreate(int, int);
template void CUIListBoxEx<AdventureGuide::CUITabInfo, Guide_Intro::Contents>::OnCreate(int, int);
