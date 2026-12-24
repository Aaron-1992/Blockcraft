#include "render/actors.h"

#include <algorithm>
#include <cmath>

#include "game/session.h"

namespace bc {
namespace {

// --- how creatures are built: boxes in sixteenths of a block, front towards -Z, feet at y = 0 ----------------------------

enum class Limb : uint8_t { Body, Head, LegA, LegB, ArmA, ArmB, WingA, WingB, Tail, Orbit };
struct Part {
    Limb limb;
    float px, py, pz;              // the joint it turns around
    float x, y, z;                 // lower corner towards the front left
    float w, h, d;
    const char* texture;
    const char* face = nullptr;    // on the front
    float turnX = 0, turnY = 0, turnZ = 0;
    bool wool = false;
};

const std::vector<Part>& partsOf(Creature c) {
    using enum Limb;
    static const std::vector<Part> sheep{
        {Body, 0, 0, 0, -4, 8, -7, 8, 7, 14, "sheep_skin"}, {Body, 0, 0, 0, -5, 7, -8, 10, 9, 16, "sheep_wool", nullptr, 0, 0, 0, true},
        {Head, 0, 14, -7, -3, 11.5f, -13, 6, 6, 7, "sheep_skin", "sheep_face"}, {Head, 0, 14, -7, -3.5f, 14.5f, -11.5f, 7, 4, 6, "sheep_wool", nullptr, 0, 0, 0, true},
        {Head, 0, 14, -7, -5, 14, -9.5f, 2, 1, 2, "sheep_skin"}, {Head, 0, 14, -7, 3, 14, -9.5f, 2, 1, 2, "sheep_skin"},
        {LegA, -3, 8, -5, -4.5f, 0, -6.5f, 3, 8, 3, "sheep_skin"}, {LegB, 3, 8, -5, 1.5f, 0, -6.5f, 3, 8, 3, "sheep_skin"},
        {LegB, -3, 8, 5, -4.5f, 0, 3.5f, 3, 8, 3, "sheep_skin"}, {LegA, 3, 8, 5, 1.5f, 0, 3.5f, 3, 8, 3, "sheep_skin"}};
    static const std::vector<Part> cow{
        {Body, 0, 0, 0, -6, 9, -9, 12, 10, 18, "cow_hide"}, {Body, 0, 0, 0, -2, 8, 3, 4, 1, 5, "player_skin"},
        {Head, 0, 18, -9, -4, 14, -15, 8, 8, 6, "cow_leg", "cow_face"}, {Head, 0, 18, -9, -6, 20, -13, 2, 1, 1, "antler"}, {Head, 0, 18, -9, 4, 20, -13, 2, 1, 1, "antler"},
        {Head, 0, 18, -9, -6, 21, -13, 1, 2, 1, "antler"}, {Head, 0, 18, -9, 5, 21, -13, 1, 2, 1, "antler"},
        {LegA, -4, 9, -7, -6, 0, -9, 4, 9, 4, "cow_leg"}, {LegB, 4, 9, -7, 2, 0, -9, 4, 9, 4, "cow_leg"},
        {LegB, -4, 9, 7, -6, 0, 5, 4, 9, 4, "cow_leg"}, {LegA, 4, 9, 7, 2, 0, 5, 4, 9, 4, "cow_leg"},
        {Tail, 0, 18, 9, -0.5f, 9, 9, 1, 9, 1, "cow_leg", nullptr, 0.12f}};
    static const std::vector<Part> boar{
        {Body, 0, 0, 0, -5, 5, -7, 10, 9, 15, "boar_hide"}, {Body, 0, 0, 0, -1, 14, -7, 2, 1, 11, "boar_hide"},
        {Head, 0, 9, -7, -4, 5, -13, 8, 7, 6, "boar_hide", "boar_face"}, {Head, 0, 9, -7, -2, 5, -14.5f, 4, 3, 2, "boar_hide"},
        {Head, 0, 9, -7, -4.5f, 11.5f, -9, 2, 2, 1, "boar_hide", nullptr, 0, 0, 0.3f}, {Head, 0, 9, -7, 2.5f, 11.5f, -9, 2, 2, 1, "boar_hide", nullptr, 0, 0, -0.3f},
        {LegA, -3, 5, -5, -4.5f, 0, -6.5f, 3, 5, 3, "boar_hide"}, {LegB, 3, 5, -5, 1.5f, 0, -6.5f, 3, 5, 3, "boar_hide"},
        {LegB, -3, 5, 5, -4.5f, 0, 4, 3, 5, 3, "boar_hide"}, {LegA, 3, 5, 5, 1.5f, 0, 4, 3, 5, 3, "boar_hide"},
        {Tail, 0, 12, 8, -0.5f, 8, 8, 1, 4, 1, "boar_hide", nullptr, 0.3f}};
    static const std::vector<Part> deer{
        {Body, 0, 0, 0, -4, 12, -7, 8, 8, 15, "deer_fur"}, {Body, 0, 18, -6, -2, 16, -8, 4, 9, 4, "deer_fur", nullptr, 0.35f},
        {Head, 0, 24, -8, -3, 22, -14, 6, 6, 7, "deer_fur", "deer_face"}, {Head, 0, 24, -8, -5, 27, -8.5f, 2, 3, 1, "deer_fur", nullptr, 0, 0, 0.5f}, {Head, 0, 24, -8, 3, 27, -8.5f, 2, 3, 1, "deer_fur", nullptr, 0, 0, -0.5f},
        {Head, 0, 24, -8, -3, 28, -9, 1, 6, 1, "antler", nullptr, 0, 0, 0.25f}, {Head, 0, 24, -8, 2, 28, -9, 1, 6, 1, "antler", nullptr, 0, 0, -0.25f},
        {Head, 0, 24, -8, -6, 31, -9, 3, 1, 1, "antler", nullptr, 0, 0, 0.25f}, {Head, 0, 24, -8, 3, 31, -9, 3, 1, 1, "antler", nullptr, 0, 0, -0.25f},
        {LegA, -2.5f, 12, -5, -3.5f, 0, -6, 2, 12, 2, "deer_leg"}, {LegB, 2.5f, 12, -5, 1.5f, 0, -6, 2, 12, 2, "deer_leg"},
        {LegB, -2.5f, 12, 6, -3.5f, 0, 5, 2, 12, 2, "deer_leg"}, {LegA, 2.5f, 12, 6, 1.5f, 0, 5, 2, 12, 2, "deer_leg"},
        {Tail, 0, 19, 8, -1, 15, 8, 2, 4, 1, "wolf_belly", nullptr, 0.4f}};
    static const std::vector<Part> hare{
        {Body, 0, 0, 0, -2.5f, 2, -2, 5, 5, 7, "hare_fur"}, {Head, 0, 6, -2, -2.5f, 4, -6, 5, 5, 5, "hare_fur", "hare_face"},
        {Head, 0, 6, -2, -2, 9, -3, 1, 5, 2, "hare_fur", nullptr, -0.2f}, {Head, 0, 6, -2, 1, 9, -3, 1, 5, 2, "hare_fur", nullptr, -0.2f},
        {LegA, 0, 3, -1, -2, 0, -2, 1, 3, 1, "hare_fur"}, {LegA, 0, 3, -1, 1, 0, -2, 1, 3, 1, "hare_fur"},
        {LegB, 0, 3, 3, -3, 0, 1, 2, 2, 4, "hare_fur"}, {LegB, 0, 3, 3, 1, 0, 1, 2, 2, 4, "hare_fur"}, {Tail, 0, 5, 5, -1, 4, 5, 2, 2, 2, "wolf_belly"}};
    static const std::vector<Part> hen{
        {Body, 0, 0, 0, -3, 4, -4, 6, 6, 8, "hen_feathers"}, {Head, 0, 9, -3, -2, 8, -5.5f, 4, 6, 3, "hen_feathers", "hen_face"},
        {Head, 0, 9, -3, -1, 10, -7.5f, 2, 1, 2, "hen_leg"}, {Head, 0, 9, -3, -0.5f, 8, -6.5f, 1, 2, 1, "comb"}, {Head, 0, 9, -3, -0.5f, 14, -5, 1, 1, 3, "comb"},
        {WingA, -3, 9, 0, -4, 5, -3, 1, 4, 6, "hen_wing"}, {WingB, 3, 9, 0, 3, 5, -3, 1, 4, 6, "hen_wing"}, {Tail, 0, 9, 4, -2, 8, 3, 4, 4, 2, "hen_wing", nullptr, -0.5f},
        {LegA, -1.5f, 4, 0, -2, 0, 0, 1, 4, 1, "hen_leg"}, {LegB, 1.5f, 4, 0, 1, 0, 0, 1, 4, 1, "hen_leg"}, {LegA, -1.5f, 4, 0, -3, 0, -2, 3, 1, 3, "hen_leg"}, {LegB, 1.5f, 4, 0, 0, 0, -2, 3, 1, 3, "hen_leg"}};
    static const std::vector<Part> wolf{
        {Body, 0, 0, 0, -3, 7, -1, 6, 6, 9, "wolf_fur"}, {Body, 0, 0, 0, -4, 6.5f, -6, 8, 7, 6, "wolf_fur"}, {Head, 0, 11, -6, -3, 8.5f, -10, 6, 6, 4, "wolf_fur", "wolf_face"},
        {Head, 0, 11, -6, -1.5f, 8.5f, -13, 3, 3, 4, "wolf_belly"}, {Head, 0, 11, -6, -0.5f, 10.8f, -13.3f, 1, 1, 1, "spider_shell"}, {Head, 0, 11, -6, -3, 14, -8, 2, 2, 1, "wolf_fur"}, {Head, 0, 11, -6, 1, 14, -8, 2, 2, 1, "wolf_fur"},
        {LegA, -2, 8, -4, -3, 0, -5, 2, 8, 2, "wolf_fur"}, {LegB, 2, 8, -4, 1, 0, -5, 2, 8, 2, "wolf_fur"}, {LegB, -2, 8, 6, -3, 0, 5, 2, 8, 2, "wolf_fur"}, {LegA, 2, 8, 6, 1, 0, 5, 2, 8, 2, "wolf_fur"},
        {Tail, 0, 12, 8, -1, 4, 7, 2, 8, 2, "wolf_belly", nullptr, 0.7f}};
    static const std::vector<Part> trout{
        {Body, 0, 0, 0, -1, 1, -4, 2, 4, 8, "trout_side", "trout_face"}, {Tail, 0, 3, 4, -0.5f, 1, 4, 1, 4, 3, "trout_side"}, {Body, 0, 0, 0, -0.5f, 5, -2, 1, 1, 4, "trout_side"}};
    // The machines that walk the deep places: plate armour, a lit core, piston limbs that come apart into segments.
    static const std::vector<Part> ghoul{
        {Body, 0, 0, 0, -5, 14, -3, 10, 9, 6, "robot_armour", "walker_chest"}, {Body, 0, 0, 0, -4, 11, -2, 8, 3, 4, "robot_joint"},
        {Body, 0, 0, 0, -3.5f, 15, 3, 7, 7, 3, "robot_frame"}, {Body, 0, 0, 0, -2, 23, -2, 4, 2, 4, "robot_joint"},
        {Body, 0, 0, 0, -8, 21, -3, 3, 3, 6, "robot_armour"}, {Body, 0, 0, 0, 5, 21, -3, 3, 3, 6, "robot_armour"},
        {Head, 0, 25, 0, -4, 25, -4, 8, 7, 8, "robot_armour", "walker_face"},
        {Head, 0, 25, 0, 3, 32, -0.5f, 1, 5, 1, "robot_joint", nullptr, 0, 0, 0.22f},
        {Head, 0, 25, 0, 3.6f, 36.5f, -1.2f, 1.6f, 1.6f, 1.6f, "robot_lamp", nullptr, 0, 0, 0.22f},
        {Head, 0, 25, 0, -5, 27, -2, 1.5f, 3, 4, "robot_joint"}, {Head, 0, 25, 0, 3.5f, 27, -2, 1.5f, 3, 4, "robot_joint"},
        {ArmA, -6.5f, 22, 0, -8, 15, -1.5f, 3, 7, 3, "robot_armour"}, {ArmA, -6.5f, 22, 0, -8, 8, -1.5f, 3, 7, 3, "robot_joint"}, {ArmA, -6.5f, 22, 0, -8.5f, 5, -2, 4, 3, 4, "robot_joint"},
        {ArmB, 6.5f, 22, 0, 5, 15, -1.5f, 3, 7, 3, "robot_armour"}, {ArmB, 6.5f, 22, 0, 5, 8, -1.5f, 3, 7, 3, "robot_joint"}, {ArmB, 6.5f, 22, 0, 4.5f, 5, -2, 4, 3, 4, "robot_joint"},
        {LegA, -2.5f, 11, 0, -4, 6, -2, 3, 5, 3, "robot_armour"}, {LegA, -2.5f, 11, 0, -4, 1, -2, 3, 5, 3, "robot_joint"}, {LegA, -2.5f, 11, 0, -4, 0, -3.5f, 3, 1, 5, "robot_armour"},
        {LegB, 2.5f, 11, 0, 1, 6, -2, 3, 5, 3, "robot_armour"}, {LegB, 2.5f, 11, 0, 1, 1, -2, 3, 5, 3, "robot_joint"}, {LegB, 2.5f, 11, 0, 1, 0, -3.5f, 3, 1, 5, "robot_armour"},
        {Body, 0, 0, 0, -2.6f, 22, 4.2f, 1.3f, 4.5f, 1.3f, "robot_joint"}, {Body, 0, 0, 0, 1.3f, 22, 4.2f, 1.3f, 4.5f, 1.3f, "robot_joint"},
        {LegA, -2.5f, 11, 0, -5.6f, 9.4f, -2, 5.2f, 3, 4, "robot_joint"}, {LegB, 2.5f, 11, 0, 0.4f, 9.4f, -2, 5.2f, 3, 4, "robot_joint"},
        {LegA, -2.5f, 11, 0, -4.4f, 5, -3.4f, 3.8f, 2.6f, 1.3f, "robot_armour"}, {LegB, 2.5f, 11, 0, 0.6f, 5, -3.4f, 3.8f, 2.6f, 1.3f, "robot_armour"}};
    static const std::vector<Part> skeleton{
        {Body, 0, 0, 0, -4, 13, -2.5f, 8, 10, 5, "robot_frame", "shooter_chest"}, {Body, 0, 0, 0, -3, 11, -2, 6, 2, 4, "robot_joint"},
        {Body, 0, 0, 0, -2.5f, 24, -2, 5, 2, 4, "robot_joint"}, {Body, 0, 0, 0, 2.5f, 15, 2.5f, 5, 7, 2, "robot_frame"},
        {Head, 0, 26, 0, -3.5f, 26, -3.5f, 7, 6, 7, "robot_frame", "shooter_face"},
        {Head, 0, 26, 0, -3, 32, -0.5f, 0.8f, 6, 0.8f, "robot_joint", nullptr, 0, 0, -0.3f},
        {Head, 0, 26, 0, -3.9f, 37.4f, -2.1f, 1.4f, 1.4f, 1.4f, "robot_eye_red", nullptr, 0, 0, -0.3f},
        {Head, 0, 26, 0, -4.5f, 28, -1.5f, 1, 2.5f, 3, "robot_joint"}, {Head, 0, 26, 0, 3.5f, 28, -1.5f, 1, 2.5f, 3, "robot_joint"},
        {ArmA, -5.5f, 23, 0, -6.5f, 16, -1, 2.5f, 7, 2.5f, "robot_frame"}, {ArmA, -5.5f, 23, 0, -6.5f, 10, -1, 2.5f, 6, 2.5f, "robot_joint"}, {ArmA, -5.5f, 23, 0, -7, 8, -1.5f, 3, 2, 3, "robot_joint"},
        {ArmB, 5.5f, 23, 0, 4, 16, -1, 2.5f, 7, 2.5f, "robot_frame"}, {ArmB, 5.5f, 23, 0, 4, 10, -1, 2.5f, 6, 2.5f, "robot_joint"},
        {ArmB, 5.5f, 23, 0, 3.5f, 9, -7, 4, 3, 9, "robot_joint"}, {ArmB, 5.5f, 23, 0, 4, 10.2f, -11, 2, 1.6f, 4, "robot_frame"}, {ArmB, 5.5f, 23, 0, 4.2f, 10.4f, -13, 1.6f, 1.2f, 2, "robot_eye_red"},
        {LegA, -2, 11, 0, -3, 6, -1.5f, 2.5f, 5, 2.5f, "robot_frame"}, {LegA, -2, 11, 0, -3, 1, -1.5f, 2.5f, 5, 2.5f, "robot_joint"}, {LegA, -2, 11, 0, -3, 0, -3, 2.5f, 1, 4.5f, "robot_frame"},
        {LegB, 2, 11, 0, 0.5f, 6, -1.5f, 2.5f, 5, 2.5f, "robot_frame"}, {LegB, 2, 11, 0, 0.5f, 1, -1.5f, 2.5f, 5, 2.5f, "robot_joint"}, {LegB, 2, 11, 0, 0.5f, 0, -3, 2.5f, 1, 4.5f, "robot_frame"},
        {Head, 0, 26, 0, -0.8f, 32, -4, 1.6f, 1.4f, 4.5f, "robot_frame"}, {Head, 0, 26, 0, -0.5f, 32.3f, -6, 1, 0.9f, 2, "robot_eye_red"},
        {Body, 0, 0, 0, -5.6f, 22.6f, -1.6f, 2, 2, 4, "robot_frame"}, {Body, 0, 0, 0, 3.6f, 22.6f, -1.6f, 2, 2, 4, "robot_frame"},
        {Body, 0, 0, 0, -5.9f, 23.2f, -3.4f, 1.4f, 0.9f, 0.6f, "robot_eye_red"}, {Body, 0, 0, 0, 3.9f, 23.2f, -3.4f, 1.4f, 0.9f, 0.6f, "robot_eye_red"},
        {LegB, 2, 11, 0, 3, 6.5f, -1, 1.2f, 3, 2.6f, "robot_joint"}};
    static const std::vector<Part> spider = [] {
        std::vector<Part> p{{Head, 0, 6, -3, -4, 3, -10, 8, 7, 7, "spider_shell", "spider_face"}, {Body, 0, 0, 0, -3, 4, -3, 6, 6, 6, "spider_shell"}, {Body, 0, 0, 0, -5, 3.5f, 3, 10, 9, 12, "spider_shell"}};
        for (int i = 0; i < 8; ++i) {
            const bool left = i < 4;
            const float turn = (float(i % 4) - 1.5f) * 0.42f;
            p.push_back({i % 2 ? LegA : LegB, left ? -3.f : 3.f, 7, float(i % 4) * 1.4f - 2, left ? -17.f : 3.f, 6, float(i % 4) * 1.4f - 3, 14, 2, 2, "spider_shell", nullptr, 0, left ? turn : -turn, left ? 0.55f : -0.55f});
        }
        return p;
    }();
    static const std::vector<Part> wisp{
        {Body, 0, 4, 0, -2.5f, 1.5f, -2.5f, 5, 5, 5, "wisp_core"}, {Orbit, 0, 4, 0, 5, 3, -1, 2, 2, 2, "wisp_core"}, {Orbit, 0, 4, 0, -7, 4, -1, 2, 2, 2, "wisp_core"}, {Orbit, 0, 4, 0, -1, 2, 5, 1, 1, 1, "wisp_core"}, {Orbit, 0, 4, 0, 0, 5, -6, 1, 1, 1, "wisp_core"}};
    static const std::vector<Part>* all[] = {&sheep, &cow, &boar, &deer, &hare, &hen, &wolf, &trout, &ghoul, &skeleton, &spider, &wisp};
    return *all[size_t(c)];
}

const std::vector<Part>& playerParts() {
    using enum Limb;
    static const std::vector<Part> p{
        {Head, 0, 24, 0, -4, 24, -4, 8, 8, 8, "player_skin", "player_face"}, {Head, 0, 24, 0, -4.4f, 29.4f, -4.4f, 9, 3, 9, "player_hair"}, {Head, 0, 24, 0, -4.4f, 25, 1.6f, 9, 6, 3, "player_hair"},
        {Head, 0, 24, 0, -5.3f, 25, -4.4f, 1.4f, 5, 9, "player_hair"}, {Head, 0, 24, 0, 3.9f, 25, -4.4f, 1.4f, 5, 9, "player_hair"},
        {Body, 0, 0, 0, -4, 12, -2, 8, 12, 4, "player_shirt"}, {ArmA, -6, 22, 0, -8, 12, -2, 4, 6, 4, "player_skin"}, {ArmA, -6, 22, 0, -8, 18, -2, 4, 6, 4, "player_shirt"},
        {ArmB, 6, 22, 0, 4, 12, -2, 4, 6, 4, "player_skin"}, {ArmB, 6, 22, 0, 4, 18, -2, 4, 6, 4, "player_shirt"},
        {LegA, -2, 12, 0, -4, 3, -2, 4, 9, 4, "player_trousers"}, {LegA, -2, 12, 0, -4, 0, -2, 4, 3, 4, "player_boots"},
        {LegB, 2, 12, 0, 0, 3, -2, 4, 9, 4, "player_trousers"}, {LegB, 2, 12, 0, 0, 0, -2, 4, 3, 4, "player_boots"}};
    return p;
}

float mix(float a, float b, float t) { return a + (b - a) * t; }
float mixAngle(float a, float b, float t) { return a + std::remainder(b - a, kTau) * t; }
// Turns +Y towards a direction.
Mat4 upTowards(Vec3 dir) {
    const Vec3 y = normalize(dir), x = normalize(cross(y, Vec3{0, 0, 1})), z = cross(x, y);
    Mat4 m;
    for (int r = 0; r < 3; ++r) { m.at(0, r) = x[r]; m.at(1, r) = y[r]; m.at(2, r) = z[r]; }
    return m;
}
Mat4 around(Vec3 joint, const Mat4& turn) { return Mat4::translate(joint) * turn * Mat4::translate(-joint); }
constexpr float kPx = 1.f / 16.f;

struct Pose {
    float headYaw = 0, headPitch = 0;
    float stride = 0;               // swing of the legs
    float armA = 0, armB = 0;       // lift of the arms: right is A
    float flap = 0, wag = 0, spin = 0;
};

Mat4 poseOf(const Part& p, const Pose& pose) {
    Mat4 turn = Mat4::rotateZ(p.turnZ) * Mat4::rotateY(p.turnY) * Mat4::rotateX(p.turnX);
    switch (p.limb) {
        case Limb::Head: turn = Mat4::rotateY(-pose.headYaw) * Mat4::rotateX(pose.headPitch) * turn; break;
        case Limb::LegA: turn = Mat4::rotateX(pose.stride) * turn; break;
        case Limb::LegB: turn = Mat4::rotateX(-pose.stride) * turn; break;
        case Limb::ArmA: turn = Mat4::rotateX(pose.armA) * turn; break;
        case Limb::ArmB: turn = Mat4::rotateX(pose.armB) * turn; break;
        case Limb::WingA: turn = Mat4::rotateZ(-pose.flap) * turn; break;
        case Limb::WingB: turn = Mat4::rotateZ(pose.flap) * turn; break;
        case Limb::Tail: turn = Mat4::rotateY(pose.wag) * turn; break;
        case Limb::Orbit: turn = Mat4::rotateY(pose.spin) * Mat4::rotateX(pose.spin * 0.3f) * turn; break;
        case Limb::Body: if (pose.spin != 0) turn = Mat4::rotateY(-pose.spin * 0.4f) * Mat4::rotateZ(pose.spin * 0.25f) * turn; break;
    }
    // small joints that hang on the head turn around the head's joint, their own tilt around their own middle
    if (p.limb == Limb::Head && (p.turnX != 0 || p.turnZ != 0)) {
        const Vec3 own = Vec3{p.x + float(p.w) * 0.5f, p.y, p.z + float(p.d) * 0.5f} * kPx;
        return around(Vec3{p.px, p.py, p.pz} * kPx, Mat4::rotateY(-pose.headYaw) * Mat4::rotateX(pose.headPitch)) * around(own, Mat4::rotateZ(p.turnZ) * Mat4::rotateX(p.turnX)) * Mat4::translate(Vec3{p.x, p.y, p.z} * kPx);
    }
    return around(Vec3{p.px, p.py, p.pz} * kPx, turn) * Mat4::translate(Vec3{p.x, p.y, p.z} * kPx);
}

}  // namespace

Vec4 lightAt(const World& world, DVec3 p) {
    const DVec3 q = p - Vec3{0.5f, 0.5f, 0.5f};
    const IVec3 b = q.floor();
    const Vec3 f = q - DVec3{double(b.x), double(b.y), double(b.z)};
    Vec4 sum;
    float weight = 0;
    for (int i = 0; i < 8; ++i) {
        const IVec3 c = b + IVec3{i & 1, i >> 1 & 1, i >> 2};
        if (hasFlag(world.block(c), kOpaque)) continue;
        const float w = (i & 1 ? f.x : 1 - f.x) * (i >> 1 & 1 ? f.y : 1 - f.y) * (i >> 2 ? f.z : 1 - f.z) + 1e-4f;
        const uint16_t l = world.light(c);
        sum.x += w * float(l >> 8 & 15); sum.y += w * float(l >> 4 & 15); sum.z += w * float(l & 15); sum.w += w * float(l >> 12);
        weight += w;
    }
    if (weight <= 0) return {};
    const float k = 1.f / (15.f * weight);
    return {sum.x * k, sum.y * k, sum.z * k, sum.w * k};
}

Actors::Actors(const Textures& t) : textures_(t), models_(t), crack0_(t.layer("blocks/destroy_0")) {
    layout_.create();
    glVertexArrayElementBuffer(layout_.id(), gl::quadIndices().id());
    for (GLuint i = 0; i < 6; ++i) {
        glEnableVertexArrayAttrib(layout_.id(), i);
        glVertexArrayAttribFormat(layout_.id(), i, 4, GL_FLOAT, GL_FALSE, GLuint(i * 16));
        glVertexArrayAttribBinding(layout_.id(), i, 0);
    }
    glVertexArrayBindingDivisor(layout_.id(), 0, 1);
    buildShaders();
}

void Actors::buildShaders() {
    solid_ = gl::Shader("world.vert", "world.frag", {"MODEL"});
    cutout_ = gl::Shader("world.vert", "world.frag", {"MODEL", "CUTOUT"});
    crack_ = gl::Shader("world.vert", "crack.frag", {"MODEL"});
    shadowSolid_ = gl::Shader("shadow.vert", "shadow.frag", {"MODEL"});
    shadowCutout_ = gl::Shader("shadow.vert", "shadow.frag", {"MODEL", "CUTOUT"});
}

int Actors::layer(const char* name) {
    const auto it = layers_.find(name);
    return it != layers_.end() ? it->second : layers_[name] = textures_.layer(std::string("creatures/") + name);
}

void Actors::begin() {
    bodies_.clear();
    hidden_.clear();
    hands_.clear();
    cracks_.clear();
    bodyBatch_ = hiddenBatch_ = handBatch_ = crackBatch_ = {};
}

void Actors::add(std::vector<Piece>& to, const Model& m, const Mat4& at, const Look& look) {
    Instance in;
    for (int r = 0; r < 3; ++r) in.row[r] = {at.at(0, r), at.at(1, r), at.at(2, r), at.at(3, r)};
    in.light = look.light;
    in.glow = look.glow;
    in.tint = look.tint;
    if (m.solids) to.push_back({m.solid, m.solids, false, in});
    if (m.cutouts) to.push_back({m.cutout, m.cutouts, true, in});
}

void Actors::addItem(std::vector<Piece>& to, ItemId i, const Mat4& at, Look look) {
    const Model& m = models_.item(i);
    const Vec3 c = land_[size_t(m.tint)];
    look.tint = {c.x, c.y, c.z, 1};
    add(to, m, at, look);
}

void Actors::addWorld(const Session& s, const View& view, float t, bool showPlayer) {
    if (const Chunk* c = s.world.chunkAt(view.block.x, view.block.z)) {
        const size_t i = size_t((view.block.z & 31) / 8 * 5 + (view.block.x & 31) / 8);
        const uint32_t v[3] = {c->tints.grass[i], c->tints.foliage[i], c->tints.water[i]};
        for (size_t k = 0; k < 3; ++k) land_[k + 1] = {std::pow(float(v[k] & 255) / 255.f, 2.2f), std::pow(float(v[k] >> 8 & 255) / 255.f, 2.2f), std::pow(float(v[k] >> 16 & 255) / 255.f, 2.2f)};
    }
    auto relative = [&](DVec3 p) { return p - view.eye; };
    auto seen = [&](Vec3 r, float size) { return dot(r, r) < 110.f * 110.f && view.sees(r - Vec3{size, 0.5f, size}, r + Vec3{size, size * 1.6f + 0.5f, size}); };
    const float clock = float(double(s.ticks() % 100000) + double(t)) / Session::kTicks;

    for (const Mob& m : s.creatures.all) {
        const DVec3 pos = m.body.between(t);
        const Vec3 r = relative(pos);
        if (!seen(r, 1.6f)) { if (dot(r, r) > 45.f * 45.f) continue; }   // close ones still cast shadows into the picture
        Pose pose;
        const float phase = mix(m.lastWalked, m.walked, t), pace = std::min(1.f, m.pace);
        const float legs = m.body.height > 1.3f ? 3.4f : m.body.height > 0.8f ? 5.f : 9.f;
        pose.stride = std::sin(phase * legs) * 0.75f * pace;
        pose.headYaw = m.headYaw;
        pose.headPitch = m.headPitch;
        pose.wag = std::sin(clock * (m.kind == Creature::Trout ? 9.f : 2.f) + float(m.id)) * (m.kind == Creature::Trout ? 0.5f : 0.25f);
        pose.flap = m.kind == Creature::Hen ? (m.body.grounded ? 0.f : 0.9f + 0.6f * std::sin(clock * 30.f)) : 0.f;
        pose.spin = m.kind == Creature::Wisp ? clock * 1.7f + float(m.id) : 0.f;
        const float strike = m.attack > 10 ? float(m.attack - 10) / 10.f : 0.f;
        if (m.kind == Creature::Ghoul) { pose.armA = 1.35f + 0.08f * std::sin(clock * 1.7f) - strike * 0.9f; pose.armB = 1.35f + 0.08f * std::cos(clock * 1.5f) - strike * 0.9f; }
        if (m.kind == Creature::Skeleton) { const bool aims = m.mood == Mob::Mood::Hunt; pose.armA = aims ? 1.5f : -pose.stride; pose.armB = aims ? 1.45f : pose.stride; }
        Mat4 at = Mat4::translate(r) * Mat4::rotateY(-mixAngle(m.lastYaw, m.yaw, t));
        if (m.dying) at = at * Mat4::rotateZ(std::min(1.f, (float(m.dying) + t) / 12.f) * kPi * 0.5f);
        at = at * Mat4::scale(Vec3{1, 1, 1} * m.scale());
        Look look;
        look.light = lightAt(s.world, pos + Vec3{0, m.body.height * 0.6f, 0});
        if (m.hurt > 0 || m.dying) look.glow = {0.7f, 0.02f, 0.01f, 0.5f};
        for (const Part& p : partsOf(m.kind)) {
            if (p.wool && m.shorn) continue;
            const int skin = layer(p.texture);
            add(bodies_, models_.box(int(p.w + 0.5f), int(p.h + 0.5f), int(p.d + 0.5f), skin, p.face ? layer(p.face) : skin), at * poseOf(p, pose), look);
        }
        // the shooter's blaster is built into its model, so it comes up with the aiming arm on its own
    }

    for (const Drop& d : s.drops) {
        const DVec3 pos = d.body.between(t);
        const Vec3 r = relative(pos);
        if (dot(r, r) > 60.f * 60.f || !seen(r, 0.5f)) continue;
        const Model& m = models_.item(d.stack.item);
        const float age = float(d.age) + t, size = m.flat ? 0.5f : 0.27f / std::max(1.f, m.high.y - m.low.y);
        Look look;
        look.light = lightAt(s.world, pos + Vec3{0, 0.3f, 0});
        const int copies = d.stack.count > 32 ? 4 : d.stack.count > 8 ? 3 : d.stack.count > 1 ? 2 : 1;
        const Mat4 at = Mat4::translate(r + Vec3{0, 0.12f + 0.06f * std::sin(age * 0.1f), 0}) * Mat4::rotateY(age * 0.06f + float(d.stack.item));
        for (int k = 0; k < copies; ++k) {
            const Vec3 o = m.flat ? Vec3{float(k) * 0.03f, float(k) * 0.02f, float(k) * 0.07f} : Vec3{float(k % 2) * 0.09f, float(k) * 0.07f, float(k / 2) * 0.09f};
            const Vec3 middle = (m.low + m.high) * 0.5f;
            addItem(bodies_, d.stack.item, at * Mat4::translate(o) * Mat4::scale(Vec3{size, size, size}) * Mat4::translate({-middle.x, -m.low.y, -middle.z}), look);
        }
    }

    static const ItemId arrow = item("arrow"), snowball = item("snowball");
    for (const Arrow& a : s.arrows) {
        const DVec3 pos{double(t) * (a.pos.x - a.last.x) + a.last.x, double(t) * (a.pos.y - a.last.y) + a.last.y, double(t) * (a.pos.z - a.last.z) + a.last.z};
        const Vec3 r = relative(pos);
        if (!seen(r, 0.7f)) continue;
        Look look;
        look.light = lightAt(s.world, pos - a.vel * 0.01f);
        const Vec3 d = normalize(a.vel);
        const Mat4 turn = Mat4::rotateY(std::atan2(-d.x, -d.z)) * Mat4::rotateX(std::asin(std::clamp(d.y, -1.f, 1.f)));
        if (a.snowball) addItem(bodies_, snowball, Mat4::translate(r) * turn * Mat4::scale({0.35f, 0.35f, 0.35f}) * Mat4::translate({-0.5f, -0.5f, -0.5f}), look);
        else for (int k = 0; k < 2; ++k)   // the picture lies on the diagonal; turn it so that the tip points ahead
            addItem(bodies_, arrow, Mat4::translate(r) * turn * Mat4::rotateZ(float(k) * kPi * 0.5f) * Mat4::rotateY(kPi * 0.5f) * Mat4::rotateZ(-kPi * 0.25f) * Mat4::scale({0.6f, 0.6f, 0.6f}) * Mat4::translate({-0.8f, -0.8f, -0.5f}), look);
    }
    for (const FallingBlock& f : s.falling) {
        const DVec3 pos = f.body.between(t);
        Look look;
        look.light = lightAt(s.world, f.body.middle());
        add(bodies_, models_.block(f.state), Mat4::translate(relative(pos) - Vec3{0.5f, 0, 0.5f}), look);
    }
    for (const LitTnt& b : s.bombs) {
        const DVec3 pos = b.body.between(t);
        Look look;
        look.light = lightAt(s.world, b.body.middle());
        const float grow = b.fuse < 0.4f ? 1.f + (0.4f - b.fuse) * 0.6f : 1.f;
        if (int(b.fuse * 5.f) & 1) look.glow = {1, 1, 1, 0.55f};
        add(bodies_, models_.block(B.tnt), Mat4::translate(relative(pos)) * Mat4::scale({grow, grow, grow}) * Mat4::translate({-0.5f, 0, -0.5f}), look);
    }
    if (!s.player.dead()) addPlayer(showPlayer ? bodies_ : hidden_, s, view, t);
}

void Actors::addPlayer(std::vector<Piece>& to, const Session& s, const View& view, float) {
    const Player& p = s.player;
    Pose pose;
    pose.stride = std::sin(p.walked * 3.f) * 0.8f * p.bob;
    pose.armA = -pose.stride * 0.8f - (p.swing > 0 ? std::sin(p.swing * kPi) * -1.6f : 0.f) + (p.hand().empty() ? 0.f : 0.25f);
    pose.armB = pose.stride * 0.8f;
    pose.headPitch = p.pitch;
    const Mat4 at = Mat4::translate(p.body.pos - view.eye) * Mat4::rotateY(-p.yaw) * (p.sneaking ? Mat4::scale({1, 0.9f, 1}) : Mat4());
    Look look;
    look.light = lightAt(s.world, p.body.middle());
    if (p.pain > 0.5f) look.glow = {0.7f, 0.02f, 0.01f, 0.5f};
    for (const Part& b : playerParts()) {
        const int skin = layer(b.texture);
        add(to, models_.box(int(b.w + 0.5f), int(b.h + 0.5f), int(b.d + 0.5f), skin, b.face ? layer(b.face) : skin), at * Mat4::scale({0.94f, 0.94f, 0.94f}) * poseOf(b, pose), look);
    }
    if (!p.hand().empty()) {
        const Model& m = models_.item(p.hand().item);
        const float size = m.flat ? 0.6f : 0.32f;
        const Mat4 hand = around(Vec3{6, 22, 0} * kPx, Mat4::rotateX(pose.armB + 0.25f)) * Mat4::translate(Vec3{6, 11.5f, -2} * kPx) * Mat4::rotateX(m.flat ? -0.9f : -0.4f) * Mat4::rotateY(m.flat ? kPi * 0.5f : 0.4f) * Mat4::scale({size, size, size}) * Mat4::translate(m.flat ? Vec3{-0.25f, -0.25f, -0.5f} : Vec3{-0.5f, -0.5f, -0.5f});
        addItem(to, p.hand().item, at * Mat4::scale({0.94f, 0.94f, 0.94f}) * hand, look);
    }
}

// Poses are given as seen by the player: x right, y up, -z ahead, in blocks.
void Actors::addHands(const Hands& h, const Session& s, const View& view, const Mat4& look, float fovY) {
    if (!h.visible) return;
    Mat4 back;   // from the player's view to the world
    for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) back.at(c, r) = look.at(r, c);
    const float k = std::tan(fovY * 0.5f) / std::tan(radians(33.f));   // the hand keeps its size when the field of view changes
    Look l;
    l.light = lightAt(s.world, view.eye);
    const float raise = 1.f - (1.f - h.equip) * (1.f - h.equip), beat = h.walked * 1.55f;
    const float hit = std::sin(std::sqrt(h.swing) * kPi), whip = std::sin(h.swing * h.swing * kPi);
    const Mat4 frame = back * Mat4::scale({k, k, 1}) * Mat4::translate({h.sway[0] + std::sin(beat) * 0.018f * h.bob, h.sway[1] - std::fabs(std::cos(beat)) * 0.022f * h.bob - (1.f - raise) * 0.55f, 0});

