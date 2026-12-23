// What can be heard. The game only says that something happened; the audio side decides how it sounds.
#pragma once
#include "core/math.h"
#include "world/item.h"

namespace bc {

enum class Cue : uint8_t {
    Step, Dig, Break, Place, Land,          // depend on the material
    Hurt, Die, Voice,                       // depend on the creature
    Eat, Pickup, Splash, Fizz, Door, Chest, Explode, Fuse, Thunder, Bow, Thud, Click, Craft, Snap, Timber,
    Bird, Crow, Frog, Fire, Wave, Drip, Rockfall, Count
};

struct SoundEvent {
    Cue cue = Cue::Click;
    DVec3 pos;
    float volume = 1, pitch = 1;
    Sound material = Sound::Stone;          // Step, Dig, Break, Place, Land
    Creature creature = Creature::Count;    // Voice, Hurt, Die; Count = the player
    bool here = false;                      // in the player's head: no direction, no distance
};

}  // namespace bc
