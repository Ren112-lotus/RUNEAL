#include <runeal/canvas.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

namespace runeal {
Font Font::load(Scene& scene,const std::filesystem::path& path,float height,std::u32string_view letters) {
    std::ifstream file(path,std::ios::ate|std::ios::binary);
    std::streamoff bytes=file.tellg();
    if(bytes<12 || bytes>INT32_MAX) throw std::runtime_error("Cannot read font: "+path.string());
    std::vector<uint8_t> data(static_cast<size_t>(bytes));
    file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(data.data()),bytes)) throw std::runtime_error("Truncated font");
    return bake(scene,data,height,letters);
}

Font Font::bake(Scene& scene,std::span<const uint8_t> ttf,float height,std::u32string_view letters) {
    // As with imported meshes, font data must come from a trusted asset source.
    if(ttf.size()<12 || !(height>=4 && height<=512)) throw std::invalid_argument("Invalid font");
    int offset=stbtt_GetFontOffsetForIndex(ttf.data(),0);
    stbtt_fontinfo face{};
    if(offset<0 || size_t(offset)+12>ttf.size() || !stbtt_InitFont(&face,ttf.data(),offset))
        throw std::invalid_argument("Invalid TrueType font");
    std::vector<int> codes;
    for(int c=32;c<=126;c++) codes.push_back(c);
    for(char32_t letter:letters)
        if(letter>=127 && letter<=0x10ffff && stbtt_FindGlyphIndex(&face,int(letter)))
            codes.push_back(int(letter));
    std::sort(codes.begin(),codes.end());
    codes.erase(std::unique(codes.begin(),codes.end()),codes.end());
    int ascent=0;
    stbtt_GetFontVMetrics(&face,&ascent,nullptr,nullptr);
    float baseline=ascent*stbtt_ScaleForPixelHeight(&face,height);
    std::vector<stbtt_packedchar> packed(codes.size());
    std::vector<uint8_t> bitmap;
    unsigned side=256;
    for(;;side*=2) {
        if(side>4096) throw std::length_error("Font atlas too large. Reduce height or character count.");
        bitmap.assign(side*side,0);
        stbtt_pack_context ctx{};
        if(!stbtt_PackBegin(&ctx,bitmap.data(),side,side,0,4,nullptr)) throw std::bad_alloc();
        stbtt_pack_range range{height,0,codes.data(),int(codes.size()),packed.data()};
        bool success=stbtt_PackFontRanges(&ctx,ttf.data(),0,&range,1)!=0;
        stbtt_PackEnd(&ctx);
        if(success) break;
    }
    Font font;
    for(size_t i=0;i<codes.size();i++) {
        auto g=packed[i];
        font.glyphs.emplace(codes[i],Glyph{vec2(g.xoff,baseline+g.yoff)/height,
            vec2(g.xoff2-g.xoff,g.yoff2-g.yoff)/height,vec4(g.x0,g.y0,g.x1,g.y1)/float(side),
            g.xadvance/height});
    }
    Image image{side,side,std::vector<uint8_t>(side*side*4,255)};
    for(size_t i=0;i<bitmap.size();++i) image.rgba[i*4+3]=bitmap[i];
    Material material;
    material.albedo=scene.texture(std::move(image));
    font.atlas=scene.material(material);
    return font;
}
const Font::Glyph& Font::glyph(char32_t code) const {
    auto it=glyphs.find(code);
    return it==glyphs.end()?glyphs.at(U'?'):it->second;
}
vec2 Font::measure(std::u32string_view text,float height) const {
    float width=0,line=0,lines=text.empty()?0.f:1.f;
    for(char32_t code:text) {
        if(code==U'\n') {line=0;++lines;continue;}
        line+=glyph(code).advance;
        width=std::max(width,line);
    }
    return vec2(width,lines)*height;
}

Canvas::Canvas(vec2 size) {clear(size);}
void Canvas::clear() {
    stream.clear();
    runs.clear();
}
void Canvas::clear(vec2 size) {
    if(!(size.x>0 && size.y>0 && std::isfinite(size.x+size.y)))
        throw std::invalid_argument("Invalid canvas extent");
    extent=size;
    clear();
}
void Canvas::quad(MaterialId material,vec2 corner,vec2 size,vec4 color,vec4 uv,
                  float radius,float stroke,float angle) {
    if(size.x<=0 || size.y<=0 || color.w<=0) return;
    if(stream.size()>UINT32_MAX-6) throw std::length_error("Canvas too large");
    if(runs.empty() || runs.back().material!=material)
        runs.push_back({material,uint32_t(stream.size()),0});
    runs.back().count+=6;
    vec2 half=size*0.5f;
    vec2 center=corner+half;
    radius=std::clamp(radius,0.f,std::min(half.x,half.y));
    float c=std::cos(angle),s=std::sin(angle);
    constexpr vec2 corners[]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
    for(auto a:corners) {
        vec2 local=(a-0.5f)*size;
        vec2 position=center+vec2(c*local.x-s*local.y,s*local.x+c*local.y);
        vec2 tex=glm::mix(vec2(uv),vec2(uv.z,uv.w),a);
        stream.push_back({2.f*position/extent-1.f,stroke,half,radius,tex,color,local});
    }
}
void Canvas::rect(vec2 corner,vec2 size,vec4 color,float radius,float stroke,float angle) {
    quad({},corner,size,color,{},radius,stroke,angle);
}
void Canvas::circle(vec2 center,float radius,vec4 color,float stroke) {
    rect(center-radius,vec2(2*radius),color,radius,stroke);
}
void Canvas::line(vec2 a,vec2 b,float width,vec4 color) {
    vec2 delta=b-a;
    vec2 size(glm::length(delta)+width,width);
    rect((a+b-size)*0.5f,size,color,width*0.5f,0,std::atan2(delta.y,delta.x));
}
void Canvas::sprite(MaterialId material,vec2 corner,vec2 size,vec4 tint,vec4 uv,float angle) {
    if(!material) throw std::invalid_argument("Sprite requires a material");
    quad(material,corner,size,tint,uv,0,0,angle);
}
void Canvas::text(const Font& font,std::u32string_view text,vec2 topLeft,float height,vec4 tint) {
    vec2 pen=topLeft;
    for(auto code:text) {
        if(code==U'\n') {pen.x=topLeft.x;pen.y+=height;continue;}
        auto& glyph=font.glyph(code);
        sprite(font.atlas,pen+glyph.offset*height,glyph.size*height,tint,glyph.uv);
        pen.x+=glyph.advance*height;
    }
}
} // namespace runeal
