// Plays the recordings in assets/sounds around the listener, the weather, and now and then a piece of assets/music.
// tools/sounds/make.py made the files; <name>_0.ogg, <name>_1.ogg ... are variations of one sound.
#pragma once
#include <filesystem>
#include <memory>
#include <vector>

#include "game/events.h"

namespace bc {

class JobSystem;

struct Listener {
    DVec3 pos;
    float yaw = 0;
    float rain = 0, night = 0, water = 0, cave = 0;  // how loud each loop is
    float hall = 0;                                   // echo, 0 outside .. 1 deep below
    bool under = false;                               // head under water: everything is muffled
    enum class Mood { Silent, Day, Night, Deep, Title } mood = Mood::Silent;
};

class Audio {
public:
    explicit Audio(JobSystem& jobs, const std::filesystem::path& assets, bool silent = false);   // silent = no device
    ~Audio();
    void setVolume(float sounds, float music);
    void setListener(const Listener& l);
    void play(const SoundEvent& e);
    void click();
    void render(float* stereo, int frames);                  // what the device calls

private:
    struct State;
    std::shared_ptr<State> state_;                          // the jobs that load the sounds hold on to it
};

}  // namespace bc
