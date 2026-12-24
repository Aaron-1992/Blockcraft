#include "render/textures.h"

#include <cmath>
#include <filesystem>

#include "core/files.h"
#include "core/jobs.h"
#include "core/log.h"
#include "world/block.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace bc {
namespace fs = std::filesystem;

namespace {

float toLinear(uint8_t v) {
    static const auto table = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) { const float c = float(i) / 255.f; t[size_t(i)] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
        return t;
    }();
    return table[v];
}
uint8_t toSrgb(float v) { v = clamp01(v); return uint8_t((v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.f / 2.4f) - 0.055f) * 255.f + 0.5f); }
uint8_t toByte(float v) { return uint8_t(clamp01(v) * 255.f + 0.5f); }

bool read(const fs::path& file, Textures::Pixels& out) {
    const auto bytes = readFile(file);
    if (!bytes) return false;
    int w = 0, h = 0, n = 0;
    uint8_t* p = stbi_load_from_memory(bytes->data(), int(bytes->size()), &w, &h, &n, 4);
    const bool ok = p && w == Textures::kSize && h == Textures::kSize;
    if (ok) std::copy(p, p + out.size(), out.begin());
    stbi_image_free(p);
    return ok;
}

// One texture with its smaller copies, as floats.
struct Chain {
    std::vector<Vec4> level[Textures::kLevels];
    Chain() { for (int l = 0; l < Textures::kLevels; ++l) level[l].resize(size_t(256 >> (2 * l))); }
};

template <class F> void halve(Chain& c, int l, F average) {
    const int n = Textures::kSize >> l;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const Vec4* s = c.level[l - 1].data();
            const int w = n * 2, i = y * 2 * w + x * 2;
            c.level[l][size_t(y * n + x)] = average(s[i], s[i + 1], s[i + w], s[i + w + 1]);
        }
}

float covered(const std::vector<Vec4>& v, float scale) { int n = 0; for (const Vec4& p : v) n += p.w * scale >= 0.5f; return float(n) / float(v.size()); }

}  // namespace

int Textures::layer(const std::string& path) const {
    const auto it = byPath_.find(path);
    if (it != byPath_.end()) return it->second;
    logf("No texture named %s", path.c_str());
    return 0;
}

