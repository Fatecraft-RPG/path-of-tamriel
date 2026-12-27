#pragma once

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <PrismaUI_API.h>

// Windows turns this name into something else, but Skyrim has a function called that.
#undef PlaySound

#include "pot/engine.h"

namespace logs = SKSE::log;
using namespace std::literals;
