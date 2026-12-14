#include <runeal/canvas.hpp>
#include <runeal/geometry.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <stb_truetype.h>

namespace runeal {
namespace {
struct Edge {
    vec2 a,b;
    float at(float y) const {
        if(y==a.y) return a.x;
        if(y==b.y) return b.x;
        return glm::mix(a.x,b.x,(y-a.y)/(b.y-a.y));
    }
    int winding() const {return a.y<b.y?1:-1;}
};
std::vector<Edge> contours(std::span<const stbtt_vertex> vertices,unsigned steps) {
    std::vector<Edge> edges;
    vec2 current(0),start(0);
    auto line=[&](vec2 to) {
        if(to!=current) edges.push_back({current,to});
        current=to;
    };
    for(auto& v:vertices) {
        vec2 p(v.x,v.y);
        if(v.type==STBTT_vmove) {
            line(start);
            current=start=p;
        } else if(v.type==STBTT_vline) line(p);
        else {
            vec2 origin=current,c(v.cx,v.cy),d(v.cx1,v.cy1);
            for(unsigned i=1;i<steps;i++) {
                float t=float(i)/steps,s=1-t;
                if(v.type==STBTT_vcurve) line(origin*(s*s)+c*(2*t*s)+p*(t*t));
                else line(origin*(s*s*s)+c*(3*t*s*s)+d*(3*t*t*s)+p*(t*t*t));
            }
            line(p);
        }
    }
    line(start);
    return edges;
}
} // namespace

Mesh Font::extrude(std::span<const uint8_t> ttf,char32_t code,float height,float depth,
                   unsigned steps) {
    if(!(height>0 && depth>0 && std::isfinite(height+depth)) || steps<1 || steps>64 ||
       code>0x10ffff || ttf.size()<12) throw std::invalid_argument("Invalid glyph settings");
    stbtt_fontinfo font{};
    int offset=stbtt_GetFontOffsetForIndex(ttf.data(),0);
    if(offset<0 || size_t(offset)+12>ttf.size() || !stbtt_InitFont(&font,ttf.data(),offset))
        throw std::invalid_argument("Invalid TrueType font");
    int index=stbtt_FindGlyphIndex(&font,int(code));
    if(!index) throw std::invalid_argument("Missing glyph in font");
    stbtt_vertex* data=nullptr;
    int count=stbtt_GetGlyphShape(&font,index,&data);
    auto release=[&](stbtt_vertex* ptr){stbtt_FreeShape(&font,ptr);};
    std::unique_ptr<stbtt_vertex,decltype(release)> guard(data,release);
    if(!data || count<3) throw std::invalid_argument("Glyph has no outline");
    auto edges=contours(std::span(data,size_t(count)),steps);
    vec2 lo(1.e10f),hi(-1.e10f);
    double area=0;
    std::vector<float> knots;
    for(auto& e:edges) {
        lo=glm::min(lo,e.a);
        hi=glm::max(hi,e.a);
        knots.push_back(e.a.y);
        area+=double(e.a.x)*e.b.y-double(e.b.x)*e.a.y;
    }
    if(hi.x<=lo.x || hi.y<=lo.y) throw std::invalid_argument("Empty glyph bounds");
    vec2 center=(hi+lo)*0.5f;
    float scale=height/(hi.y-lo.y);
    auto point=[&](vec2 p,float z){return vec3((p-center)*scale,z);};
    Geometry g;
    vec3 z(0,0,1);
    for(auto e:edges) {
        if(area<0) std::swap(e.a,e.b);
        // Normalize in font units so millimetre-scale engravings work.
        vec3 n=glm::normalize(glm::cross(vec3(e.b-e.a,0),z));
        auto k=g.vertex({point(e.a,0),n,{0,0}});
        g.vertex({point(e.b,0),n,{1,0}});
        g.vertex({point(e.b,depth),n,{1,1}});
        g.vertex({point(e.a,depth),n,{0,1}});
        g.quad(k,k+1,k+2,k+3);
    }

    // Slice between successive outline vertices and fill the trapezoids by
    // nonzero winding. Interior contours become holes, without a bitmap atlas.
    std::sort(knots.begin(),knots.end());
    knots.erase(std::unique(knots.begin(),knots.end()),knots.end());
    std::vector<Edge> active;
    for(size_t j=1;j<knots.size();j++) {
        float a=knots[j-1],b=knots[j],middle=0.5f*(a+b);
        active.clear();
        for(auto e:edges)
            if(std::min(e.a.y,e.b.y)<=a && std::max(e.a.y,e.b.y)>=b)
                active.push_back(e);
        std::sort(active.begin(),active.end(),[&](Edge x,Edge y){return x.at(middle)<y.at(middle);});
        int winding=0;
        Edge left{};
        for(auto right:active) {
            if(!winding) left=right;
            winding+=right.winding();
            if(winding) continue;
            vec2 points[]={{left.at(a),a},{right.at(a),a},{right.at(b),b},{left.at(b),b}};
            for(int facing=0;facing<2;facing++) {
                auto k=uint32_t(g.mesh.vertices.size());
                for(auto p:points) g.vertex({point(p,facing?depth:0),facing?z:-z,(p-lo)/(hi-lo)});
                if(points[1].x>points[0].x) g.triangle(k,k+(facing?1:2),k+(facing?2:1));
                if(points[2].x>points[3].x) g.triangle(k,k+(facing?2:3),k+(facing?3:2));
            }
        }
    }
    return g.finish();
}
} // namespace runeal
