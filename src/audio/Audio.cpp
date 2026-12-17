#include "audio/Audio.h"

#include "common/Console.h"
#include "common/Numbers.h"
#include "miniaudio.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <format>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace smf2::audio {

namespace {

// _root.songloop (frame 2 of the main timeline): where each looping track
// restarts, in seconds.
constexpr std::array kSongLoop{0.0,  2.185, 1.596, 62.0, 0.0, 3.38, 5.503, 4.17, 3.352, 15.04,
                               0.03, 9.138, 0.0,   0.0,  0.0, 2.29, 0.0,   0.03, 0.0};

// Flash mixes as many sounds as are started; a cap keeps a pile-up of
// explosions from turning into noise (the oldest effect makes way).
constexpr size_t kMaxVoices = 32;

// symbols.csv lines look like: 2794;"jump"
std::unordered_map<int, std::string> readSymbols(const std::filesystem::path& file)
{
    std::unordered_map<int, std::string> names;
    std::ifstream in{file};
    std::string line;
    while (std::getline(in, line)) {
        const std::string_view text{line};
        const size_t semi = text.find(';');
        if (semi == std::string_view::npos || semi == 0) continue;
        const auto id = parseNumber<unsigned>(text.substr(0, semi)); // digits only
        if (!id) continue;
        std::string_view name = text.substr(semi + 1);
        name.remove_suffix(name.size() - std::min(name.find_last_not_of("\r ") + 1, name.size()));
        if (name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
        if (!name.empty()) names[static_cast<int>(*id)] = name;
    }
    return names;
}

} // namespace

// A music track, decoded in full. Not through the resource manager like the
// effects: a loop point set on one of its sounds is ignored (the decoded data
// loops by itself, from 0), while an ma_audio_buffer over this data honours it.
struct Track {
    std::filesystem::path file;
    std::mutex mutex;
    bool decoded = false; // pcm and the format are final once this is set
    std::vector<float> pcm;
    ma_uint32 rate = 0;
    ma_uint32 channels = 0;

    // Decodes the file unless that is done (or being done by another thread:
    // then waits for it). False: the file could not be decoded.
    bool ensure()
    {
        std::lock_guard lock{mutex};
        if (!decoded) {
            decoded = true;
            ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0); // native channels and rate
            ma_decoder decoder;
            if (ma_decoder_init_file_w(file.wstring().c_str(), &config, &decoder) == MA_SUCCESS) {
                rate = decoder.outputSampleRate;
                channels = decoder.outputChannels;
                std::array<float, 4096> chunk{};
                ma_uint64 got = 0;
                while (ma_decoder_read_pcm_frames(&decoder, chunk.data(), chunk.size() / channels, &got) == MA_SUCCESS &&
                       got > 0)
                    pcm.insert(pcm.end(), chunk.begin(), chunk.begin() + static_cast<ptrdiff_t>(got * channels));
                ma_decoder_uninit(&decoder);
            }
        }
        return channels > 0 && !pcm.empty();
    }
};

struct Audio::Impl {
    ma_engine engine{};
    bool engineOk = false;
    // One decoded copy of every effect; what plays are ma_sound_init_copy()
    // clones of it, which share the decoded data.
    std::unordered_map<std::string, std::unique_ptr<ma_sound>> bank;
    // The music, decoded by a background thread (all of it takes seconds); a
    // track needed before its turn is decoded on the spot.
    std::unordered_map<std::string, std::unique_ptr<Track>> tracks;
    std::thread decoder;
    std::atomic<bool> quit{false};
    struct Voice {
        std::string name;
        std::unique_ptr<ma_sound> sound;
        std::unique_ptr<ma_audio_buffer> buffer; // music: what the sound reads
        bool music = false;
    };
    std::vector<Voice> voices; // oldest first
    std::unordered_set<std::string> missing; // reported once each
    std::string report;
    bool muted = false;
    float volume = 1;

    ~Impl()
    {
        quit = true;
        if (decoder.joinable()) decoder.join();
        if (!engineOk) return;
        for (Voice& v : voices) ma_sound_uninit(v.sound.get());
        voices.clear();
        for (auto& [name, s] : bank) ma_sound_uninit(s.get());
        bank.clear();
        ma_engine_uninit(&engine);
    }

    void applyVolume() { ma_engine_set_volume(&engine, muted ? 0.0f : volume); }

