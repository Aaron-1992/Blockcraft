// Plays the game from a list of commands, one per line, for automated checks and pictures:
//
//   frametime S            every frame lasts S seconds, however long it really takes
//   world SEED [creative]  enters a new world that is not saved
//   wait N                 N frames            until playing      waits for the world to load
//   pause S                S seconds of real time
//   key NAME [down|up]     w, e, space, shift, ctrl, escape, f1 .. f12, enter, 1 .. 9, left, right, middle (mouse)
//   mouse X Y              moves the pointer, in thousandths of the window; click X Y  presses there
//   text WORDS             types               scroll N           turns the wheel
//   shot FILE              draws and saves it  print              writes the technical details
//   settle [S]             builds everything that can be seen, S seconds at most
//   measure N              draws N frames and writes how long they and their parts took
//   look YAW PITCH         degrees             tp X Y Z           time DAYS       weather clear|rain|storm
//   give ITEM [N]          spawn CREATURE      block X Y Z NAME   heal   mode creative|survival
//   quality low|medium|high|ultra             set NAME VALUE    a line of settings.txt
//   expect alive|dead|holding ITEM|aiming BLOCK   the result of the program is 1 when this does not hold
#pragma once
#include <string>
#include <vector>

namespace bc {

class App;

class Script {
public:
    explicit Script(const std::string& file);
    bool ok() const { return ok_; }
    bool step(App& app);                 // before every frame; false at the end
    float frameTime() const { return frameTime_; }
    int result() const { return result_; }

private:
    bool ok_ = false;
    std::vector<std::string> lines_;
    size_t at_ = 0;
    int wait_ = 0, result_ = 0;
    double until_ = 0, measured_ = 0;    // `measured_`: when the frames being measured began
    int measuring_ = 0;
    float frameTime_ = 0;
    std::vector<int> release_;           // keys to let go of in the next frame
};

}  // namespace bc
