// The pages outside the game: title, worlds, new world, settings, pause, death.
#pragma once
#include <string>
#include <vector>

#include "game/saves.h"
#include "ui/map_preview.h"
#include "ui/settings.h"
#include "ui/widgets.h"

namespace bc {

class Menus {
public:
    enum class Page { Title, Worlds, Create, Settings, Pause, Dead };
    enum class Wish { None, Play, Resume, Leave, Quit, Respawn, Changed };   // Changed: settings must be applied

    explicit Menus(const std::string& gpu);
    void show(Page p);
    Wish draw(Ui& ui, Settings& settings, Input& input, const gl::Texture& picture, float time);
    void back();                                  // Escape
    Page page() const { return page_; }
    bool capturing() const { return key_ >= 0; }  // the next key is for a setting
    WorldInfo world;                              // for Wish::Play
    MapPreview preview;                           // may already hold the planet of that world

private:
    Wish title(Ui& ui, float time);
    Wish worlds(Ui& ui);
    Wish create(Ui& ui);
    Wish settings(Ui& ui, Settings& s, Input& input);
    Wish pause(Ui& ui);
    Wish dead(Ui& ui);
    void heading(Ui& ui, const std::string& text);
    void rollSeed();

    std::string gpu_, splash_;
    Page page_ = Page::Title, before_ = Page::Title;
    std::vector<WorldInfo> list_;
    int chosen_ = 0, tab_ = 0, key_ = -1, mode_ = 0;
    bool sure_ = false;                           // asked before deleting
    float scroll_ = 0;
    std::string name_, seed_;
};

}  // namespace bc