    void release(Voice& v)
    {
        ma_sound_uninit(v.sound.get());
        v.sound.reset();
        if (v.buffer) ma_audio_buffer_uninit(v.buffer.get());
        v.buffer.reset();
    }

    // Finished voices go; the rest keep their order.
    void reap()
    {
        for (Voice& v : voices)
            if (!ma_sound_is_playing(v.sound.get())) release(v);
        std::erase_if(voices, [](const Voice& v) { return !v.sound; });
    }

    void stop(std::string_view name)
    {
        for (Voice& v : voices)
            if (v.sound && v.name == name) release(v);
        reap();
    }

    void stopAll()
    {
        for (Voice& v : voices) release(v);
        voices.clear();
    }

    bool knows(const std::string& name)
    {
        if (bank.contains(name) || tracks.contains(name)) return true;
        if (missing.insert(name).second) eprintln("audio: no sound \"{}\"", name);
        return false;
    }

    // Room for one more voice: the oldest effect makes way.
    bool makeRoom()
    {
        reap();
        if (voices.size() < kMaxVoices) return true;
        const auto victim = std::ranges::find_if(voices, [](const Voice& v) { return !v.music; });
        if (victim == voices.end()) return false;
        release(*victim);
        voices.erase(victim);
        return true;
    }

    // plays: how many times in a row (Sound.start's loops, at least 1).
    void play(const std::string& name, int plays)
    {
        const auto it = bank.find(name);
        if (it == bank.end()) {
            knows(name);
            return;
        }
        if (!makeRoom()) return;
        auto s = std::make_unique<ma_sound>();
        if (ma_sound_init_copy(&engine, it->second.get(), 0, nullptr, s.get()) != MA_SUCCESS) return;
        ma_uint32 rate = 0;
        ma_uint64 length = 0;
        ma_sound_get_data_format(s.get(), nullptr, nullptr, &rate, nullptr, 0);
        ma_sound_get_length_in_pcm_frames(s.get(), &length);
        if (plays > 1 && length > 0 && rate > 0) {
            // Engine time is in the engine's sample rate, the length in the sound's.
            const double seconds = static_cast<double>(length) * plays / rate;
            ma_sound_set_looping(s.get(), MA_TRUE);
            ma_sound_set_stop_time_in_pcm_frames(
                s.get(), ma_engine_get_time_in_pcm_frames(&engine) +
                             static_cast<ma_uint64>(seconds * ma_engine_get_sample_rate(&engine)));
        }
        if (ma_sound_start(s.get()) != MA_SUCCESS) {
            ma_sound_uninit(s.get());
            return;
        }
        voices.push_back({name, std::move(s), nullptr, false});
    }

    void music(int id, bool loop)
    {
        stopAll(); // Start_Music: stopAllSounds()
        if (id <= 0) return;
        const std::string name = std::format("music{}", id);
        const auto it = tracks.find(name);
        if (it == tracks.end()) {
            knows(name);
            return;
        }
        Track& t = *it->second;
        if (!t.ensure()) return;
        const ma_uint64 length = t.pcm.size() / t.channels;
        auto buffer = std::make_unique<ma_audio_buffer>();
        ma_audio_buffer_config config = ma_audio_buffer_config_init(ma_format_f32, t.channels, length, t.pcm.data(), nullptr);
        config.sampleRate = t.rate;
        if (ma_audio_buffer_init(&config, buffer.get()) != MA_SUCCESS) return; // refers to t.pcm, no copy
        auto s = std::make_unique<ma_sound>();
        if (ma_sound_init_from_data_source(&engine, buffer.get(), MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, s.get()) !=
            MA_SUCCESS) {
            ma_audio_buffer_uninit(buffer.get());
            return;
        }
        if (loop) { // onSoundComplete: start(_root.songloop[id])
            const double from = id < static_cast<int>(kSongLoop.size()) ? kSongLoop[static_cast<size_t>(id)] : 0.0;
            const ma_uint64 at = std::min(static_cast<ma_uint64>(from * t.rate), length - 1);
            ma_data_source_set_loop_point_in_pcm_frames(buffer.get(), at, ~ma_uint64{0});
            ma_sound_set_looping(s.get(), MA_TRUE);
        }
        if (ma_sound_start(s.get()) != MA_SUCCESS) {
            ma_sound_uninit(s.get());
            ma_audio_buffer_uninit(buffer.get());
            return;
        }
        voices.push_back({name, std::move(s), std::move(buffer), true});
    }
};

