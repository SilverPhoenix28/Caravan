// Port linkage prelude for Source/UI/ProbabilityTable/UIProbabilityTable.cpp, force-included before the unit.
//
// The unit uses CUIListBoxEx<...>::SelectItem before it declares the explicit
// specialisation, which only MSVC accepts; declare it first.
#pragma once

#include "UI/ProbabilityTable/UIProbabilityTable.h"

template <>
void CUIListBoxEx<ProbabilityTable::CUIItem, ProbabilityTable::CItemData>::SelectItem(CUIListItem* item);
