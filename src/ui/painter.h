// Draws the interface: boxes, text, pictures and item icons. Lengths are in units: the window is always 720 units high,
// divided by the interface scale.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "render/gl.h"
#include "render/models.h"
#include "render/textures.h"

namespace bc {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(Vec2 p) const { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
    Rect inset(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    Vec2 middle() const { return {x + w * 0.5f, y + h * 0.5f}; }
};

using Rgba = uint32_t;   // 0xRRGGBBAA
constexpr Rgba faded(Rgba c, float a) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 255) * (a < 0 ? 0.f : a > 1 ? 1.f : a)); }

namespace theme {   // light on dark stone
constexpr Rgba text = 0xF4F4F2FF, dim = 0xB4B6B8FF, faint = 0x84878BFF, accent = 0xFFD75EFF, hot = 0xFFFFA0FF;
constexpr Rgba panel = 0x3A3C42FF, slot = 0x1F2125FF, slotHot = 0x4B4F58FF, light = 0x74787FFF, dark = 0x17181BFF;
}

enum class Align { Left, Centre, Right };

class Painter {
public:
    Painter(const Textures& textures, Models& models);

    void begin(int width, int height, float scale);        // pixels, interface scale
    void end(gl::Stream& stream, GLuint target = 0);
    float width() const { return float(pixels_[0]) / unit_; }
    float height() const { return float(pixels_[1]) / unit_; }
    Vec2 toUnits(Vec2 pixels) const { return pixels * (1.f / unit_); }

    void box(Rect r, Rgba c, float radius = 0);
    void gradient(Rect r, Rgba top, Rgba bottom, float radius = 0);
    void frame(Rect r, Rgba c, float width = 1.f, float radius = 0);
    void shadow(Rect r, Rgba c, float soft, float radius = 0);
    void bevel(Rect r, Rgba light, Rgba dark, float width = 2);      // edges as if lit from the upper left; swap the colours for a hollow
    void panel(Rect r);                                               // the plate behind slots and lists
    void hollow(Rect r, Rgba fill = theme::slot);                     // a slot or a field, sunk into it
    void stone(Rect r, Rgba tint);                                    // rock from the game's own texture: the face of buttons
    void logo(float x, float y, float width);                         // the name of the game, built of grass, earth and stone; x = middle
    void text(Vec2 at, std::string_view s, float size, Rgba c = theme::text, Align align = Align::Left, bool shaded = false);   // at: left, middle or right of the line's top
    float measure(std::string_view s, float size) const;
    std::vector<std::string> wrap(std::string_view s, float size, float width) const;
    void picture(Rect r, int layer, Rgba tint = 0xFFFFFFFF, Rect part = {0, 0, 16, 16});   // of the block and item textures, in texels
    void item(Rect r, ItemId i, Rgba tint = 0xFFFFFFFF);
    void image(Rect r, const gl::Texture& t, Rect part = {0, 0, 1, 1}, Rgba tint = 0xFFFFFFFF);   // three different ones per frame
    void clip(Rect r) { clip_ = {r.x * unit_, r.y * unit_, (r.x + r.w) * unit_, (r.y + r.h) * unit_}; }
    void unclip() { clip_ = {-1e6f, -1e6f, 1e6f, 1e6f}; }

    const Textures& textures() const { return textures_; }

private:
    enum Mode { Box, Text, Icon, Picture, Image, Shadow, BlockFace };
    struct Element { Vec4 rect, uv, clip; uint32_t colour, second; float radius, border; float mode, layer, pad[2]; };   // as ui.vert reads it
    struct Glyph { float u = 0, v = 0, w = 0, h = 0, x = 0, y = 0, advance = 0; };

    void loadFont();
    const Glyph& glyph(uint32_t code) const;
    Element& add(Rect r, Mode mode, Rgba c);
    Rect iconCell(ItemId i);
    void drawIcon(ItemId i, int cell);

    static constexpr int kIcon = 96, kSheet = 2016, kColumns = kSheet / kIcon;
    const Textures& textures_;
    Models& models_;
    gl::Shader shader_, icon_;
    gl::VertexArray layout_, bare_;
    gl::Texture font_, icons_, iconColour_, iconDepth_;
    gl::Target iconTarget_, sheetTarget_;
    std::vector<Glyph> glyphs_;            // by code, up to 0x2FFF
    float fontEm_ = 10;                    // dots in a line of text
    std::unordered_map<uint32_t, int> cells_;
    std::vector<std::pair<ItemId, int>> waiting_;
    std::vector<Element> elements_;
    std::vector<const gl::Texture*> images_;
    int stone_, logoTop_, logoEarth_, logoRock_;
    int pixels_[2] = {1280, 720};
    float unit_ = 1;
    Vec4 clip_{-1e6f, -1e6f, 1e6f, 1e6f};
};

// Reads UTF-8 one character after the other; 0 at the end.
uint32_t nextChar(std::string_view s, size_t& at);
void appendChar(std::string& s, uint32_t code);

}  // namespace bc
