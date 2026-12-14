#include "journey.hpp"
#include "mincho.hpp"
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace valley {
void Journey::prepareHud() {
    if(!font) font=Font::bake(w.scene,mincho,60,letters);
}
void Journey::draw(Size window,std::string_view performance) {
    hud.clear();
    if((!collecting() && performance.empty()) || !window.width || !window.height) return;
    prepareHud();
    float aspect=float(window.width)/window.height;
    float width=std::max(720.f,900.f*aspect);
    float height=width/aspect;
    hud.clear({width,height});
    float t=float(age),since=float(age-litAt);

    auto ink=vec4(srgb(0x10182a),0.82f);
    auto gold=vec4(srgb(0xfad69c),1);
    auto ivory=vec4(srgb(0xfffae7),1);
    auto mint=vec4(srgb(0x78fced),1);
    if(!performance.empty()) {
        std::u32string text(performance.begin(),performance.end());
        float size=22;
        vec2 extent=font->measure(text,size);
        auto corner=vec2(width-extent.x-48,width>extent.x+508?47.f:132.f);
        hud.rect(corner-vec2(15,10),extent+vec2(30,20),ink,7);
        hud.text(*font,text,corner,size,mint);
    }
    if(!collecting()) return;
    constexpr float pi=glm::pi<float>();
    auto diamond=[&](vec2 center,float half,vec4 color,float stroke=0.f) {
        hud.rect(center-half,vec2(2*half),color,1.5f,stroke,pi/4);
    };
    auto caption=[&](std::u32string_view text,float y,float size,float fade) {
        if(fade<0.001f) return;
        vec2 span=font->measure(text,size);
        vec2 start((width-span.x)*0.5f,y);
        auto alpha=vec4(1,1,1,fade);
        hud.rect(start-vec2(27,12),span+vec2(54,26),ink*alpha,8);
        hud.text(*font,text,start,size,ivory*alpha);
        for(float side:{-1.f,1.f})
            diamond(vec2(width*0.5f+side*(span.x*0.5f+27.f),y+size*0.5f),4,gold*alpha);
    };

    hud.rect({38,36},{360,68},ink,10);
    hud.rect({42,40},{352,60},vec4(gold.r,gold.g,gold.b,0.42f),7,1.25f);
    hud.text(*font,U"五つの灯",{62,52},34,ivory);
    hud.line({195,53},{195,87},1.4f,gold);
    for(size_t i=0;i<route.size();i++) {
        vec2 pos(226.f+float(i)*35.6f,70);
        diamond(pos,8.6f,i<=visited?gold:vec4(0.64f,0.63f,0.58f,0.48f),1.7f);
        if(i<visited) diamond(pos,5.8f,mint);
        if(i==visited) hud.circle(pos,2.7f+1.1f*std::sin(t*3.45f),mint);
        if(i+1==visited && since<0.95f)
            hud.circle(pos,11+since*24,vec4(vec3(mint),1-since),1.66f);
    }

    if(complete()) {
        caption(U"湖に月が昇った",height*0.73f,42,glm::smoothstep(0.f,0.48f,since));
        caption(U"G   もう一度       F   飛行",height-103,26,glm::smoothstep(0.35f,0.89f,since));
        return;
    }
    caption(U"WASD   移動      Shift   走る      Space   跳ぶ",height-102,27,
            1.f-glm::smoothstep(4.65f,6.35f,t));

    // Indicate which way to turn when the next beacon has left the screen.
    auto& camera=w.scene.camera;
    auto q=nextGoal();
    vec3 target=xyz(q,w.surface(q)+1.24f);
    vec4 projected=camera.projection(aspect)*camera.view()*vec4(target,1);
    vec2 clip=vec2(projected)/std::max(projected.w,0.001f);
    if(projected.w>0 && std::abs(clip.x)<0.9f && std::abs(clip.y)<0.88f) return;
    vec2 direction=clip;
    if(projected.w<=0) direction={projected.x<0?-1.f:1.f,0};
    direction/=std::max(std::abs(direction.x),std::abs(direction.y));
    vec2 point=hud.size()*0.5f+(hud.size()*0.5f-vec2(68))*direction;
    vec2 toward=glm::normalize(direction),side(-toward.y,toward.x);
    hud.circle(point,24,ink);
    hud.circle(point,24,gold,1.55f);
    for(float sign:{-1.f,1.f}) hud.line(point+toward*7.f,point-toward*5.f+side*sign*9.f,3.8f,mint);
}
} // namespace valley
