#pragma once

// Reuse Dagor's ImGui config (asserts, obsolete-API policy) but drop FreeType:
// the standalone tool uses the built-in rasterizer to stay dependency-light.
#include "imconfig.h"
#undef IMGUI_ENABLE_FREETYPE
