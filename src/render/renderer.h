// Draws a frame: shadows, geometry, light, water, sky and the finishing touches.
#pragma once
#include <memory>

#include "render/actors.h"
#include "render/chunks.h"
#include "render/distant.h"
#include "render/gl.h"
#include "render/sky.h"
#include "render/specks.h"
#include "render/textures.h"
#include "render/view.h"

namespace bc {

struct GraphicsOptions {
    int nearChunks = 10;           // full detail
    int farBlocks = 4096;          // distant terrain, 0 = none
    float farDetail = 2.f;
    bool skipHidden = true;        // leave out land behind other land
    float renderScale = 1.f;
    int shadows = 2;               // 0 off, 1 small, 2 good, 3 fine
    int clouds = 2;                // 0 off, 1 simple, 2 good
    bool mist = true, reflections = true, parallax = true, smoothing = true, bushyLeaves = true, bloom = true, sway = false;
    int debugView = 0;               // bits: 1 hitboxes, 2 chunk borders, 4 wireframe
    float gamma = 2.2f;
    bool operator==(const GraphicsOptions&) const = default;
};

// What the game tells the renderer about one frame.
struct Scene {
    DVec3 eye;
    float yaw = 0, pitch = 0, roll = 0, fovY = 1.2f;
    double time = 0.4;             // days
    float seconds = 0;             // running, for waves and wind
    float rain = 0, wetness = 0, snow = 0, overcast = 0, lightning = 0;
    float hurt = 0;
    int medium = 0;                // the eye is in: 0 air, 1 water, 2 lava
    Vec3 mediumColour{0.2f, 0.5f, 0.6f};
    float skyLight = 1;            // at the eye, 0..1
    Vec4 handLight;                // colour and reach of a light the player carries
    const Session* session = nullptr;   // creatures, things and particles; nullptr = only the land
    float between = 1;             // how far it is from the last tick to the next
    bool outline = false, showPlayer = false;
    int debug = 0;
    Hands hands;
};
Vec3 lookDirection(float yaw, float pitch);   // yaw 0 = north (-Z), growing to the right

class Renderer {
public:
    explicit Renderer(JobSystem& jobs);

    void setWorld(World* world);   // nullptr when leaving
    void setOptions(const GraphicsOptions& o);
    const GraphicsOptions& options() const { return options_; }
    // Draws the world into `target` (0 = the window).
    void render(const Scene& scene, int width, int height, GLuint target = 0);
    // Makes and uploads meshes for a point of view without drawing; returns how much of what it needs is there, 0..1.
    float prepare(const Scene& scene, int width, int height);
    void beginFrame() { stream_.beginFrame(); }
    void endFrame() { stream_.endFrame(); timer.nextFrame(); }

    const Textures& textures() const { return textures_; }
    gl::Stream& stream() { return stream_; }
    ChunkRenderer& chunks() { return chunks_; }
    DistantTerrain& distant() { return distant_; }
    Models& models() { return actors_.models(); }
    gl::Timer timer;
    float exposure() const { return exposure_; }

private:
    struct FrameBlock;
    // Shadow maps, each reaching further than the one before. They hold the land and are kept until the player, the light or a
    // block has moved. The nearest is then drawn at once, the others in pieces over several frames into a spare layer that
    // takes the place of the old one. Creatures are added to copies of the two near ones.
    struct Cascade {
        Mat4 matrix;               // for positions relative to `eye`
        DVec3 eye;
        Vec3 light;                // where it came from when the map was drawn
        float reach = 0, radius = 1, texel = 1, time = 0;
        uint32_t version = 0;      // of the meshes
        int layer = 0;
        bool valid = false, due = false;   // due: to be drawn in this frame
    };
    static constexpr int kSpare = 4, kLive = 5, kShadowLayers = 7;   // layers after those of the four maps

    void resize(int w, int h);
    void buildShaders();
    void fillFrame(const Scene& s, int w, int h);
    void planShadows(const Scene& s);
    void aim(Cascade& c, int index, float reach, const Scene& s) const;
    void drawShadows();
    void drawShadow(const Cascade& c, bool detailed, ChunkRenderer::Casters& casters, uint32_t atMost);
    void drawGeometry();
    void drawLand();
    void drawClouds();
    void drawMist();
    void drawLight();
    void drawWater();
    void smooth();
    void drawBloom();
    void measure();
    void finish(int w, int h, GLuint target, float hurt);
    void buildCloudNoise();
    void buildLandMap(const Atlas& atlas);

    GraphicsOptions options_;
    World* world_ = nullptr;
    Textures textures_;
    gl::Stream stream_;
    ChunkRenderer chunks_;
    DistantTerrain distant_;
    Occlusion occlusion_;
    Actors actors_;
    Specks specks_;
    SkyRenderer skyRenderer_;
    View view_;
    Mat4 look_;                    // from the world to the camera, without its position
    SkyState sky_;

    gl::Shader solid_, fading_, canopy_, cutout_, shadowSolid_, shadowCutout_, clouds_, mist_, light_, water_, taa_, bloomDown_, bloomUp_, final_;
    gl::Texture depth_, depthCopy_, colour_, normal_, material_, lightmap_, scene_, sceneCopy_, history_[2], cloud_[2], volume_, shadow_, bloom_[6], noise_, land_, soft_;
    gl::Target geometry_, lit_, waterTarget_, historyTarget_[2], cloudTarget_[2], volumeTarget_, shadowTarget_[kShadowLayers], bloomTarget_[6], softTarget_;
    gl::Buffer meter_[3];          // brightness of the last three frames
    std::vector<Vec4> meterValues_;
    int metered_ = 0;
    std::array<Cascade, 4> cascades_;
    std::array<Cascade, 2> live_;  // the near ones with creatures
    struct { int index = -1; Cascade map; ChunkRenderer::Casters casters; uint32_t piece = 0; } growing_;   // the map being drawn in pieces
    ChunkRenderer::Casters casters_;
    int spare_ = kSpare;
    Mat4 previous_;                // view and projection of the last frame, without jitter
    DVec3 previousEye_;
    float exposure_ = 0.2f, underground_ = 0, adapted_ = 1.f;
    int width_ = 0, height_ = 0, frame_ = 0, now_ = 0, settled_ = 0;
    bool fresh_ = true;            // no history yet
    double lastTime_ = -1;
    float lastSeconds_ = 0;
};

}  // namespace bc
