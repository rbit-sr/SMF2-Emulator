#include "play/Recorder.h"

#include "common/Console.h"
#include "render/GlRenderer.h"
#include "smf2/Game.h"

#include <GL/glew.h>

#include <stdio.h> // _popen: the C++ library has no pipes to other programs

#include <algorithm>
#include <cmath>
#include <cstdlib> // std::system
#include <format>
#include <string>
#include <string_view>

namespace smf2::play {

namespace {

// The WAV the sound is collected in: 32-bit float stereo.
constexpr std::uint16_t kWavFloat = 3; // WAVE_FORMAT_IEEE_FLOAT
constexpr std::uint16_t kChannels = 2;
constexpr std::uint16_t kBitsPerSample = 32;
constexpr std::uint16_t kBytesPerFrame = kChannels * kBitsPerSample / 8;
constexpr std::uint32_t kFmtChunkSize = 16;
constexpr std::uint32_t kHeaderAfterRiffSize = 36; // "WAVE", the fmt chunk and the data chunk's header

std::string quote(const std::filesystem::path& p) { return std::format("\"{}\"", p.string()); }
// cmd /c drops the outer quotes of a line that starts with one.
std::string shell(std::string_view cmd) { return std::format("\"{}\"", cmd); }

} // namespace

Recorder::~Recorder()
{
    finish();
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (color_) glDeleteRenderbuffers(1, &color_);
}

bool Recorder::start(const std::filesystem::path& ffmpeg, const std::filesystem::path& file, double fps,
                     const std::filesystem::path& assets, float volume)
{
    glGenRenderbuffers(1, &color_);
    glBindRenderbuffer(GL_RENDERBUFFER, color_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width_, height_);
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color_);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) {
        eprintln("record: no off-screen framebuffer");
        return false;
    }
    if (!std::filesystem::exists(ffmpeg)) {
        eprintln("record: {} not found (see --ffmpeg)", ffmpeg.string());
        return false;
    }
    ffmpeg_ = ffmpeg;
    file_ = file;
    fps_ = fps;
    const std::filesystem::path stem = file.parent_path() / file.stem();
    videoPart_ = std::format("{}.video-part{}", stem.string(), file.extension().string());
    audioPart_ = std::format("{}.audio-part.wav", stem.string());

    audio_ = std::make_unique<audio::Audio>(assets, kRate);
    if (audio_->ok()) {
        audio_->setVolume(volume);
        wav_.open(audioPart_, std::ios::binary);
        if (!wav_) {
            eprintln("record: could not write {}", audioPart_.string());
            return false;
        }
        writeWavHeader(0); // sizes filled in by finish()
    } else {
        eprintln("record: {}; the video will have no sound", audio_->report());
        audio_.reset();
    }

    // Rows come bottom-up from glReadPixels: vflip. yuv420p for players.
    const std::string cmd = std::format("{} -hide_banner -loglevel error -y -f rawvideo -pix_fmt rgb24 -s {}x{} -r {} "
                                        "-i - -vf vflip -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p {}",
                                        quote(ffmpeg), width_, height_, fps, quote(videoPart_));
    pipe_ = _popen(shell(cmd).c_str(), "wb");
    if (!pipe_) {
        eprintln("record: could not start ffmpeg");
        return false;
    }
    pixels_.resize(static_cast<size_t>(width_) * height_ * 3);
    return true;
}

void Recorder::hear(std::span<const Event> events)
{
    if (audio_) audio_->handle(events);
}

void Recorder::stopSounds()
{
    if (audio_) audio_->stopAll();
}

bool Recorder::frame(render::GlRenderer& renderer, const Game& game)
{
    if (!pipe_) return false;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    renderer.draw(game, width_, height_);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(0, 0, width_, height_, GL_RGB, GL_UNSIGNED_BYTE, pixels_.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (std::fwrite(pixels_.data(), 1, pixels_.size(), pipe_) != pixels_.size()) {
        eprintln("record: ffmpeg stopped taking frames");
        closeVideo();
        return false;
    }
    ++frames_;
    if (audio_) {
        const auto due = static_cast<unsigned long long>(std::llround(static_cast<double>(frames_) * kRate / fps_));
        const unsigned long long n = due - samples_;
        mix_.resize(static_cast<size_t>(n) * kChannels);
        audio_->render(mix_);
        // Unclamped float: overlapping sounds can exceed full scale, and
        // finish() limits the peaks instead of clipping them.
        wav_.write(reinterpret_cast<const char*>(mix_.data()), static_cast<std::streamsize>(mix_.size() * sizeof(float)));
        samples_ = due;
    }
    return true;
}

bool Recorder::finish()
{
    if (finished_ || ffmpeg_.empty()) return true;
    finished_ = true;
    const bool videoOk = closeVideo();
    std::error_code ec;
    if (!videoOk || frames_ == 0) {
        std::filesystem::remove(videoPart_, ec);
        if (wav_.is_open()) wav_.close();
        std::filesystem::remove(audioPart_, ec);
        return false;
    }
    if (!audio_) { // video only
        std::filesystem::rename(videoPart_, file_, ec);
        if (ec) {
            std::filesystem::remove(file_, ec);
            std::filesystem::rename(videoPart_, file_, ec);
        }
        println("Recorded {} frames ({:.1f} s, no sound) to {}", frames_, seconds(), file_.string());
        return !ec;
    }
    writeWavHeader(samples_);
    wav_.close();
    // The limiter keeps the peaks of overlapping sounds under full scale.
    const std::string cmd = std::format("{} -hide_banner -loglevel error -y -i {} -i {} -map 0:v -map 1:a -c:v copy "
                                        "-af alimiter=limit=0.89:level=disabled -c:a aac -b:a 192k -movflags +faststart {}",
                                        quote(ffmpeg_), quote(videoPart_), quote(audioPart_), quote(file_));
    const int status = std::system(shell(cmd).c_str());
    if (status != 0) {
        eprintln("record: joining picture and sound failed (exit code {}); kept {} and {}", status, videoPart_.string(),
                 audioPart_.string());
        return false;
    }
    std::filesystem::remove(videoPart_, ec);
    std::filesystem::remove(audioPart_, ec);
    println("Recorded {} frames ({:.1f} s) with sound to {}", frames_, seconds(), file_.string());
    return true;
}

bool Recorder::closeVideo()
{
    if (!pipe_) return videoOk_;
    const int status = _pclose(pipe_);
    pipe_ = nullptr;
    videoOk_ = status == 0;
    if (!videoOk_) eprintln("record: ffmpeg failed (exit code {})", status);
    return videoOk_;
}

void Recorder::writeWavHeader(unsigned long long frames)
{
    const auto data = static_cast<std::uint32_t>(
        std::min<unsigned long long>(frames * kBytesPerFrame, 0xFFFFFFFFull - kHeaderAfterRiffSize));
    auto u32 = [this](std::uint32_t v) { wav_.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [this](std::uint16_t v) { wav_.write(reinterpret_cast<const char*>(&v), 2); };
    wav_.seekp(0);
    wav_.write("RIFF", 4);
    u32(kHeaderAfterRiffSize + data);
    wav_.write("WAVEfmt ", 8);
    u32(kFmtChunkSize);
    u16(kWavFloat);
    u16(kChannels);
    u32(kRate);
    u32(kRate * kBytesPerFrame); // bytes per second
    u16(kBytesPerFrame);         // block align
    u16(kBitsPerSample);
    wav_.write("data", 4);
    u32(data);
    wav_.seekp(0, std::ios::end);
}

} // namespace smf2::play
