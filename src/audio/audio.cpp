#include "audio/audio.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <random>
#include <string>
#include <unordered_map>

#include "core/files.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/random.h"
#include "game/creatures.h"
#include "miniaudio.h"
#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb/stb_vorbis.c"

namespace bc {
namespace fs = std::filesystem;
namespace {

constexpr int kRate = 48000;

struct Clip { std::vector<int16_t> samples; float rate = kRate; };   // one channel
using ClipPtr = std::shared_ptr<const Clip>;

constexpr const char* kMaterials[size_t(Sound::Count)] = {"stone", "dirt", "grass", "sand", "gravel", "wood", "glass", "wool", "metal", "snow", "leaves", "water", "crystal"};
constexpr const char* kCues[size_t(Cue::Count)] = {"step_", "dig_", "break_", "place_", "land_", "hurt_", "die_", "voice_", "eat", "pickup", "splash", "fizz", "door", "chest", "explode", "fuse", "thunder", "bow", "thud", "click", "craft",
                                                   "snap", "timber", "bird", "crow", "frog", "fire", "wave", "drip", "rockfall"};
constexpr const char* kLoops[] = {"loop_rain", "loop_night", "loop_water", "loop_cave"};
constexpr size_t kLoopCount = std::size(kLoops);

// An echo made of eight delay lines that feed each other.
class Hall {
public:
    Hall() { for (size_t i = 0; i < 8; ++i) lines_[i].assign(kLength[i], 0.f); }
    void operator()(float in, float& left, float& right) {
        std::array<float, 8> v;
        float sum = 0;
        for (size_t i = 0; i < 8; ++i) { v[i] = lines_[i][at_[i]]; dull_[i] += (v[i] - dull_[i]) * 0.42f; v[i] = dull_[i]; sum += v[i]; }
        for (size_t i = 0; i < 8; ++i) {
            lines_[i][at_[i]] = in * 0.25f + (v[i] - sum * 0.25f) * 0.86f;
            if (++at_[i] == lines_[i].size()) at_[i] = 0;
        }
        left = v[0] + v[2] - v[4] + v[6];
        right = v[1] - v[3] + v[5] + v[7];
    }

private:
    static constexpr size_t kLength[8] = {1423, 1777, 2137, 2593, 3109, 3671, 4337, 4871};
    std::array<std::vector<float>, 8> lines_;
    std::array<size_t, 8> at_{};
    std::array<float, 8> dull_{};
};

// Plays one piece after the other, with long rests; which one depends on the mood.
class Jukebox {
public:
    ~Jukebox() { stop(); }
    void add(const std::string& name, Bytes file) { pieces_.push_back({name, std::move(file)}); }
    void operator()(float* out, int frames, Listener::Mood mood) {   // adds to `out`
        const char* want = mood == Listener::Mood::Title ? "title" : mood == Listener::Mood::Night ? "night" : mood == Listener::Mood::Deep ? "deep" : "day";
        if (mood == Listener::Mood::Silent || pieces_.empty()) return;
        if (!stream_) {
            if ((rest_ -= frames) > 0 && !(mood == Listener::Mood::Title && playing_ != "title")) return;
            std::vector<const Piece*> fitting;
            for (const Piece& p : pieces_) if (p.name.starts_with(want) && (p.name != playing_ || mood == Listener::Mood::Title)) fitting.push_back(&p);
            if (fitting.empty()) { rest_ = kRate * 10; return; }
            const Piece& p = *fitting[size_t(rng_.range(0, int(fitting.size()) - 1))];
            stream_ = stb_vorbis_open_memory(p.file.data(), int(p.file.size()), nullptr, nullptr);
            playing_ = p.name;
            if (!stream_) { rest_ = kRate * 60; return; }
            step_ = float(stb_vorbis_get_info(stream_).sample_rate) / float(kRate);
            volume_ = 0;
            at_ = 0;
            have_ = 0;
        }
        const bool fits = (playing_ == "title") == (mood == Listener::Mood::Title);   // the title piece ends when a world is entered
        for (int i = 0; i < frames; ++i) {
            while (at_ >= float(have_ - 1)) {
                const float last[2] = {have_ ? block_[size_t(have_ - 1) * 2] : 0.f, have_ ? block_[size_t(have_ - 1) * 2 + 1] : 0.f};
                at_ -= float(std::max(have_ - 1, 0));
                block_[0] = last[0]; block_[1] = last[1];
                const int got = stb_vorbis_get_samples_float_interleaved(stream_, 2, block_.data() + 2, int(block_.size()) - 2);
                if (got == 0) { stop(); return; }
                have_ = got + 1;
            }
            volume_ += ((fits ? 1.f : 0.f) - volume_) * 0.00003f;
            const auto k = size_t(at_);
            const float f = at_ - float(k);
            for (size_t c = 0; c < 2; ++c) out[size_t(i) * 2 + c] += (block_[k * 2 + c] * (1 - f) + block_[k * 2 + 2 + c] * f) * volume_;
            at_ += step_;
        }
        if (!fits && volume_ < 0.01f) stop();
    }

private:
    struct Piece { std::string name; Bytes file; };
    void stop() {
        if (stream_) stb_vorbis_close(stream_);
        stream_ = nullptr;
        rest_ = playing_ == "title" ? kRate * 25 : kRate * rng_.range(70, 240);
    }
    std::vector<Piece> pieces_;
    std::string playing_;
    stb_vorbis* stream_ = nullptr;
    std::vector<float> block_ = std::vector<float>(2 * 1025);
    Rng rng_{std::random_device{}()};
    float at_ = 0, step_ = 1, volume_ = 0;
    int have_ = 0, rest_ = 0;
};

}  // namespace

struct Audio::State {
    struct Voice { ClipPtr clip; double at = 0; float speed = 1, volume = 1, dull = 1, left = 0, right = 0; DVec3 pos; bool here = false, loose = true; float memory = 0; };

