// Port replacement unit for Source/UI/Acceptance/UIChooseSellBuyWnd.cpp (see
// RODECOMP_PORT_REPLACED in Port/sources.cmake): the original, plus an
// out-of-line copy of CSession::GetTraitStat.
//
// Upstream defines CSession::GetTraitStat `inline` in this unit (fn_12119, to
// match the original), while Client/Mode/GameMode.cpp and
// UI/Status/UIBasicInfoWnd.cpp call it through the plain declaration in
// Client/Session/Session.h. MSVC keeps an out-of-line COMDAT copy here, as the
// original executable has; GCC and Clang inline every use in this unit and
// emit none, which leaves the other callers unresolved. Taking its address
// from a global with external linkage forces the copy to be emitted, the same
// way client/linkage/PortLinkage.cpp keeps CTokenizer::operator[].
#include "UI/Acceptance/UIChooseSellBuyWnd.cpp"

int (CSession::*volatile g_portKeepSessionGetTraitStat)(int) = &CSession::GetTraitStat;
