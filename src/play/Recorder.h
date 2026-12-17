// smf2_play --record: records the play into a video file.
//   - the picture: each step rendered off screen (width x height) and piped
//     into ffmpeg as raw RGB, encoded as H.264 into a temporary file;
//   - the sound: the game's sound events go to an Audio without a device,
//     the same mixer the player plays them with, and after each step exactly
//     that step's share of samples (kRate / fps, the fraction carried over)
//     is pulled from it into a temporary WAV, so a sound starts at the sample
//     of the step that started it;
//   - finish(): a second ffmpeg run copies the video and encodes the WAV as
//     AAC into the output file, and the temporary files go.
#pragma once

#include "audio/Audio.h"
#include "smf2/Core.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <vector>

namespace smf2 {
class Game;
namespace render {
class GlRenderer;
}
} // namespace smf2

namespace smf2::play {

class Recorder {
public:
    static constexpr unsigned kRate = 44100; // sound samples per second

    // The video's size in pixels.
    Recorder(int width, int height) : width_{width}, height_{height} {}
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // Needs the OpenGL context. Starts ffmpeg (the executable at ffmpeg) for
    // file at fps frames per second; the sound uses the game's sounds under
    // assets at volume (0..1). False, with a message, if it cannot record.
    bool start(const std::filesystem::path& ffmpeg, const std::filesystem::path& file, double fps,
               const std::filesystem::path& assets, float volume);

    bool recording() const { return pipe_ != nullptr; }
    long long frames() const { return frames_; }
    double seconds() const { return static_cast<double>(frames_) / fps_; }

    // The sound events of a step or level load (Game::events()).
    void hear(std::span<const Event> events);
    void stopSounds();

    // One step: its picture to ffmpeg, its samples to the WAV.
    bool frame(render::GlRenderer& renderer, const Game& game);

    // Ends the recording and writes the output file.
    bool finish();

private:
    // Closes the pipe and waits for ffmpeg to finish the video.
    bool closeVideo();
    // 32-bit float stereo at kRate; frames = sample frames in the data chunk.
    void writeWavHeader(unsigned long long frames);

    int width_, height_;
    FILE* pipe_ = nullptr;
    bool videoOk_ = false;
    bool finished_ = false;
    unsigned fbo_ = 0, color_ = 0;
    std::vector<std::uint8_t> pixels_;
    std::filesystem::path ffmpeg_, file_, videoPart_, audioPart_;
    double fps_ = kFrameRate;
    long long frames_ = 0;
    std::unique_ptr<audio::Audio> audio_;
    std::ofstream wav_;
    unsigned long long samples_ = 0; // sample frames written
    std::vector<float> mix_;
};

} // namespace smf2::play
