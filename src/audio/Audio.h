// Sound effects and music for the playable build, from the simulation's
// Sound / SoundStop / Music events.
//
// The sounds are the MP3s the decompiler wrote to <assets>/sounds/<id>_<id>.mp3;
// <assets>/symbolClass/symbols.csv gives each id its Flash linkage name (the
// name in attachSound(), e.g. "jump", "music3"). Everything is decoded into
// memory when Audio is created.
//
// What it copies from the original:
//   - Sound.start(0, n): the effect plays n times in a row (at least once);
//     another start of the same effect overlaps the first. Sound.stop(): every
//     instance of that effect stops.
//   - Start_Music(id, loop): stopAllSounds() (effects too), then "music<id>";
//     looping music restarts from _root.songloop[id] seconds, not from 0.
#pragma once

#include "smf2/Core.h"

#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace smf2::audio {

class Audio {
public:
    // No audio device or no sounds: ok() is false and the rest does nothing.
    // offlineRate > 0: no device at all; the mix is pulled with render() at
    // that sample rate (stereo), e.g. for a video's sound track.
    explicit Audio(const std::filesystem::path& assetsDir, unsigned offlineRate = 0);
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool ok() const;
    // One line for the console: what was loaded, or why there is no sound.
    std::string_view report() const;

    // The events of one Game::step() or Game::loadLevel().
    void handle(std::span<const Event> events);
    // Silence everything (music included), e.g. before a restart.
    void stopAll();

    void setMuted(bool muted);
    bool muted() const;
    void setVolume(float volume); // 0..1 (default 1)

    // Offline only: fills out with the next out.size() / 2 sample frames
    // (interleaved stereo floats), advancing every playing sound by as much.
    // Zeros if there is no sound.
    void render(std::span<float> out);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace smf2::audio
