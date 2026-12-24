// What the player can choose, kept in settings.txt in the user folder.
#pragma once
#include <array>
#include <string>

#include "render/renderer.h"

namespace bc {

enum class Action : uint8_t { Forward, Back, Left, Right, Jump, Sneak, Sprint, Inventory, Drop, Pick, Camera, HideHud, Debug, Screenshot, Zoom, GameMode, DebugView, Count };
struct ActionInfo { const char* name; const char* label; int key; };
extern const ActionInfo kActions[size_t(Action::Count)];

struct Settings {
    static constexpr const char* kPresets[6] = {"Low", "Medium", "High", "Ultra", "Insane", "Custom"};

    GraphicsOptions graphics;
    int preset = 2;                 // index in kPresets
    bool tuning = true;             // go down a preset when the picture is not smooth; ends when the player chooses
    float fov = 70, sensitivity = 1, scale = 1, volume = 0.8f, music = 0.45f;
    bool invertY = false, bobbing = true, vsync = true, fullscreen = false;
    std::array<int, size_t(Action::Count)> keys{};

    Settings();
    bool load();                    // false when there is no file yet
    void read(std::string_view lines);   // name=value, one per line; settings that are not named stay as they are
    void save() const;
    void applyPreset(int p);
    static int guessPreset(const std::string& gpu);
};

}  // namespace bc
