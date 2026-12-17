// stdafx.h : include file for standard system include files,
// or project specific include files that are used frequently, but
// are changed infrequently
//

#pragma once

#ifdef XENON_FORGE
// Open-source Xenon Forge SDK, no XDK (see xf/xdk_compat.h).
#include "xf/xdk_compat.h"
#else
#include <xtl.h>
#include <xboxmath.h>
#include <xkelib.h>
#include <fstream>
#include <string>
#include <stdio.h>
#endif

using namespace std;
