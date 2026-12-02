// Out-of-line copies the client links against but no unit emits in the port.
//
// CTokenizer::operator[] is defined inline in Utility/Text/Tokenizer.h, but
// Client/Session/Session.cpp declares its own CTokenizer with a non-inline
// operator[] and calls it. MSVC happens to emit an out-of-line copy elsewhere;
// GCC and Clang inline every use. Taking the address from a global with
// external linkage forces the (inline, COMDAT) definition to be emitted.
#include <string>

#include "Utility/Text/Tokenizer.h"

std::string& (CTokenizer::*volatile g_portKeepTokenizerIndex)(int) = &CTokenizer::operator[];