bool Textures::load() {
    const fs::path root = gl::assets() / "textures";
    std::vector<std::string> paths;
    for (const std::string& n : BlockRegistry::get().textureNames()) paths.push_back("blocks/" + n);
    for (int k = 0; k < 10; ++k) paths.push_back("blocks/destroy_" + std::to_string(k));   // cracks
    paths.push_back("blocks/smoke");      // particles and rain wear real textures now
    paths.push_back("blocks/raindrop");
    for (const char* folder : {"items", "creatures"}) {
        std::vector<std::string> names;
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(root / folder, ec)) {
            const std::string s = utf8(e.path().stem());
            if (e.path().extension() == ".png" && !s.ends_with("_n") && !s.ends_with("_s")) names.push_back(std::string(folder) + "/" + s);
        }
        std::sort(names.begin(), names.end());
        paths.insert(paths.end(), names.begin(), names.end());
    }
    const size_t count = paths.size();
    colour_.assign(count, {});
    normal_.assign(count, {});
    surface_.assign(count, {});
    average_.assign(count, {});
    for (size_t i = 0; i < count; ++i) byPath_[paths[i]] = int(i);

    // In tinted opaque blocks alpha is a share of colour, not a hole.
    std::vector<uint8_t> opaque(count, 0);
    for (const Block& b : BlockRegistry::get().all())
        if (hasFlag(b.first, kOpaque) || b.shape == Shape::Path) {
            for (const FaceTexture& f : b.faces) opaque[f.texture] = 1;
        }

    std::vector<uint8_t> colours[kLevels], normals[kLevels], surfaces[kLevels];
    for (int l = 0; l < kLevels; ++l) for (auto* v : {&colours[l], &normals[l], &surfaces[l]}) v->resize(count * size_t(1024 >> (2 * l)));
    std::atomic<int> missing{0};
    parallelFor(int(count), [&](int from, int to) {
        for (int t = from; t < to; ++t) {
            const auto i = size_t(t);
            if (!read(root / (paths[i] + ".png"), colour_[i])) {
                ++missing;
                logf("Texture missing: %s", paths[i].c_str());
                for (size_t p = 0; p < 256; ++p) { const bool odd = (p ^ p >> 4) & 8; colour_[i][p * 4] = odd ? 255 : 0; colour_[i][p * 4 + 2] = odd ? 255 : 0; colour_[i][p * 4 + 3] = 255; }
            }
            if (!read(root / (paths[i] + "_n.png"), normal_[i])) for (size_t p = 0; p < 1024; p += 4) { normal_[i][p] = normal_[i][p + 1] = 128; normal_[i][p + 2] = normal_[i][p + 3] = 255; }
            if (!read(root / (paths[i] + "_s.png"), surface_[i])) for (size_t p = 0; p < 1024; p += 4) { surface_[i][p] = 40; surface_[i][p + 1] = 10; surface_[i][p + 2] = 0; surface_[i][p + 3] = 255; }

            Chain c, n, s;
            for (size_t p = 0; p < 256; ++p) {
                const uint8_t *a = &colour_[i][p * 4], *b = &normal_[i][p * 4], *d = &surface_[i][p * 4];
                c.level[0][p] = {toLinear(a[0]), toLinear(a[1]), toLinear(a[2]), float(a[3]) / 255.f};
                n.level[0][p] = {float(b[0]) / 127.5f - 1.f, float(b[1]) / 127.5f - 1.f, float(b[2]) / 255.f, float(b[3]) / 255.f};
                s.level[0][p] = {float(d[0]) / 255.f, float(d[1]), float(d[2]), d[3] == 255 ? 0.f : float(d[3]) / 255.f};
            }
            const bool solid = opaque[i];
            const float cover = covered(c.level[0], 1.f);
            for (int l = 1; l < kLevels; ++l) {
                halve(c, l, [&](Vec4 a, Vec4 b, Vec4 d, Vec4 e) {
                    Vec4 r;
                    const float wa = solid ? 1.f : a.w + 1e-3f, wb = solid ? 1.f : b.w + 1e-3f, wd = solid ? 1.f : d.w + 1e-3f, we = solid ? 1.f : e.w + 1e-3f, w = wa + wb + wd + we;
                    r.x = (a.x * wa + b.x * wb + d.x * wd + e.x * we) / w;
                    r.y = (a.y * wa + b.y * wb + d.y * wd + e.y * we) / w;
                    r.z = (a.z * wa + b.z * wb + d.z * wd + e.z * we) / w;
                    r.w = (a.w + b.w + d.w + e.w) * 0.25f;
                    return r;
                });
                halve(n, l, [](Vec4 a, Vec4 b, Vec4 d, Vec4 e) { return Vec4{(a.x + b.x + d.x + e.x) * 0.25f, (a.y + b.y + d.y + e.y) * 0.25f, (a.z + b.z + d.z + e.z) * 0.25f, (a.w + b.w + d.w + e.w) * 0.25f}; });
                // reflectance and porosity are codes, not amounts: take the middle texel instead of an average
                halve(s, l, [](Vec4 a, Vec4 b, Vec4 d, Vec4 e) { return Vec4{(a.x + b.x + d.x + e.x) * 0.25f, a.y, a.z, (a.w + b.w + d.w + e.w) * 0.25f}; });
            }
            average_[i] = c.level[kLevels - 1][0];
            for (int l = 0; l < kLevels; ++l) {
                const size_t texels = size_t(256 >> (2 * l));
                float scale = 1.f;   // keep as many texels solid as in the full picture, or leaves and grass thin out far away
                if (!solid && l > 0 && cover > 0.f && cover < 1.f) while (scale < 4.f && covered(c.level[l], scale) < cover) scale *= 1.06f;
                for (size_t p = 0; p < texels; ++p) {
                    uint8_t *a = &colours[l][(i * texels + p) * 4], *b = &normals[l][(i * texels + p) * 4], *d = &surfaces[l][(i * texels + p) * 4];
                    const Vec4 &k = c.level[l][p], &m = n.level[l][p], &q = s.level[l][p];
                    a[0] = toSrgb(k.x); a[1] = toSrgb(k.y); a[2] = toSrgb(k.z); a[3] = toByte(k.w * scale);
                    b[0] = toByte(m.x * 0.5f + 0.5f); b[1] = toByte(m.y * 0.5f + 0.5f); b[2] = toByte(m.z); b[3] = toByte(m.w);
                    // bumps too small to see make a surface rougher
                    float bumps = 0;
                    if (l > 0) {
                        const int across = kSize >> l, size = 1 << l, x0 = int(p) % across * size, y0 = int(p) / across * size;
                        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) { const Vec4& f = n.level[0][size_t((y0 + y) * kSize + x0 + x)]; const float dx = f.x - m.x, dy = f.y - m.y; bumps += dx * dx + dy * dy; }
                        bumps /= float(size * size);
                    }
                    const float rough = (1.f - q.x) * (1.f - q.x);
                    d[0] = toByte(1.f - std::sqrt(std::min(1.f, std::sqrt(rough * rough + 0.6f * bumps)))); d[1] = uint8_t(q.y); d[2] = uint8_t(q.z); d[3] = q.w <= 0.f ? 255 : uint8_t(std::min(254.f, q.w * 255.f + 0.5f));
                    if (l == 0) d[0] = surface_[i][p * 4];
                }
            }
        }
    });

    auto upload = [&](gl::Texture& t, GLenum format, std::vector<uint8_t> (&levels)[kLevels], GLenum filter, GLenum minFilter) {
        t.makeArray(format, kSize, kSize, int(count), kLevels, filter, GL_REPEAT);
        for (int l = 0; l < kLevels; ++l) glTextureSubImage3D(t.id(), l, 0, 0, 0, kSize >> l, kSize >> l, GLsizei(count), GL_RGBA, GL_UNSIGNED_BYTE, levels[l].data());
        glTextureParameteri(t.id(), GL_TEXTURE_MIN_FILTER, minFilter);
        glTextureParameterf(t.id(), GL_TEXTURE_MAX_ANISOTROPY, 8.f);   // grazing views sample many texels per pixel: anisotropy is what stops the horizon crawling
    };
    // Colour texels stay nearest when magnified, as asked; the mip *choice* blends (a hard mip jump is the distance crawl), anisotropy does the rest.
    upload(colourArray_, GL_SRGB8_ALPHA8, colours, GL_NEAREST, GL_NEAREST_MIPMAP_LINEAR);
    // Normals are smooth: linear filtering everywhere, so relief shading has no texel steps and no outlines round texels.
    upload(normalArray_, GL_RGBA8, normals, GL_LINEAR, GL_LINEAR_MIPMAP_LINEAR);
    upload(surfaceArray_, GL_RGBA8, surfaces, GL_NEAREST, GL_NEAREST_MIPMAP_NEAREST);   // contains codes, which must not be blended
    logf("%zu textures loaded, %d missing", count, missing.load());
    return missing == 0;
}

}  // namespace bc
