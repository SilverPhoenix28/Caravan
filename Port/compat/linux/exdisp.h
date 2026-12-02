// Linux stand-in for <exdisp.h>. Client/Browser/WebBrowser.h only holds
// pointers to these interfaces; the port's browser stub never creates them.
#pragma once

#include "windows.h"

struct IUnknown;
struct IWebBrowser2;
