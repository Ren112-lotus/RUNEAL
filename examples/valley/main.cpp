#include "journey.hpp"
#include "soundscape.hpp"
#include "performance.hpp"
#include "cache.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <future>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace valley {
namespace {
using namespace std::literals;
constexpr std::string_view help=R"(Runeal | Hanagasumi

  runeal_valley                            Start the five-lights game with temporal AA
  runeal_valley --taa                      Explore the lake in a GLFW window
  runeal_valley --output lake.png          Render one frame without a window
  runeal_valley --sequence frames --frames 180 --fps 30 --tour

Options
  --size WIDTHxHEIGHT                      Framebuffer or initial window size
  --quality draft|balanced|high|ultra      Shadows, clouds, reflections and AO
  --scale 0.25..3                          Internal render scale (1 by default)
  --light morning|noon|sunset|moon         Lighting preset
  --view 1..6                              Camera bookmark
  --seed UINT --time SECONDS               World seed and initial simulation time
  --tour                                   Move the chosen camera
  --film                                   Play the 24 second showcase
  --game                                   Start the five-lights walking game
  --frames COUNT --fps RATE                Frame limit and capture frame rate
  --benchmark COUNT                        Measure offscreen frames without image I/O
  --warmup COUNT                           Run before timing (default 8 for benchmark)
  --profile                                Print GPU pass times or start with FPS overlay
  --taa                                    Temporal antialiasing for motion
  --no-cache                               Bypass the Ultra derived asset cache
  --full-geometry                          Use original photographic meshes (very slow)
  --silent                                 Disable sound
  --soundtrack score.wav                   Write the original stereo score and exit
  --validation                             Enable VK_LAYER_KHRONOS_validation
  --no-vsync                               Prefer unthrottled presentation
  --help                                   Print this help

Controls
  WASD move, mouse / arrows look, Q/E descend / ascend, Shift sprint, wheel zoom
  1..6 camera, T change lighting, C camera motion, R reset, F walk / fly
  G five-lights game, Space jump, P screenshot, Enter freeze time, M mute, Tab mouse
  F3 performance, F11 fullscreen, Esc quit
)";
struct Options {
    RendererConfig config;
    uint32_t seed=701,frames=0;
    std::optional<uint32_t> warmup;
    bool profile=false,cache=true;
    unsigned view=1;
    LightPreset light=LightPreset::Morning;
    double start=5, fps=30;
    bool tour=false, film=false, benchmark=false, game=false;
    bool timeSpecified=false,silent=false,fullGeometry=false;
    std::filesystem::path output,sequence,soundtrack;
    bool headless() const {return benchmark || !output.empty() || !sequence.empty();}
};
template<class T>
T number(std::string_view s,T minimum,T maximum) {
    T n{};
    auto [end,err]=std::from_chars(s.data(),s.data()+s.size(),n);
    if(err!=std::errc() || end!=s.data()+s.size() || !(n>=minimum && n<=maximum))
        throw std::invalid_argument("Invalid number: "+std::string(s));
    return n;
}
Options parse(int argc,char** argv) {
    Options o;
    if(argc==1) {
        o.game=true;
        o.config.temporalAA=true;
    }
    for(int i=1;i<argc;i++) {
        std::string_view arg=argv[i];
        auto value=[&]() -> std::string_view {
            if(++i>=argc) throw std::invalid_argument("Missing value after "+std::string(arg));
            return argv[i];
        };
        auto choice=[&](std::array<std::string_view,4> choices) {
            auto s=value();
            auto found=std::find(choices.begin(),choices.end(),s);
            if(found==choices.end()) throw std::invalid_argument("Invalid "+std::string(arg)+": "+std::string(s));
            return int(found-choices.begin());
        };
        if(arg=="--help" || arg=="-h") {std::cout<<help;std::exit(0);}
        else if(arg=="--size") {
            auto s=value();
            auto x=s.find('x');
            if(x==s.npos) throw std::invalid_argument("Use --size WIDTHxHEIGHT");
            o.config.size={number(s.substr(0,x),1u,16384u),number(s.substr(x+1),1u,16384u)};
        } else if(arg=="--quality") o.config.quality=Quality(choice({"draft","balanced","high","ultra"}));
        else if(arg=="--light") o.light=LightPreset(choice({"morning","noon","sunset","moon"}));
        else if(arg=="--scale") o.config.renderScale=number(value(),0.25f,3.f);
        else if(arg=="--view") o.view=number(value(),1u,6u);
        else if(arg=="--time") {o.start=number(value(),0.0,1e7);o.timeSpecified=true;}
        else if(arg=="--fps") o.fps=number(value(),0.1,1000.0);
        else if(arg=="--frames") o.frames=number(value(),1u,1000000u);
        else if(arg=="--seed") o.seed=number(value(),0u,UINT32_MAX);
        else if(arg=="--output") o.output=value();
        else if(arg=="--sequence") o.sequence=value();
        else if(arg=="--film") o.film=true;
        else if(arg=="--tour") o.tour=true;
        else if(arg=="--game") o.game=true;
        else if(arg=="--no-cache") o.cache=false;
        else if(arg=="--full-geometry") o.fullGeometry=true;
        else if(arg=="--silent") o.silent=true;
        else if(arg=="--soundtrack") o.soundtrack=value();
        else if(arg=="--taa") o.config.temporalAA=true;
        else if(arg=="--validation") o.config.validation=true;
        else if(arg=="--no-vsync") o.config.vsync=false;
        else if(arg=="--profile") o.profile=true;
        else if(arg=="--warmup") o.warmup=number(value(),0u,10000u);
        else if(arg=="--benchmark") {o.frames=number(value(),1u,1000000u);o.benchmark=true;}
        else throw std::invalid_argument("Unknown option: "+std::string(arg));
    }
    if(int(!o.output.empty())+int(!o.sequence.empty())+int(o.benchmark)+int(!o.soundtrack.empty())>1)
        throw std::invalid_argument("Choose one of --output, --sequence, --soundtrack or --benchmark");
    if(!o.output.empty() && o.frames>1) throw std::invalid_argument("Use --sequence with multiple frames");
    if(int(o.game)+int(o.tour)+int(o.film)>1) throw std::invalid_argument("Choose --film, --tour or --game");
    if(o.warmup && !o.benchmark) throw std::invalid_argument("--warmup requires --benchmark");
    o.config.profiling=o.profile || o.benchmark || !o.headless();
    if((o.game || o.film) && !o.timeSpecified) o.start=0;
    if(o.film && !o.frames && !o.sequence.empty()) o.frames=uint32_t(std::round(24*o.fps));
    if(!o.frames) o.frames=o.output.empty() ? (o.sequence.empty()?0u:120u) : 1u;
    return o;
}
std::string numbered(uint32_t i) {
    std::ostringstream s;
    s<<"frame-"<<std::setw(6)<<std::setfill('0')<<i<<".png";
    return s.str();
}
void dolly(World& w,double seconds) {
    float phase=float(seconds)*0.245f;
    float amount=w.shot==2?2.65f:w.shot==4?3.8f:1.45f;
    w.camera(w.shot,std::sin(phase)*amount);
}
void capture(World& w,Journey& game,Renderer& renderer,const Options& o) {
    using Timer=std::chrono::steady_clock;
    auto start=Timer::now();
    auto measured=start;
    Performance perf;
    uint64_t ticks=0;
    for(uint32_t i=0;i<o.frames;i++) {
        double t=double(i)/o.fps;
        if(o.film) w.film(o.start+t);
        if(o.tour) dolly(w,t);
        if(o.game) {
            auto targetTick=uint64_t(std::llround((o.start+t)*60));
            while(ticks<targetTick && !game.complete()) {
                auto dir=game.nextGoal()-xz(game.feet());
                game.step(glm::normalize(dir),false,false,1.f/60);
                ++ticks;
            }
            if(game.complete()) {
                game.step({},false,false,float(targetTick-ticks)/60);
                ticks=targetTick;
            } else w.scene.camera.target=xyz(game.nextGoal(),w.surface(game.nextGoal())+1.43f);
        }
        w.animate(o.start+t);
        game.update(1);
        Image image;
        game.draw(o.config.size);
        if(i==0 && o.benchmark) {
            auto warmup=o.warmup.value_or(8u);
            std::cout<<"Offscreen "<<o.config.size.width<<'x'<<o.config.size.height
                     <<", render scale "<<o.config.renderScale<<", TAA "<<(o.config.temporalAA?"on":"off")
                     <<", warmup "<<warmup<<", samples "<<o.frames<<std::endl;
            for(unsigned j=0;j<warmup;j++) renderer.render(w.scene,nullptr,&game.hud);
            renderer.wait();
            while(renderer.nextTiming()) {}
            renderer.resetHistory();
            measured=Timer::now();
        }
        renderer.render(w.scene,o.benchmark?nullptr:&image,&game.hud);
        if(o.config.profiling) perf.gather(renderer);
        if(!o.sequence.empty()) image.write(o.sequence/numbered(i));
        else if(!o.output.empty()) image.write(o.output);
        if(i==0 || (i+1)%30==0 || i+1==o.frames) {
            auto stats=renderer.stats();
            std::cout<<"Frame "<<i+1<<"/"<<o.frames<<" : "<<stats.visible<<" visible instances, "
                     <<stats.drawCalls<<" draws, "<<stats.triangles<<" triangles across all passes"<<std::endl;
            if(o.config.profiling && i==0) {
                auto& counts=stats.passTriangles;
                std::cout<<"Triangles   view "<<counts[0]<<", reflection "<<counts[1]
                         <<", near shadow "<<counts[2]<<", far shadow "<<counts[3]<<'\n';
            }
        }
    }
    renderer.wait();
    auto end=Timer::now();
    if(o.config.profiling) {
        perf.gather(renderer);
        perf.print(std::chrono::duration<double>(end-measured).count(),o.benchmark);
    }
    std::cout<<std::fixed<<std::setprecision(3)<<std::chrono::duration<double>(end-start).count()
             <<" s including first upload, any warmup and image I/O\n";
    if(game.collecting()) std::cout<<game.count()<<"/5 spirits\n";
}

