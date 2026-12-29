// Port linkage prelude for Source/UI/Quest/UIQuestDisplay.cpp, force-included before the unit.
//
// UIRenewQuestUI.cpp specialises CUIListBoxEx<...>::SelectIndex for the quest
// list, and only the original linkage prelude declares it here. Without the
// declaration this unit instantiates the generic version: MSVC then reports a
// duplicate symbol, GCC and Clang may silently call the wrong one.
#pragma once

#include "UI/Quest/UIRenewQuestUI.h"

template <>
bool CUIListBoxEx<RenewQuestUI::CUIQuestItem, unsigned long>::SelectIndex(int index);
