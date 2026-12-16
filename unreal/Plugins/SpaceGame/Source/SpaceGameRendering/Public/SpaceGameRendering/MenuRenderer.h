#pragma once

class FCanvas;
struct ImDrawData;
class UTexture2D;

namespace ioj {
SPACEGAMERENDERING_API auto create_menu_atlas(ImDrawData const& data) -> UTexture2D*;
SPACEGAMERENDERING_API void draw_menu(FCanvas& canvas, ImDrawData const& data, UTexture2D& atlas);
}