    // The arm, from the shoulder to the fist. It is there holding something too, and the thing sits in the fist.
    const Vec3 shoulder{0.66f, -0.80f, -0.22f}, fist{0.40f - hit * 0.30f, -0.33f + hit * 0.10f - whip * 0.12f, -0.78f - whip * 0.18f};
    {
        const Mat4 arm = frame * Mat4::translate(shoulder) * upTowards(fist - shoulder);
        const int skin = layer("player_skin"), shirt = layer("player_shirt");
        const float length = bc::length(fist - shoulder) * 16.f / 12.f;
        const Mat4 size = Mat4::scale({0.60f, length, 0.60f});
        add(hands_, models_.box(4, 6, 4, skin, skin), arm * size * Mat4::translate(Vec3{-2, 6, -2} * kPx), l);
        add(hands_, models_.box(4, 6, 4, shirt, shirt), arm * size * Mat4::translate(Vec3{-2, 0, -2} * kPx), l);
    }
    if (h.item == 0) return;
    const Item& i = itemInfo(h.item);
    const Model& m = models_.item(h.item);
    if (i.places && info(i.places).emission) {   // held, a lamp shines as brightly as placed; the eye's own light would leave it dark
        const uint16_t e = info(i.places).emission;
        l.light.x = std::max(l.light.x, float(e >> 8 & 15) / 15.f * 0.9f);
        l.light.y = std::max(l.light.y, float(e >> 4 & 15) / 15.f * 0.9f);
        l.light.z = std::max(l.light.z, float(e & 15) / 15.f * 0.9f);
    }
    Mat4 at = frame;
    const float bite = i.kind == ItemKind::Food ? std::min(1.f, h.pull * 5.f) : 0.f;
    if (bite > 0) at = at * Mat4::translate({-0.38f * bite, 0.08f + 0.03f * std::fabs(std::sin(h.pull * 21.f)), 0.12f * bite});
    if (i.kind == ItemKind::Tool) {   // the head leans forward and to the middle; a blow swings it down
        at = at * Mat4::translate(fist + Vec3{0.08f, -0.06f, -0.04f}) * Mat4::rotateX(-whip * 1.15f) * Mat4::rotateZ(whip * 0.35f) * Mat4::rotateY(radians(-66.f)) * Mat4::rotateZ(radians(60.f)) * Mat4::scale({0.62f, 0.62f, 0.62f}) * Mat4::translate({-0.24f, -0.24f, -0.47f});
    } else if (i.kind == ItemKind::Bow) {
        at = at * Mat4::translate(fist + Vec3{0.04f, -0.04f, -0.02f} + Vec3{-0.26f * h.pull, 0.12f * h.pull, 0.08f * h.pull}) * Mat4::rotateY(radians(-72.f - 6.f * h.pull)) * Mat4::rotateZ(radians(45.f)) * Mat4::scale({0.70f, 0.70f, 0.70f}) * Mat4::translate({-0.5f, -0.5f, -0.47f});
    } else if (m.flat) {
        at = at * Mat4::translate(fist + Vec3{0.08f, -0.02f, -0.03f}) * Mat4::rotateX(-whip * 0.5f) * Mat4::rotateY(radians(-14.f) + hit * 0.4f) * Mat4::rotateZ(radians(4.f)) * Mat4::scale({0.40f, 0.40f, 0.40f}) * Mat4::translate({-0.5f, -0.45f, -0.47f});
    } else {
        const Vec3 span = m.high - m.low, middle = (m.low + m.high) * 0.5f;
        const float size = 0.38f / std::max({span.x, span.y, span.z, 0.8f});
        at = at * Mat4::translate(fist + Vec3{0.14f, -0.06f, -0.08f}) * Mat4::rotateY(radians(-46.f) + hit * 0.6f) * Mat4::rotateX(-whip * 0.4f) * Mat4::scale({size, size, size}) * Mat4::translate(-middle);
    }
    addItem(hands_, h.item, at, l);
}