void play(World& w,Journey& game,Window& window,Renderer& renderer,const Options& o) {
    Mixer mixer;
    std::unique_ptr<AudioDevice> device;
    Sound pickup;
    bool muted=false;
    if(!o.silent) {
        device=std::make_unique<AudioDevice>(mixer);
        if(device->active()) {
            pickup=std::make_shared<Clip>(chime());
            mixer.play(std::make_shared<Clip>(lakeMusic()),{0.61f,1,true});
        } else std::cerr<<"Audio output unavailable. Continuing silently.\n";
    }
    Loop loop;
    loop.overlay=&game.hud;
    FlyCamera fly;
    uint32_t frame=0,serial=0;
    LiveCounter counter;
    counter.enabled=o.profile;
    double travel=0;
    bool frozen=false, captured=true, tour=o.tour, film=o.film,jump=false;
    window.captureMouse(captured);
    auto changeView=[&](unsigned index){
        game.end();
        film=false;
        tour=false;
        renderer.resetHistory();
        w.camera(index);
    };
    loop.input=[&](const Input& keys,double dt) {
        if(keys.pressed(Key::Escape)) window.close();
        if(keys.pressed(Key::F3)) counter.enabled=!counter.enabled;
        if(keys.pressed(Key::F11)) window.fullscreen(!window.fullscreen());
        if(keys.pressed(Key::Tab)) {captured=!captured;window.captureMouse(captured);}
        if(keys.pressed(Key::M)) {muted=!muted;mixer.volume(muted?0.f:1.f);}
        if(keys.pressed(Key::T)) w.lighting(LightPreset((int(w.preset)+1)%4));
        if(keys.pressed(Key::Enter)) frozen=!frozen;
        if(keys.pressed(Key::P)) {
            do {loop.screenshot=std::filesystem::path("captures")/numbered(++serial);}
            while(std::filesystem::exists(loop.screenshot));
            std::cout<<"Capture "<<loop.screenshot<<'\n';
        }
        if(keys.pressed(Key::C)) {
            film=false;
            tour=!tour;
            travel=0;
            game.end();
        }
        if(keys.pressed(Key::G)) {
            film=false;
            tour=false;
            game.start(true);
        }
        if(keys.pressed(Key::F)) {
            film=false;
            tour=false;
            if(game.walking()) game.end(); else game.start(false);
        }
        if(keys.pressed(Key::R)) {
            if(game.collecting() && game.complete()) game.start(true);
            else if(game.walking()) game.resetPosition(); else changeView(w.shot);
        }
        for(int n=0;n<6;n++) if(keys.pressed(Key(int(Key::One)+n))) changeView(n+1);
        if(tour || film || (game.collecting() && game.complete())) return;
        jump=jump || (game.walking() && keys.pressed(Key::Space));
        fly.speed=game.walking()?0.f:6.1f;
        auto& cam=w.scene.camera;
        fly.update(cam,keys,float(dt),captured || keys.down(Key::MouseRight));
        if(!game.walking()) {
            float lift=std::max(0.0f,w.scene.water.level+0.18f-cam.position.y);
            cam.position.y+=lift; cam.target.y+=lift;
        }
    };
    loop.fixed=[&](double dt) {
        if(frozen) w.scene.time-=dt;
        if(tour && !frozen) travel+=dt;
        if(!game.walking()) return;
        auto& keys=window.input();
        auto axis=[&](Key a,Key b) {return float(keys.down(a))-float(keys.down(b));};
        vec2 forward=glm::normalize(xz(w.scene.camera.direction()));
        vec2 right(-forward.y,forward.x);
        vec2 dir=forward*axis(Key::W,Key::S)+right*axis(Key::D,Key::A);
        auto oldCount=game.count();
        game.step(dir,jump,keys.down(Key::Shift),float(dt));
        if(pickup && game.count()>oldCount) {
            constexpr float tones[]={1,1.12246f,1.25992f,1.49831f,2};
            auto p=Journey::route[oldCount];
            mixer.play(pickup,{0.81f,tones[oldCount],false,xyz(p,w.surface(p)+1.16f),4.5f});
        }
        jump=false;
    };
    loop.frame=[&](float blend) {
        if(film) w.film(w.scene.time);
        if(tour) dolly(w,travel);
        w.animate(w.scene.time);
        game.update(blend);
        game.draw(window.framebufferSize(),counter.enabled?counter.label:std::string_view{});
        if(pickup) mixer.listener(w.scene.camera);
    };
    std::string title;
    loop.presented=[&](const RenderStats&) {
        counter.update(renderer);
        std::string mode=game.collecting()?game.complete()?"Moonrise  |  5/5":"Lights  "+std::to_string(game.count())+"/5":
                         game.walking()?"Walk":film?"Film":tour?"Tour":"Fly";
        auto text="花霞  /  Hanagasumi     "+mode+"     [G] 五つの灯    [T] 時間帯    [1-6] 視点    [P] 撮影    [F3] FPS    [F11] 全画面    [Esc] 終了";
        if(text!=title) {title=text;window.title(title);}
        if(++frame==o.frames) window.close();
    };
    loop.run(window,renderer,w.scene);
}
int run(int argc,char** argv) {
    Options options=parse(argc,argv);
    if(!options.soundtrack.empty()) {
        lakeMusic().write(options.soundtrack);
        return 0;
    }
    std::unique_ptr<Window> window;
    if(!options.headless()) window=std::make_unique<Window>(options.config.size,"花霞  /  Hanagasumi     ·     読み込み中");
    // Keep GLFW and Vulkan on the main thread. An offscreen capture does
    // not need an extra thread. It also reports the world build separately.
    Loading progress;
    auto start=std::chrono::steady_clock::now();
    auto build=std::async(window?std::launch::async:std::launch::deferred,[&] {
        auto contents=options.fullGeometry?World::Contents::Complete:World::Contents::Realtime;
        auto result=std::make_unique<World>(options.seed,options.config.quality,contents,&progress);
        if(!options.fullGeometry && options.config.quality==Quality::Ultra) {
            auto cache=options.cache?cacheDirectory():std::filesystem::path{};
            bool hit=result->prepareRaster(cache,&progress);
            std::cout<<"Ultra assets "<<(hit?"restored from cache":"generated")<<std::endl;
        }
        progress.begin(Loading::Finalize);
        return result;
    });
    struct CancelOnExit {
        Loading& loading;
        ~CancelOnExit() {loading.cancel=true;}
    } cancel{progress};
    Renderer renderer(options.config,window.get());
    std::cout<<"Vulkan 1.3 | "<<renderer.deviceName()<<" | seed "<<options.seed<<std::endl;
    if(!window) start=std::chrono::steady_clock::now();
    else {
        constexpr const char* labels[]={"山と湖","社殿と橋","桜と森","草花","形状の準備","木々と草花の陰影","仕上げ"};
        std::string last;
        while(build.wait_for(50ms)!=std::future_status::ready) {
            window->poll();
            if(window->closed() || window->input().down(Key::Escape)) progress.cancel=true;
            auto elapsed=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now()-start);
            auto label=progress.cancel?"終了中":labels[progress.stage.load()];
            auto title=std::string("花霞  /  Hanagasumi     ·     ")+label+"     "+std::to_string(elapsed.count())+" s";
            if(title!=last) {window->title(title);last=title;}
        }
        if(progress.cancel) return 0;
        window->title("花霞  /  Hanagasumi     ·     描画の準備");
    }
    auto world=build.get();
    World& w=*world;
    Journey game(w);
    // Adding the font later would invalidate GPU assets on the first F3 or G.
    if(window) game.prepareHud();
    w.lighting(options.light);
    w.camera(options.view);
    w.animate(options.start);
    if(options.film) w.film(options.start);
    if(options.game) game.start(true);
    if(options.config.profiling) {
        constexpr const char* quality[]={"Draft","Balanced","High","Ultra"};
        std::cout<<"World "<<quality[int(options.config.quality)]<<" ready in "
                 <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s"<<std::endl;
    }
    if(options.headless()) capture(w,game,renderer,options);
    else play(w,game,*window,renderer,options);
    return renderer.validationErrors()?2:0;
}
} // namespace
} // namespace valley
int main(int argc,char** argv) try {
#ifdef _WIN32
    // A double click creates a private console. Keep inherited terminals
    // intact for scripted capture, benchmarking and error reporting.
    DWORD processes[2];
    if(argc==1 && GetConsoleProcessList(processes,2)==1) FreeConsole();
#endif
    return valley::run(argc,argv);
} catch(const std::exception& e) {
#ifdef _WIN32
    if(argc==1) {
        auto message=std::wstring(L"花霞を起動できませんでした。Vulkan 1.3 対応のグラフィックドライバーをご確認ください。\n\n");
        const std::string what=e.what();
        message.append(what.begin(),what.end());
        MessageBoxW(nullptr,message.c_str(),L"Runeal / 花霞",MB_OK|MB_ICONERROR);
    }
#endif
    std::cerr<<"Runeal: "<<e.what()<<"\nRun with --help for usage.\n";
    return 1;
}
