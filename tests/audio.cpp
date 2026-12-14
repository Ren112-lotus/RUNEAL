#include "test.hpp"
#include <algorithm>
#include <fstream>

using namespace runeal;

int main() try {
    auto tone=std::make_shared<Clip>(Clip{24000,1,{0.f,0.5f,1.f}});
    Mixer mixer;
    float samples[12]{};
    auto voice=mixer.play(tone);
    CHECK(voice && mixer.playing(voice));
    mixer.render(samples);
    CHECK(close(samples[2],0.25f) && close(samples[5],0.5f));
    CHECK(close(samples[6],0.75f) && close(samples[11],1.f));
    CHECK(!mixer.playing(voice));
    mixer.render(samples);
    CHECK(std::all_of(std::begin(samples),std::end(samples),[](float x){return x==0;}));

    Playback loop{0.5f,2,true};
    voice=mixer.play(tone,loop);
    mixer.render(samples);
    CHECK(close(samples[2],0.25f) && close(samples[6],0.f) && close(samples[11],0.5f));
    CHECK(mixer.playing(voice));
    loop.volume=0.3f;
    mixer.update(voice,loop);
    mixer.render(samples);
    CHECK(close(samples[11],0.3f));
    mixer.stop(voice);
    mixer.stop(voice);
    CHECK(!mixer.playing(voice));
    mixer.listener({{1,1,1},{1,1,0}});
    auto source=std::make_shared<Clip>(Clip{48000,2,{0.25f,0.75f}});
    voice=mixer.play(source,{1,1,true,vec3(4,1,1),3});
    mixer.render(samples);
    CHECK(close(samples[0],0.f) && close(samples[1],0.25f));
    mixer.listener({{1,1,1},{1,1,2}});
    mixer.render(samples);
    CHECK(close(samples[10],0.25f) && close(samples[11],0.f));
    mixer.stop(voice);
    mixer.volume(0.5f);
    mixer.play(source);
    mixer.render(samples);
    CHECK(close(samples[0],0.125f) && close(samples[1],0.375f) && close(samples[2],0));
    THROWS(mixer.play(nullptr));
    THROWS(mixer.play(tone,{1,0}));
    THROWS(mixer.volume(-1));
    THROWS(mixer.render(std::span<float>(samples,3)));
    THROWS(mixer.render(samples,0));
    for(size_t i=0;i<64;i++) CHECK(mixer.play(source));
    CHECK(!mixer.play(source));
    mixer.render(samples);
    CHECK(close(samples[0],1.f) && close(samples[1],1.f));
    CHECK(mixer.play(source));

    source->write("test.wav");
    auto restored=Clip::load("test.wav");
    CHECK(restored.channels==2 && restored.rate==48000 && restored.frames()==1);
    CHECK(close(restored.samples[0],0.25f) && close(restored.samples[1],0.75f));
    Clip invalid{48000,2,{0.3f}};
    THROWS(invalid.validate());
    std::ofstream("truncated.wav",std::ios::binary)<<"RIFF_____AVE";
    THROWS(Clip::load("truncated.wav"));
    std::cout<<"Audio resampling, positioning, voice lifetime, gain and WAV I/O passed\n";
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