Actors::Batch Actors::write(std::vector<Piece>& pieces, gl::Stream& stream) {
    Batch b;
    if (pieces.empty()) return b;
    std::sort(pieces.begin(), pieces.end(), [](const Piece& x, const Piece& y) { return x.cutout != y.cutout ? y.cutout : x.first < y.first; });
    if (stream.left() < pieces.size() * (sizeof(Instance) + sizeof(gl::DrawCommand)) + 512) return b;
    const auto instances = stream.take(pieces.size() * sizeof(Instance), 16), commands = stream.take(pieces.size() * sizeof(gl::DrawCommand), 4);
    auto* in = static_cast<Instance*>(instances.data);
    auto* c = static_cast<gl::DrawCommand*>(commands.data);
    int n = -1;
    uint32_t last = ~0u;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        in[i] = p.in;
        if (p.first != last) {
            c[++n] = {p.count * 6, 0, 0, int32_t(p.first * 4), uint32_t(i)};
            ++(p.cutout ? b.cutout : b.solid);
            last = p.first;
        }
        ++c[n].instances;
    }
    b.commands = commands.offset;
    b.instances = instances.offset;
    return b;
}

void Actors::upload(gl::Stream& stream) {
    stream_ = stream.id();
    bodyBatch_ = write(bodies_, stream);
    hiddenBatch_ = write(hidden_, stream);
    handBatch_ = write(hands_, stream);
    crackBatch_ = write(cracks_, stream);
}

