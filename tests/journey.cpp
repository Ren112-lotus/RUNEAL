#include "test.hpp"
#include "journey.hpp"
#include "soundscape.hpp"
using namespace valley;
int main() try {
    World w(701);
    Journey game(w);
    CHECK(!game.walking());
    game.draw({1280,720});
    CHECK(game.hud.vertices().empty());
    game.start(true);
    game.draw({1280,720});
    CHECK(game.hud.vertices().size()>20 && game.hud.batches().size()>2);
    auto startCount=game.hud.vertices().size();
    std::swap(w.scene.camera.position,w.scene.camera.target);
    game.draw({1280,720});
    CHECK(game.hud.vertices().size()>startCount);
    game.resetPosition();
    CHECK(game.collecting() && w.preset==LightPreset::Sunset);
    for(int i=0;i<1800 && !game.complete();i++) {
        auto dir=game.nextGoal()-xz(game.feet());
        game.step(glm::normalize(dir),false,false,1.f/60);
        game.update(1.f);
    }
    std::cout<<game.count()<<"/5 lights at "<<game.feet().x<<", "<<game.feet().y<<", "<<game.feet().z<<'\n';
    CHECK(game.complete());
    game.step({},false,false,3);
    game.update(1);
    CHECK(w.shot==6 && w.scene.camera.position.z>9);
    game.draw({720,1280});
    CHECK(!game.hud.vertices().empty());
    CHECK(w.preset==LightPreset::Moon);
    CHECK(glm::length(xz(game.feet())-Journey::route.back())<1.27f);
    game.end();
    CHECK(!game.walking());
    game.start(false);
    CHECK(game.count()==0 && !game.collecting());
    for(unsigned i=1;i<=6;i++) {
        w.camera(i);
        CHECK(std::isfinite(w.scene.camera.view()[0].x));
        CHECK(w.scene.camera.position.y>w.surface(xz(w.scene.camera.position)));
    }
    w.animate(5.0);
    auto bird=w.birds.front().body;
    vec3 start=w.scene.node(bird).local.position;
    w.animate(6.0);
    CHECK(!close(start,w.scene.node(bird).local.position));
    w.animate(5.0);
    CHECK(close(start,w.scene.node(bird).local.position));
    for(int i=0;i<=576;++i) {
        double t=i/24.0;
        w.film(t);
        CHECK(std::isfinite(w.scene.camera.view()[0].x));
        CHECK(w.scene.camera.position.y>w.surface(xz(w.scene.camera.position)));
        CHECK(w.shot==(t<5.5?1:t<10?2:t<14?5:t<19.5?4:t<24?6:1));
    }
    auto music=lakeMusic();
    music.validate();
    CHECK(music.channels==2 && music.frames()==music.rate*24);
    CHECK(std::abs(music.samples[0]-music.samples[music.samples.size()-2])<0.02f);
    auto effect=chime();
    effect.validate();
    CHECK(effect.channels==1 && close(effect.samples.back(),0));
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