Audio::Audio(const std::filesystem::path& assetsDir, unsigned offlineRate) : impl_{std::make_unique<Impl>()}
{
    Impl& a = *impl_;
    const auto t0 = std::chrono::steady_clock::now();
    const std::filesystem::path dir = assetsDir / "sounds";
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
        a.report = std::format("audio: no {}, playing without sound", dir.string());
        return;
    }
    const auto names = readSymbols(assetsDir / "symbolClass" / "symbols.csv");
    if (names.empty()) {
        a.report = std::format("audio: no sound names in {}, playing without sound",
                               (assetsDir / "symbolClass" / "symbols.csv").string());
        return;
    }
    ma_engine_config config = ma_engine_config_init();
    if (offlineRate > 0) {
        config.noDevice = MA_TRUE;
        config.channels = 2;
        config.sampleRate = offlineRate;
    }
    if (ma_engine_init(&config, &a.engine) != MA_SUCCESS) {
        a.report = offlineRate > 0 ? "audio: could not set up the mixer" : "audio: no audio device, playing without sound";
        return;
    }
    a.engineOk = true;

    // <id>_<id>.mp3 (the decompiler's naming)
    int failed = 0;
    for (const auto& entry : std::filesystem::directory_iterator{dir, ec}) {
        const std::filesystem::path& p = entry.path();
        if (p.extension() != ".mp3") continue;
        const std::string stem = p.stem().string();
        const size_t us = stem.find('_');
        if (us == std::string::npos || us == 0) continue;
        const auto id = parseNumber<int>(std::string_view{stem}.substr(0, us));
        if (!id) continue;
        const auto name = names.find(*id);
        if (name == names.end()) continue;
        if (name->second.starts_with("music")) {
            auto t = std::make_unique<Track>();
            t->file = p;
            a.tracks[name->second] = std::move(t);
            continue;
        }
        auto s = std::make_unique<ma_sound>();
        const ma_uint32 flags = MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION;
        if (ma_sound_init_from_file_w(&a.engine, p.wstring().c_str(), flags, nullptr, nullptr, s.get()) != MA_SUCCESS) {
            ++failed;
            continue;
        }
        a.bank[name->second] = std::move(s);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    a.report = std::format("audio: {} effects loaded in {:.0f} ms, {} music tracks{}", a.bank.size(), ms, a.tracks.size(),
                           failed ? std::format(", {} could not be decoded", failed) : std::string{});

    if (!a.tracks.empty() && offlineRate == 0) { // offline, tracks are decoded when they start
        a.decoder = std::thread{[&a] {
            for (auto& [name, t] : a.tracks) {
                if (a.quit) break;
                t->ensure();
            }
        }};
    }
}

Audio::~Audio() = default;

bool Audio::ok() const { return impl_->engineOk && (!impl_->bank.empty() || !impl_->tracks.empty()); }

std::string_view Audio::report() const { return impl_->report; }

void Audio::handle(std::span<const Event> events)
{
    if (!ok()) return;
    Impl& a = *impl_;
    // A sound started twice in one frame (ten coins at once) plays once:
    // in Flash the starts land on the same sample and only add up to noise.
    std::unordered_set<std::string> started;
    for (const Event& e : events) {
        switch (e.kind) {
        case EventKind::Sound:
            if (started.insert(e.name).second) a.play(e.name, std::max(1, e.id));
            break;
        case EventKind::SoundStop:
            a.stop(e.name);
            started.erase(e.name);
            break;
        case EventKind::Music:
            a.music(e.id, e.name == "loop");
            started.clear();
            break;
        default:
            break;
        }
    }
}

void Audio::stopAll()
{
    if (impl_->engineOk) impl_->stopAll();
}

void Audio::setMuted(bool muted)
{
    impl_->muted = muted;
    if (impl_->engineOk) impl_->applyVolume();
}

bool Audio::muted() const { return impl_->muted; }

void Audio::render(std::span<float> out)
{
    if (!impl_->engineOk || ma_engine_read_pcm_frames(&impl_->engine, out.data(), out.size() / 2, nullptr) != MA_SUCCESS)
        std::ranges::fill(out, 0.0f);
}

void Audio::setVolume(float volume)
{
    impl_->volume = std::clamp(volume, 0.0f, 1.0f);
    if (impl_->engineOk) impl_->applyVolume();
}

} // namespace smf2::audio