void Actors::addCrack(IVec3 pos, BlockState s, float progress, const View& view) {
    Look look;
    look.glow = {float(crack0_ + std::clamp(int(progress * 10.f), 0, 9)), 0, 0, 0};
    add(cracks_, models_.block(s, false), Mat4::translate(view.relative(pos.x, pos.y, pos.z)), look);
}

void Actors::drawCracks() const {
    if (cracks_.empty()) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    for (GLuint i = 1; i < 4; ++i) glColorMaski(i, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.f, 4.f);
    submit(crackBatch_, crack_, crack_);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    for (GLuint i = 1; i < 4; ++i) glColorMaski(i, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_BLEND);
}

void Actors::submit(const Batch& b, const gl::Shader& solid, const gl::Shader& cutout) const {
    if (!b.solid && !b.cutout) return;
    glBindVertexArray(layout_.id());
    glVertexArrayVertexBuffer(layout_.id(), 0, stream_, GLintptr(b.instances), sizeof(Instance));
    models_.quads().bind(GL_SHADER_STORAGE_BUFFER, 0);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, stream_);
    glDisable(GL_CULL_FACE);
    if (b.solid) { solid.use(); glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, reinterpret_cast<const void*>(b.commands), b.solid, 0); }
    if (b.cutout) { cutout.use(); glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, reinterpret_cast<const void*>(b.commands + size_t(b.solid) * sizeof(gl::DrawCommand)), b.cutout, 0); }
}

void Actors::draw() const { submit(bodyBatch_, solid_, cutout_); }

void Actors::drawHands() const {
    if (!handBatch_.solid && !handBatch_.cutout) return;
    glDepthRangef(0.4f, 1.f);   // always in front of the world; taa.frag knows these depths
    submit(handBatch_, solid_, cutout_);
    glDepthRangef(0.f, 1.f);
}

void Actors::drawShadow(const Mat4& cascade, const gl::Texture& colours) const {
    colours.bind(0);
    shadowSolid_.set("uCascade", cascade);
    shadowCutout_.set("uCascade", cascade);
    submit(bodyBatch_, shadowSolid_, shadowCutout_);
    submit(hiddenBatch_, shadowSolid_, shadowCutout_);
}

}  // namespace bc
