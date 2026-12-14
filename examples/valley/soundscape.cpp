#include "soundscape.hpp"
#include <runeal/geometry.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace valley {
namespace {
using namespace runeal;
constexpr int rate=48000;
constexpr float tau=2*std::numbers::pi_v<float>;
float hz(float midi) {return 440*std::exp2((midi-69)/12);}
vec2 pan(float side) {return glm::sqrt(0.5f*vec2(1-side,1+side));}

// Rotation recurrence keeps the cost of a partial constant regardless of pitch.
struct Tone {
    double c,s,x=1,y=0;
    explicit Tone(float pitch):c(std::cos(2*std::numbers::pi*pitch/rate)),s(std::sin(2*std::numbers::pi*pitch/rate)) {}
    float next() {
        double old=x;
        x=x*c-y*s;
        y=y*c+old*s;
        return float(y);
    }
};

class Score {
public:
    explicit Score(int seconds):mix(rate*seconds,vec2(0)) {}
    void partial(float start,float duration,float pitch,float amplitude,float attack,float decay,float side) {
        vec2 gain=pan(side)*amplitude;
        const int length=int(duration*rate);
        const int offset=int((start+float(mix.size())/rate)*rate)%int(mix.size());
        const float onset=1/(attack*rate);
        double volume=1,drop=std::exp(-1.0/(decay*rate));
        Tone tone(pitch);
        for(int i=0;i<length;i++) {
            float fade=std::min(1.f,i*onset)*std::min(1.f,float(length-i)/(0.16f*rate));
            mix[(i+offset)%mix.size()]+=gain*(tone.next()*fade*float(volume));
            volume*=drop;
        }
    }
    void strings(float start,int key,float gain,float side) {
        // A small detune between neighbouring strings gives a slow, beating tail.
        float pitch=hz(float(key));
        partial(start,5.8f,pitch,gain,0.008f,1.27f,side);
        partial(start+0.003f,4.4f,pitch*1.002f,gain*0.26f,0.006f,1.1f,-side);
        partial(start,2.3f,pitch*2.003f,gain*0.43f,0.003f,0.41f,side);
        partial(start,1.1f,pitch*3.009f,gain*0.25f,0.002f,0.23f,side);
        partial(start,0.65f,pitch*5.015f,gain*0.12f,0.002f,0.095f,side);
    }
    void bell(float start,float pitch,float gain) {
        struct Partial {float ratio,level,decay,side;};
        for(auto [ratio,level,decay,side]:std::array<Partial,6>{{
            {1,1,1.74f,0.16f},{1.003f,0.57f,1.52f,-0.55f},{2.01f,0.37f,0.62f,0.38f},
            {2.72f,0.26f,0.51f,-0.33f},{4.12f,0.21f,0.32f,0.04f},{5.46f,0.11f,0.27f,0.3f}}})
            partial(start,4.65f*decay,pitch*ratio,gain*level,0.004f,decay,side);
    }
    void pad(float start,int key,float gain,float side) {
        for(int offset:{-1,1}) {
            float pitch=hz(float(key))*(1+0.0015f*offset);
            Tone base(pitch),octave(pitch*2),third(pitch*3.001f);
            vec2 level=pan(side+offset*0.35f)*gain;
            for(int i=0;i<rate*5;i++) {
                float sec=float(i)/rate;
                float envelope=glm::smoothstep(0.f,1.65f,sec)*glm::smoothstep(0.f,2.28f,5.f-sec);
                float voice=base.next()+0.26f*octave.next()+0.105f*third.next();
                mix[(mix.size()+int((start-1)*rate)+i)%mix.size()]+=level*(envelope*voice);
            }
        }
    }
    void ambience() {
        Random r(4238);
        vec2 low(0),water(0),air(0),hiss(0);
        for(size_t i=0;i<mix.size();i++) {
            float t=float(i)/rate;
            vec2 dry{r.range(-1,1),r.range(-1,1)};
            low+=0.004f*(dry-low);
            water+=0.028f*(dry-water);
            air+=0.116f*(dry-air);
            hiss+=0.63f*(dry-hiss);
            float lap=0.5f+0.28f*std::sin(t*tau*11/24+std::sin(t*tau*3/24))+
                     0.21f*std::cos(t*tau*16/24);
            float gust=0.5f+0.42f*std::cos(t*tau*4/24+0.86f*std::sin(t*tau/24));
            float fade=std::min(1.f,float(std::min(i,mix.size()-1-i))/2048);
            mix[i]+=fade*((0.15f+gust*0.14f)*(water-low)+lap*(0.085f*(air-water)+0.016f*(hiss-air)));
        }
        auto call=[&](float t,float start,float end,float side,float amp,float duration) {
            double phase=0;
            int length=int(duration*rate);
            for(int i=0;i<length;i++) {
                float u=float(i)/length;
                float frequency=glm::mix(start,end,u)+470*std::sin(tau*u*0.76f)+64*std::sin(tau*u*4);
                phase+=tau*frequency/rate;
                float envelope=std::sin(u*tau*0.5f);
                mix[(int(t*rate)+i)%mix.size()]+=amp*pan(side)*float(std::sin(phase))*envelope*envelope;
            }
        };
        struct Chirp {float t,side;};
        for(auto [t,side]:std::array<Chirp,4>{{{1.55f,-0.72f},{3.92f,0.69f},{8.23f,0.41f},{11.22f,-0.76f}}}) {
            call(t,2120,3580,side,0.033f,0.235f);
            call(t+0.16f,3020,2380,side,0.022f,0.14f);
            call(t+0.25f,3200,2710,side,0.016f,0.13f);
        }
    }
    void reverb() {
        // Circular pre-roll: the reverb at sample zero already contains last bar's tail.
        std::vector<vec2> wet(mix.size(),vec2(0));
        for(int delay:{1601,1867,2063,2251,2417,2797,3253,3491}) {
            std::vector<float> line(delay,0);
            float filtered=0;
            vec2 direction=pan((delay%4==1)?0.93f:-0.93f);
            float decay=std::pow(0.001f,float(delay)/(2.9f*rate));
            for(int i=-rate*3;i<int(mix.size());++i) {
                auto p=(mix.size()+i)%mix.size();
                auto& echo=line[(i+3*rate)%delay];
                filtered+=0.49f*(echo-filtered);
                if(i>=0) wet[p]+=direction*filtered;
                echo=glm::dot(mix[p],vec2(0.5f))+decay*filtered;
            }
        }
        for(size_t i=0;i<mix.size();i++) {
            vec2 late=mix[(i+mix.size()-rate*9/16)%mix.size()];
            wet[i]=0.164f*wet[i]+0.135f*vec2(late.y,late.x);
        }
        for(size_t i=0;i<mix.size();i++) mix[i]+=wet[i];
    }
    Clip finish(float headroom,bool stereo) {
        Clip result;
        result.rate=rate;
        result.channels=stereo?2:1;
        result.samples.reserve(mix.size()*result.channels);
        float peak=0.0001f;
        for(auto p:mix) peak=std::max({peak,std::abs(p.x),std::abs(p.y)});
        for(auto p:mix) {
            p*=headroom/peak;
            if(stereo) {result.samples.push_back(p.x);result.samples.push_back(p.y);}
            else result.samples.push_back((p.x+p.y)*0.5f);
        }
        return result;
    }
private:
    std::vector<vec2> mix;
};
} // namespace

