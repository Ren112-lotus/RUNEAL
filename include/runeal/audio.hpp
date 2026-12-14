#pragma once
#include "scene.hpp"

namespace runeal {

// Interleaved floating point PCM. A Sound can be shared by many simultaneous voices.
struct Clip {
    uint32_t rate=48000;
    uint32_t channels=1;
    std::vector<float> samples;
    static Clip load(const std::filesystem::path& wav);
    void write(const std::filesystem::path& wav) const;
    void validate() const;
    size_t frames() const {return channels?samples.size()/channels:0;}
};
using Sound=std::shared_ptr<const Clip>;
using Voice=uint64_t;
struct Playback {
    float volume=1;
    float pitch=1;
    bool loop=false;
    std::optional<vec3> position;
    float referenceDistance=3;
};

class Mixer {
public:
    Mixer();
    ~Mixer();
    Mixer(const Mixer&)=delete;
    Mixer& operator=(const Mixer&)=delete;
    // Returns zero if all 64 channels are occupied.
    Voice play(Sound sound,Playback settings={});
    void stop(Voice id);
    bool playing(Voice id) const;
    void update(Voice id,Playback settings);
    void listener(const Camera& camera);
    void volume(float gain);
    // Also works offline without an audio device. The output is interleaved stereo.
    void render(std::span<float> output,uint32_t sampleRate=48000);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// One system output per process. Construct after the mixer and destroy it first.
// If audio is unavailable, active() is false and the game continues silently.
class AudioDevice {
public:
    explicit AudioDevice(Mixer& mixer);
    ~AudioDevice();
    AudioDevice(const AudioDevice&)=delete;
    AudioDevice& operator=(const AudioDevice&)=delete;
    bool active() const {return ready;}
private:
    bool ready=false;
};

} // namespace runeal