    ma_device device{};
    bool running = false;
    std::mutex mutex;                              // guards everything below that both sides touch
    Listener listener;
    float sounds = 0.8f, music = 0.4f;
    std::vector<Voice> arriving;
    std::unordered_map<std::string, std::vector<ClipPtr>> clips;   // by name without its number
    std::array<ClipPtr, kLoopCount> loops;
    Jukebox jukebox;
    Rng rng{5};

    // only for the thread that renders
    std::vector<Voice> voices;
    std::vector<float> tune;
    Listener now;
    float soundsNow = 0, musicNow = 0;
    std::array<float, kLoopCount> loopLevel{};
    std::array<double, kLoopCount> loopAt{};
    Hall hall;
    float hallNow = 0, underNow = 0, dullLeft = 0, dullRight = 0;
};

namespace {
void callback(ma_device* d, void* out, const void*, ma_uint32 frames) { static_cast<Audio*>(d->pUserData)->render(static_cast<float*>(out), int(frames)); }
}  // namespace

Audio::Audio(JobSystem& jobs, const fs::path& assets, bool silent) : state_(std::make_shared<State>()) {
    State& s = *state_;
    std::error_code ec;
    struct Load { fs::path file; std::string name; size_t at; };
    std::vector<Load> loads;                       // every clip gets its place before the first job starts to fill them
    for (const auto& e : fs::directory_iterator(assets / "sounds", ec)) {
        if (e.path().extension() != ".ogg") continue;
        const std::string stem = utf8(e.path().stem()), name = stem.substr(0, stem.rfind('_'));
        loads.push_back({e.path(), name, s.clips[name].size()});
        s.clips[name].push_back(nullptr);
    }
    for (const Load& load : loads)
        jobs.submit(-1.f, [state = state_, file = load.file, name = load.name, at = load.at] {
            const auto bytes = readFile(file);
            int channels = 0, rate = 0;
            short* px = nullptr;
            const int n = bytes ? stb_vorbis_decode_memory(bytes->data(), int(bytes->size()), &channels, &rate, &px) : 0;
            if (n <= 0) { logf("Cannot read %s", utf8(file).c_str()); return; }
            auto c = std::make_shared<Clip>();
            c->rate = float(rate);
            c->samples.resize(size_t(n));
            for (size_t k = 0; k < size_t(n); ++k) c->samples[k] = px[k * size_t(channels)];
            free(px);
            std::lock_guard lock(state->mutex);
            state->clips[name][at] = c;
            for (size_t l = 0; l < kLoopCount; ++l) if (name == kLoops[l]) state->loops[l] = c;
        });
    jobs.submit(2.f, [state = state_, folder = assets / "music"] {
        std::error_code error;
        for (const auto& e : fs::directory_iterator(folder, error))
            if (auto bytes = e.path().extension() == ".ogg" ? readFile(e.path()) : std::nullopt) { std::lock_guard lock(state->mutex); state->jukebox.add(utf8(e.path().stem()), std::move(*bytes)); }
    });
    if (loads.empty()) logf("No sounds in %s", utf8(assets / "sounds").c_str());
    if (silent) return;
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = kRate;
    config.dataCallback = callback;
    config.pUserData = this;
    if (ma_device_init(nullptr, &config, &s.device) != MA_SUCCESS) { logf("No sound device"); return; }
    s.running = ma_device_start(&s.device) == MA_SUCCESS;
}

Audio::~Audio() { if (state_->running) ma_device_uninit(&state_->device); }

void Audio::setVolume(float sounds, float music) { std::lock_guard lock(state_->mutex); state_->sounds = sounds; state_->music = music; }
void Audio::setListener(const Listener& l) { std::lock_guard lock(state_->mutex); state_->listener = l; }
void Audio::click() { play({.cue = Cue::Click, .here = true}); }

void Audio::play(const SoundEvent& e) {
    State& s = *state_;
    std::string name = kCues[size_t(e.cue)];
    if (e.cue <= Cue::Land) name += kMaterials[size_t(e.material)];
    else if (e.cue <= Cue::Voice) name += e.creature == Creature::Count ? "player" : speciesOf(e.creature).name;
    std::lock_guard lock(s.mutex);
    if (!e.here && length(e.pos - s.listener.pos) > 48.f * std::max(1.f, e.volume)) return;
    const auto it = s.clips.find(name);
    if (it == s.clips.end() || s.arriving.size() > 40) return;
    const uint32_t r = s.rng.next();
    State::Voice v;
    v.clip = it->second[(r >> 8) % it->second.size()];
    if (!v.clip) return;   // still loading
    v.speed = e.pitch * (0.95f + 0.10f * hashFloat(r)) * v.clip->rate / float(kRate);
    v.volume = e.volume;
    v.pos = e.pos;
    v.here = e.here;
    s.arriving.push_back(std::move(v));
}

void Audio::render(float* out, int frames) {
    State& s = *state_;
    std::array<ClipPtr, kLoopCount> loops;
    float sounds, music;
    s.tune.assign(size_t(frames) * 2, 0.f);
    {
        std::lock_guard lock(s.mutex);
        for (auto& v : s.arriving) if (s.voices.size() < 48) s.voices.push_back(std::move(v));
        s.arriving.clear();
        s.now = s.listener;
        loops = s.loops;
        sounds = s.sounds;
        music = s.music;
        if (music > 0) s.jukebox(s.tune.data(), frames, s.now.mood);
    }
    const Vec3 right{std::cos(s.now.yaw), 0, std::sin(s.now.yaw)};
    // where each voice is now: louder close by, duller far away
    for (State::Voice& v : s.voices) {
        float gain = v.volume, side = 0.5f, dull = 1;
        if (!v.here) {
            const Vec3 d = v.pos - s.now.pos;
            const float away = length(d), reach = 7.f * std::max(1.f, v.volume);
            gain = std::min(1.f, v.volume) * reach * reach / (reach * reach + away * away * 1.6f) * std::max(0.f, 1.f - away / (48.f * std::max(1.f, v.volume)));
            side = 0.5f + 0.42f * std::clamp(dot(d, right) / std::max(away, 1.f), -1.f, 1.f);
            dull = 1.f / (1.f + away * 0.05f);
        }
        const float l = gain * std::sqrt(1.f - side) * 1.41f, r = gain * std::sqrt(side) * 1.41f;
        if (v.loose) { v.left = l; v.right = r; v.loose = false; }
        v.dull = dull;
        v.left += (l - v.left) * 0.5f;
        v.right += (r - v.right) * 0.5f;
    }
    const float wanted[kLoopCount] = {s.now.rain, s.now.night, s.now.water, s.now.cave};
    constexpr float kUnit = 1.f / 32768.f;
    for (int i = 0; i < frames; ++i) {
        float left = 0, rightOut = 0;
        for (State::Voice& v : s.voices) {
            const std::vector<int16_t>& c = v.clip->samples;
            const auto k = size_t(v.at);
            if (k + 1 >= c.size()) continue;
            const float f = float(v.at - double(k)), x = (float(c[k]) * (1 - f) + float(c[k + 1]) * f) * kUnit;
            v.memory += (x - v.memory) * v.dull;
            left += v.memory * v.left;
            rightOut += v.memory * v.right;
            v.at += double(v.speed);
        }
        const float echo = (left + rightOut) * 0.5f;
        for (size_t l = 0; l < kLoopCount; ++l) {
            s.loopLevel[l] += (wanted[l] - s.loopLevel[l]) * 0.00004f;
            if (!loops[l] || s.loopLevel[l] < 1e-3f) continue;
            const std::vector<int16_t>& c = loops[l]->samples;
            const size_t n = c.size();
            s.loopAt[l] += double(loops[l]->rate / float(kRate));
            if (s.loopAt[l] >= double(n)) s.loopAt[l] -= double(n);
            const auto k = size_t(s.loopAt[l]);
            const float f = float(s.loopAt[l] - double(k));
            auto read = [&](size_t at) { return (float(c[at % n]) * (1 - f) + float(c[(at + 1) % n]) * f) * kUnit * s.loopLevel[l]; };
            left += read(k);
            rightOut += read(k + n / 2);   // another moment on the other side makes it wide
        }
        s.hallNow += (s.now.hall - s.hallNow) * 0.00005f;
        s.underNow += ((s.now.under ? 1.f : 0.f) - s.underNow) * 0.0004f;
        s.soundsNow += (sounds - s.soundsNow) * 0.0005f;
        s.musicNow += (music - s.musicNow) * 0.0002f;
        float el = 0, er = 0;
        s.hall(echo * s.hallNow, el, er);
        const float k = 1.f - 0.93f * s.underNow;
        s.dullLeft += (left + el * 0.55f - s.dullLeft) * k;
        s.dullRight += (rightOut + er * 0.55f - s.dullRight) * k;
        out[i * 2] = std::tanh(s.dullLeft * s.soundsNow + s.tune[size_t(i) * 2] * s.musicNow * 1.6f);
        out[i * 2 + 1] = std::tanh(s.dullRight * s.soundsNow + s.tune[size_t(i) * 2 + 1] * s.musicNow * 1.6f);
    }
    std::erase_if(s.voices, [](const State::Voice& v) { return size_t(v.at) + 1 >= v.clip->samples.size(); });
}

}  // namespace bc
