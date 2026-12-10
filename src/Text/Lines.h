#pragma once

#include "hxef/Plugin.h"

#include "hxef/Parts.h"
#include "hxef/Settings.h"
#include "hxef/Text.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// The library's own sentences by their key, for the files that say them and
// the reader that picks the player's language. Key, EnglishLine, Pick, Say,
// PickFor and SayFor are in hxef/Text.h. Private to this folder.

// 1 Key per line of Hxef Core's lang/en.ini, named as there, CORE_KEY_COUNT and
// CORE_ENGLISH, every line's English in en.ini's order. The build writes it into
// the build folder from en.ini, see xmake/texts.lua.
#include "hxef/CoreKeys.h"
