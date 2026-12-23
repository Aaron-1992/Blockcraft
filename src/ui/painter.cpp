#include "ui/painter.h"

#include <cmath>
#include <fstream>
#include <sstream>

#include "core/files.h"
#include "core/log.h"
#include "stb/stb_image.h"

namespace bc {

namespace { constexpr uint32_t inMemory(Rgba c) { return c >> 24 | (c >> 8 & 0xFF00) | (c & 0xFF00) << 8 | c << 24; } }   // bytes in the order r, g, b, a

uint32_t nextChar(std::string_view s, size_t& at) {
    if (at >= s.size()) return 0;
    const auto b = uint8_t(s[at++]);
    int more = b < 0x80 ? 0 : b < 0xE0 ? 1 : b < 0xF0 ? 2 : 3;
    uint32_t c = more == 0 ? b : b & (0x3Fu >> more);
    for (; more > 0 && at < s.size(); --more) c = c << 6 | (uint8_t(s[at++]) & 0x3Fu);
    return c ? c : '?';
}
void appendChar(std::string& s, uint32_t c) {
    if (c < 0x80) s += char(c);
    else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
    else { s += char(0xF0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
}

Painter::Painter(const Textures& textures, Models& models) : textures_(textures), models_(models) {
    stone_ = textures.layer("blocks/stone");
    logoTop_ = textures.layer("blocks/grass_block_side");
    logoEarth_ = textures.layer("blocks/dirt");
    logoRock_ = textures.layer("blocks/cobblestone");
    shader_ = gl::Shader("ui.vert", "ui.frag");
    icon_ = gl::Shader("icon.vert", "icon.frag", {"MODEL"});
    layout_.create();
    glVertexArrayElementBuffer(layout_.id(), gl::quadIndices().id());
    auto attribute = [&](GLuint i, int n, GLenum type, bool unit, size_t at) {
        glEnableVertexArrayAttrib(layout_.id(), i);
        glVertexArrayAttribFormat(layout_.id(), i, n, type, unit, GLuint(at));
        glVertexArrayAttribBinding(layout_.id(), i, 0);
    };
    attribute(0, 4, GL_FLOAT, false, offsetof(Element, rect));
    attribute(1, 4, GL_FLOAT, false, offsetof(Element, uv));
    attribute(2, 4, GL_FLOAT, false, offsetof(Element, clip));
    attribute(3, 4, GL_UNSIGNED_BYTE, true, offsetof(Element, colour));
    attribute(4, 4, GL_UNSIGNED_BYTE, true, offsetof(Element, second));
    attribute(5, 4, GL_FLOAT, false, offsetof(Element, radius));
    glVertexArrayBindingDivisor(layout_.id(), 0, 1);
    bare_.create();
    glVertexArrayElementBuffer(bare_.id(), gl::quadIndices().id());
    icons_.make2D(GL_RGBA8, kSheet, kSheet, 2);
    sheetTarget_.create();
    sheetTarget_.attach({&icons_});
    iconColour_.make2D(GL_RGBA8, kIcon * 3, kIcon * 3);
    iconDepth_.make2D(GL_DEPTH_COMPONENT32F, kIcon * 3, kIcon * 3);
    iconTarget_.create();
    iconTarget_.attach({&iconColour_}, &iconDepth_);
    loadFont();
}

void Painter::loadFont() {
    const auto png = readFile(gl::assets() / "fonts/ui.png");
    std::ifstream table(gl::assets() / "fonts/ui.txt");
    int w = 0, h = 0, n = 0;
    uint8_t* px = png ? stbi_load_from_memory(png->data(), int(png->size()), &w, &h, &n, 1) : nullptr;
    if (!px || !table) { logf("The font is missing"); w = h = 1; }
    font_.make2D(GL_R8, w, h);   // one texel per dot; the shader keeps their edges sharp
    if (px) glTextureSubImage2D(font_.id(), 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    std::string word;
    table >> word >> fontEm_;
    glyphs_.assign(0x3000, {});
    uint32_t code;
    for (Glyph g; table >> code >> g.u >> g.v >> g.w >> g.h >> g.x >> g.y >> g.advance;) if (code < glyphs_.size()) glyphs_[code] = g;
}

const Painter::Glyph& Painter::glyph(uint32_t code) const {
    const Glyph& g = glyphs_[code < glyphs_.size() ? code : '?'];
    return g.advance > 0 ? g : glyphs_['?'];
}

void Painter::begin(int width, int height, float scale) {
    pixels_[0] = std::max(width, 1);
    pixels_[1] = std::max(height, 1);
    unit_ = std::max(0.5f, std::min(float(height) / 720.f, float(width) / 1080.f) * scale);
    elements_.clear();
    images_.clear();
    unclip();
}

Painter::Element& Painter::add(Rect r, Mode mode, Rgba c) {
    Element e{};
    e.rect = {r.x * unit_, r.y * unit_, r.w * unit_, r.h * unit_};
    e.clip = clip_;
    e.colour = e.second = inMemory(c);
    e.mode = float(mode);
    elements_.push_back(e);
    return elements_.back();
}

void Painter::box(Rect r, Rgba c, float radius) { add(r, Box, c).radius = radius * unit_; }
void Painter::gradient(Rect r, Rgba top, Rgba bottom, float radius) {
    Element& e = add(r, Box, top);
    e.second = inMemory(bottom);
    e.radius = radius * unit_;
}
void Painter::frame(Rect r, Rgba c, float width, float radius) {
    Element& e = add(r, Box, c);
    e.radius = radius * unit_;
    e.border = std::max(1.f, std::round(width * unit_));
}
void Painter::shadow(Rect r, Rgba c, float soft, float radius) {
    Element& e = add({r.x - soft, r.y - soft, r.w + 2 * soft, r.h + 2 * soft}, Shadow, c);
    e.radius = radius * unit_;
    e.border = soft * unit_;
}

float Painter::measure(std::string_view s, float size) const {
    float w = 0;
    size_t at = 0;
    while (const uint32_t c = nextChar(s, at)) w += glyph(c).advance;
    return w * size / fontEm_;
}

void Painter::text(Vec2 at, std::string_view s, float size, Rgba c, Align align, bool shaded) {
    if (align != Align::Left) at.x -= measure(s, size) * (align == Align::Centre ? 0.5f : 1.f);
    const float k = size / fontEm_;
    at.x = std::round(at.x * unit_) / unit_;
    at.y = std::round(at.y * unit_) / unit_;
    for (int pass = shaded ? 0 : 1; pass < 2; ++pass) {
        Vec2 pen = pass ? at : Vec2{at.x + k, at.y + k};
        size_t i = 0;
        while (const uint32_t code = nextChar(s, i)) {
            const Glyph& g = glyph(code);
            if (g.w > 0) {
                Element& e = add({pen.x + g.x * k, pen.y + g.y * k, g.w * k, g.h * k}, Text, pass ? c : faded(0x000000B0, float(c & 255) / 255.f));
                e.uv = {g.u / float(font_.width), g.v / float(font_.height), g.w / float(font_.width), g.h / float(font_.height)};
            }
            pen.x += g.advance * k;
        }
    }
}

std::vector<std::string> Painter::wrap(std::string_view s, float size, float width) const {
    std::vector<std::string> lines(1);
    std::istringstream words{std::string(s)};
    for (std::string w; words >> w;) {
        const std::string longer = lines.back().empty() ? w : lines.back() + " " + w;
        if (measure(longer, size) <= width || lines.back().empty()) lines.back() = longer;
        else lines.push_back(w);
    }
    return lines;
}

void Painter::picture(Rect r, int layer, Rgba tint, Rect part) {
    Element& e = add(r, Picture, tint);
    e.uv = {part.x / 16.f, part.y / 16.f, part.w / 16.f, part.h / 16.f};
    e.layer = float(layer);
}

void Painter::image(Rect r, const gl::Texture& t, Rect part, Rgba tint) {
    size_t k = 0;
    while (k < images_.size() && images_[k] != &t) ++k;
    if (k == images_.size()) images_.push_back(&t);
    if (k > 2) return;
    Element& e = add(r, Image, tint);
    e.uv = {part.x, part.y, part.w, part.h};
    e.layer = float(k);
}

void Painter::bevel(Rect r, Rgba light, Rgba dark, float w) {
    w = std::max(1.f, std::round(w * unit_)) / unit_;
    box({r.x, r.y, r.w, w}, light);
    box({r.x, r.y + w, w, r.h - w}, light);
    box({r.x + w, r.y + r.h - w, r.w - w, w}, dark);
    box({r.x + r.w - w, r.y + w, w, r.h - 2 * w}, dark);
}
void Painter::panel(Rect r) {
    shadow({r.x + 2, r.y + 6, r.w, r.h}, 0x000000A0, 16);
    box({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, 0x000000FF, 2);
    box(r, theme::panel);
    bevel(r, theme::light, 0x222428FF, 3);
}
void Painter::hollow(Rect r, Rgba fill) {
    box(r, fill);
    bevel(r, theme::dark, 0x5C6068FF, 2);
}

void Painter::stone(Rect r, Rgba tint) {
    constexpr float tile = 32;
    for (float y = 0; y < r.h; y += tile)
        for (float x = 0; x < r.w; x += tile) {
            const float w = std::min(tile, r.w - x), h = std::min(tile, r.h - y);
            picture({r.x + x, r.y + y, w, h}, stone_, tint, {0, 0, w / tile * 16, h / tile * 16});
        }
}

void Painter::logo(float x, float y, float width) {
    static constexpr const char* letters[10][7] = {   // B L O C K C R A F T
        {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}, {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}, {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."},
        {".####", "#....", "#....", "#....", "#....", "#....", ".####"}, {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}, {".####", "#....", "#....", "#....", "#....", "#....", ".####"},
        {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}, {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}, {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}, {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}};
    const float cell = std::round(width / 59.f * unit_) / unit_, x0 = std::round((x - cell * 29.5f) * unit_) / unit_;
    for (int l = 0; l < 10; ++l)   // a dark glow sets the letters off from whatever is behind them
        for (int r = 0; r < 7; ++r)
            for (int c = 0; c < 5; ++c) if (letters[l][r][c] == '#') shadow({x0 + float(l * 6 + c) * cell, y + float(r) * cell, cell, cell}, 0x00000088, cell * 1.1f, cell * 0.5f);
    for (int pass = 0; pass < 5; ++pass)   // from the back to the front, so that the letters have a depth
        for (int l = 0; l < 10; ++l)
            for (int r = 0; r < 7; ++r)
                for (int c = 0; c < 5; ++c) {
                    if (letters[l][r][c] != '#') continue;
                    const float d = float(4 - pass) * cell * 0.13f;
                    const Rect at{x0 + float(l * 6 + c) * cell + d * 0.4f, y + float(r) * cell + d, cell + 0.4f, cell + 0.4f};
                    const bool open = r == 0 || letters[l][r - 1][c] != '#';
                    Element& e = add(at, BlockFace, 0x7DB347FF);
                    e.uv = {0, 0, 1, 1};
                    e.radius = open ? 1.f : 0.f;   // takes on the green
                    e.layer = float(open ? logoTop_ : r < 3 ? logoEarth_ : logoRock_);
                    e.second = inMemory(pass < 4 ? 0x3C3C40FF : 0xFFFFFFFF);
                    if (pass == 4) {
                        box(at, 0xFFF6E030);
                        const float w = std::max(1.f, std::round(cell * 0.09f * unit_)) / unit_;
                        if (open) box({at.x, at.y, at.w, w}, 0xFFFFFF60);
                        if (c == 0 || letters[l][r][c - 1] != '#') box({at.x, at.y, w, at.h}, 0xFFFFFF30);
                        if (c == 4 || letters[l][r][c + 1] != '#') box({at.x + at.w - w, at.y, w, at.h}, 0x00000050);
                    }
                }
}

Rect Painter::iconCell(ItemId i) {
    auto it = cells_.find(i);
    if (it == cells_.end()) {
        it = cells_.emplace(i, int(cells_.size()) % (kColumns * kColumns)).first;
        waiting_.push_back({i, it->second});
    }
    const float s = 1.f / float(kColumns);
    return {float(it->second % kColumns) * s, float(it->second / kColumns) * s, s, s};
}

void Painter::item(Rect r, ItemId i, Rgba tint) {
    if (!i) return;
    Tint land;
    const int layer = models_.picture(i, land);
    if (layer >= 0) {
        static constexpr Rgba colours[4] = {0xFFFFFFFF, 0x86B14EFF, 0x6E9C3EFF, 0x4F8FD0FF};
        const Rgba c = colours[size_t(land)];
        picture(r.inset(r.w * 0.06f), layer, land == Tint::None ? tint : (c & 0xFFFFFF00u) | (tint & 255u));
        return;
    }
    const Rect c = iconCell(i);
    add(r, Icon, tint).uv = {c.x, 1.f - c.y, c.w, -c.h};
}

// Icons of blocks are drawn once, large, when they are first needed.
void Painter::drawIcon(ItemId i, int cell) {
    const Model& m = models_.item(i);
    const Vec3 span = m.high - m.low, middle = (m.low + m.high) * 0.5f;
    const float size = 1.21f / std::max({span.x, span.y, span.z, 0.62f});
    const Mat4 at = Mat4::scale({size, size, size * 0.4f}) * Mat4::rotateX(radians(30.f)) * Mat4::rotateY(radians(135.f)) * Mat4::translate(-middle);
    iconTarget_.bind(kIcon * 3, kIcon * 3);
    const float none[4] = {0, 0, 0, 0}, far = 0.f;
    glClearNamedFramebufferfv(iconTarget_.id(), GL_COLOR, 0, none);
    glClearNamedFramebufferfv(iconTarget_.id(), GL_DEPTH, 0, &far);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GEQUAL);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(bare_.id());
    for (GLuint r = 0; r < 3; ++r) glVertexAttrib4f(r, at.at(0, int(r)), at.at(1, int(r)), at.at(2, int(r)), at.at(3, int(r)));
    static constexpr Vec3 land[4] = {{1, 1, 1}, {0.24f, 0.44f, 0.08f}, {0.16f, 0.34f, 0.05f}, {0.08f, 0.27f, 0.62f}};
    const Vec3 c = land[size_t(m.tint)];
    glVertexAttrib4f(5, c.x, c.y, c.z, 1);
    models_.quads().bind(GL_SHADER_STORAGE_BUFFER, 0);
    textures_.bind();
    icon_.use();
    for (const auto& [first, count] : {std::pair{m.solid, m.solids}, std::pair{m.cutout, m.cutouts}})
        if (count) { icon_.set("uCutout", first == m.cutout && m.cutouts ? 1 : 0); glDrawElementsBaseVertex(GL_TRIANGLES, GLsizei(count * 6), GL_UNSIGNED_INT, nullptr, GLint(first * 4)); }
    const int x = cell % kColumns * kIcon, y = cell / kColumns * kIcon;
    // one step of halving by the hardware, the rest by the shader that draws the interface
    glBlitNamedFramebuffer(iconTarget_.id(), sheetTarget_.id(), 0, 0, kIcon * 3, kIcon * 3, x, kSheet - y - kIcon, x + kIcon, kSheet - y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
}

void Painter::end(gl::Stream& stream, GLuint target) {
    if (!waiting_.empty()) {
        for (const auto& [i, cell] : waiting_) drawIcon(i, cell);
        waiting_.clear();
        glGenerateTextureMipmap(icons_.id());
    }
    if (elements_.empty()) return;
    const size_t at = stream.write(elements_.data(), elements_.size(), 16);
    if (at == SIZE_MAX) return;
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, pixels_[0], pixels_[1]);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    textures_.bind();
    font_.bind(3);
    icons_.bind(4);
    for (size_t k = 0; k < images_.size() && k < 3; ++k) images_[k]->bind(5 + int(k));
    shader_.use().set("uSize", Vec2{float(pixels_[0]), float(pixels_[1])});
    glBindVertexArray(layout_.id());
    glVertexArrayVertexBuffer(layout_.id(), 0, stream.id(), GLintptr(at), sizeof(Element));
    glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr, GLsizei(elements_.size()));
    glDisable(GL_BLEND);
}

}  // namespace bc