Clip lakeMusic() {
    Score score(24);
    // Eight bars at 80 bpm. MIDI pitches, with beat offsets in quarter notes.
    constexpr int chords[][4]={
        {38,50,57,66},{37,52,57,64},{35,50,57,66},{31,50,59,62},
        {40,52,59,67},{35,50,57,66},{31,50,57,64},{38,50,57,66}};
    int bar=0;
    for(auto& chord:chords) {
        score.pad(3.f*bar,chord[0],0.112f,0);
        score.pad(3.f*bar,chord[1],0.061f,-0.42f);
        score.pad(3.f*bar+0.18f,chord[2],0.056f,0.35f);
        score.pad(3.f*bar+0.4f,chord[3],0.043f,-0.09f);
        score.strings(3.f*bar+0.06f,chord[1],0.156f,-0.22f);
        ++bar;
    }
    struct Note {float beat; int midi; float gain;};
    constexpr Note tune[]={
        {0.5f,69,0.23f},{1,74,0.32f},{2.5f,76,0.25f},{3,78,0.27f},{4.5f,76,0.24f},{5,69,0.19f},
        {7.5f,66,0.23f},{8,71,0.32f},{8.5f,74,0.21f},{10,69,0.21f},{11,66,0.16f},{12,67,0.31f},
        {13.5f,71,0.18f},{14,74,0.26f},{15.5f,78,0.21f},{16,76,0.29f},{17,74,0.19f},{18,71,0.16f},
        {18.66f,69,0.25f},{19.5f,74,0.24f},{20,78,0.32f},{21.5f,81,0.27f},{22,78,0.17f},
        {23.5f,76,0.22f},{24,74,0.26f},{25,71,0.21f},{26,69,0.19f},{27,64,0.12f},{28,62,0.18f},
        {28.5f,69,0.14f},{29,74,0.23f},{29.5f,81,0.09f}};
    for(auto n:tune) score.strings(0.75f*n.beat,n.midi,n.gain,0.27f*std::sin(n.beat*0.4f));
    score.bell(0.18f,hz(62),0.113f);
    score.bell(13.98f,hz(57),0.16f);
    score.bell(19.51f,hz(50),0.19f);
    score.reverb();
    score.ambience();
    return score.finish(0.82f,true);
}
Clip chime() {
    Score score(9);
    score.bell(0,587.33f,0.61f);
    score.strings(0.112f,81,0.45f,-0.3f);
    auto clip=score.finish(0.87f,false);
    clip.samples.resize(3*rate);
    for(size_t i=0;i<clip.frames();++i)
        clip.samples[i]*=std::min(1.f,float(clip.frames()-1-i)/12000)*std::min(1.f,float(i)/130);
    return clip;
}
} // namespace valley
