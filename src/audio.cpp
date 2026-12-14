#include <runeal/audio.hpp>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <fstream>
#include <mutex>
#include <stdexcept>

#if RUNEAL_AUDIO
#define SOKOL_AUDIO_IMPL
#include <sokol_audio.h>
#endif

namespace runeal {
namespace {
void writeInt(std::ostream& output,uint32_t v,int n) {
    for(int i=0;i<n;i++) output.put(char((v>>(i*8))&255));
}
uint32_t readInt(std::istream& input,int n) {
    uint32_t v=0;
    for(int i=0;i<n;++i) {
        int next=input.get();
        if(next<0) throw std::runtime_error("Truncated WAV");
        v|=uint32_t(next)<<(8*i);
    }
    return v;
}
std::string tag(std::istream& input) {
    char buffer[4];
    if(!input.read(buffer,4)) throw std::runtime_error("Missing WAV header");
    return {buffer,4};
}
void check(Playback playback) {
    if(!(playback.volume>=0 && std::isfinite(playback.volume) && playback.pitch>0 &&
         playback.pitch<=128 && playback.referenceDistance>0 &&
         std::isfinite(playback.referenceDistance) &&
         (!playback.position || std::isfinite(glm::length(*playback.position)))))
        throw std::invalid_argument("Invalid audio playback settings");
}
}
void Clip::validate() const {
    if(!rate || rate>384000 || (channels!=1 && channels!=2) || samples.empty() || samples.size()%channels)
        throw std::invalid_argument("Expected mono or stereo audio");
    if(!std::all_of(samples.begin(),samples.end(),[](float v){return std::isfinite(v);}))
        throw std::invalid_argument("Invalid audio samples");
}
void Clip::write(const std::filesystem::path& wav) const {
    validate();
    if(samples.size()>(UINT32_MAX-36u)/2) throw std::length_error("WAV is too large");
    if(wav.has_parent_path()) std::filesystem::create_directories(wav.parent_path());
    std::ofstream file(wav,std::ios::binary);
    uint32_t size=uint32_t(samples.size()*2);
    file<<"RIFF"; writeInt(file,36+size,4);
    file<<"WAVEfmt "; writeInt(file,16,4); writeInt(file,1,2); writeInt(file,channels,2);
    writeInt(file,rate,4); writeInt(file,rate*channels*2,4);
    writeInt(file,channels*2,2); writeInt(file,16,2);
    file<<"data"; writeInt(file,size,4);
    for(float v:samples) writeInt(file,uint16_t(int16_t(std::lround(std::clamp(v,-1.f,1.f)*32767))),2);
    file.close();
    if(!file) throw std::runtime_error("Cannot write WAV: "+wav.string());
}
Clip Clip::load(const std::filesystem::path& wav) {
    std::ifstream file(wav,std::ios::binary|std::ios::ate);
    auto end=file.tellg();
    if(end<12) throw std::runtime_error("Cannot read WAV: "+wav.string());
    file.seekg(0);
    if(tag(file)!="RIFF") throw std::runtime_error("Expected RIFF file");
    readInt(file,4);
    if(tag(file)!="WAVE") throw std::runtime_error("Expected WAVE file");
    Clip result;
    uint32_t format=0,bits=0;
    while(file && file.tellg()<end) {
        auto name=tag(file);
        uint32_t n=readInt(file,4);
        auto start=file.tellg();
        if(start<0 || end-start<n) throw std::runtime_error("Truncated WAV chunk");
        if(name=="fmt " && n>=16) {
            format=readInt(file,2); result.channels=readInt(file,2); result.rate=readInt(file,4);
            readInt(file,4);readInt(file,2);bits=readInt(file,2);
        }
        if(name=="data") {
            if(!((format==1 && bits==16) || (format==3 && bits==32)) || n%(bits/8))
                throw std::runtime_error("Only PCM16 or float32 WAV is supported");
            result.samples.resize(n/(bits/8));
            for(auto& v:result.samples) {
                v=format==1 ? float(int16_t(readInt(file,2)))/32768.f :std::bit_cast<float>(readInt(file,4));
                if(!std::isfinite(v)) throw std::runtime_error("Invalid WAV sample");
            }
            result.validate();
            return result;
        }
        file.seekg(start+std::streamoff(n)+std::streamoff(n&1));
    }
    throw std::runtime_error("Missing WAV data");
}

struct Mixer::Impl {
    struct Channel {
        Voice id{};
        Sound sound;
        Playback settings;
        double cursor{};
        vec2 gain{0};
        bool started=false;
    };
    std::mutex mutex;
    std::array<Channel,64> channels;
    Voice serial=0;
    vec3 ear{0}, right{1,0,0};
    float master=1;
    vec2 gain(const Playback& p) const {
        float level=p.volume*master;
        if(!p.position) return vec2(level);
        vec3 direction=*p.position-ear;
        float distance=glm::length(direction);
        float pan=distance>1e-4f ? std::clamp(glm::dot(right,direction/distance),-1.f,1.f):0;
        float ratio=distance/p.referenceDistance;
        // Equal power panning and bounded inverse-square attenuation.
        return (level/(1.f+ratio*ratio))*glm::sqrt(vec2(1-pan,1+pan)*0.5f);
    }
};
Mixer::Mixer(): impl(std::make_unique<Impl>()) {}
Mixer::~Mixer()=default;
Voice Mixer::play(Sound sound,Playback playback) {
    if(!sound) throw std::invalid_argument("Missing audio clip");
    sound->validate();
    check(playback);
    std::lock_guard guard(impl->mutex);
    for(auto& c:impl->channels) if(!c.id) {
        if(++impl->serial==0) ++impl->serial;
        c={impl->serial,std::move(sound),playback};
        return c.id;
    }
    return 0;
}
void Mixer::stop(Voice id) {
    std::lock_guard guard(impl->mutex);
    for(auto& c:impl->channels) if(c.id==id) c={};
}
bool Mixer::playing(Voice id) const {
    if(!id) return false;
    std::lock_guard guard(impl->mutex);
    for(auto& c:impl->channels) if(c.id==id) return true;
    return false;
}
void Mixer::update(Voice id,Playback playback) {
    check(playback);
    std::lock_guard guard(impl->mutex);
    for(auto& c:impl->channels) if(c.id==id) c.settings=playback;
}
void Mixer::listener(const Camera& camera) {
    auto right=glm::cross(camera.direction(),camera.up);
    float length=glm::length(right);
    if(!(length>1e-6f)) throw std::invalid_argument("Invalid listener orientation");
    std::lock_guard guard(impl->mutex);
    impl->ear=camera.position;
    impl->right=right/length;
}
void Mixer::volume(float gain) {
    if(!(std::isfinite(gain) && gain>=0)) throw std::invalid_argument("Invalid master gain");
    std::lock_guard guard(impl->mutex);
    impl->master=gain;
}
void Mixer::render(std::span<float> output,uint32_t sampleRate) {
    if(!sampleRate || output.size()%2) throw std::invalid_argument("Expected a stereo output buffer");
    std::fill(output.begin(),output.end(),0.f);
    std::unique_lock guard(impl->mutex,std::try_to_lock);
    if(!guard || output.empty()) return;
    auto count=output.size()/2;
    for(auto& c:impl->channels) {
        if(!c.id) continue;
        auto& clip=*c.sound;
        size_t n=clip.frames(),stride=clip.channels;
        double step=double(clip.rate)*c.settings.pitch/sampleRate;
        auto gain=impl->gain(c.settings);
        if(!c.started) {c.started=true; c.gain=gain;}
        vec2 delta=(gain-c.gain)/float(count);
        for(size_t i=0;i<count;++i) {
            auto j=size_t(c.cursor);
            auto next=j+1<n?j+1:c.settings.loop?0:j;
            float weight=float(c.cursor-double(j));
            auto read=[&](size_t side) {
                return std::lerp(clip.samples[j*stride+side],clip.samples[next*stride+side],weight);
            };
            float l=read(0),r=stride==1?l:read(1);
            if(c.settings.position) l=r=0.5f*(l+r);
            c.gain+=delta;
            output[i*2]+=l*c.gain.x;
            output[i*2+1]+=r*c.gain.y;
            c.cursor+=step;
            if(c.cursor>=double(n)) {
                // Retain the reference until reuse so the callback never frees PCM data.
                if(!c.settings.loop) {c.id=0; break;}
                c.cursor=std::fmod(c.cursor,double(n));
            }
        }
        c.gain=gain;
    }
    for(float& v:output) v=std::clamp(v,-1.f,1.f);
}

#if RUNEAL_AUDIO
namespace {
std::atomic_flag deviceInUse;
std::atomic<uint32_t> outputRate{48000};
}
AudioDevice::AudioDevice(Mixer& mixer) {
    if(deviceInUse.test_and_set()) return;
    saudio_desc desc{};
    desc.sample_rate=48000;
    desc.num_channels=2;
    desc.buffer_frames=1024;
    desc.user_data=&mixer;
    desc.stream_userdata_cb=[](float* buffer,int frames,int channels,void* user) {
        if(channels==2) static_cast<Mixer*>(user)->render({buffer,size_t(frames)*2},outputRate.load());
        else std::fill_n(buffer,frames*channels,0.f);
    };
    saudio_setup(&desc);
    ready=saudio_isvalid();
    if(ready) outputRate=uint32_t(saudio_sample_rate());
    else {
        saudio_shutdown();
        deviceInUse.clear();
    }
}
AudioDevice::~AudioDevice() {
    if(ready) {
        saudio_shutdown();
        deviceInUse.clear();
    }
}
#else
AudioDevice::AudioDevice(Mixer&) {}
AudioDevice::~AudioDevice()=default;
#endif
} // namespace runeal
