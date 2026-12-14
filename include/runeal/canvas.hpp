#pragma once
#include "scene.hpp"
#include <map>

namespace runeal {

// Rasterize a selected set of code points into a scene texture once at load time.
// Text is drawn in UTF-32. Bake additional code points before using them.
class Font {
public:
    static Font load(Scene& scene,const std::filesystem::path& path,float height=48,
                     std::u32string_view letters={});
    static Font bake(Scene& scene,std::span<const uint8_t> ttf,float height=48,
                     std::u32string_view letters={});
    // Raised lettering for signs and stonework. Centred on the glyph's
    // bounding box in XY with the front face at +depth along Z, in metres.
    static Mesh extrude(std::span<const uint8_t> ttf,char32_t glyph,float height,float depth,
                        unsigned curveSteps=6);
    vec2 measure(std::u32string_view text,float height) const;
private:
    friend class Canvas;
    struct Glyph {
        vec2 offset,size;
        vec4 uv;
        float advance;
    };
    const Glyph& glyph(char32_t code) const;
    std::map<char32_t,Glyph> glyphs;
    MaterialId atlas;
};

struct CanvasVertex {
    vec2 clip;
    float stroke;
    vec2 halfExtent;
    float radius;
    vec2 uv;
    vec4 color;
    vec2 local;
};
struct CanvasBatch {
    MaterialId material;
    uint32_t first,count;
};

// An immediate-mode drawing list. Coordinates are virtual pixels from the top left.
// The renderer blends it after tone mapping, at the full output resolution.
class Canvas {
public:
    explicit Canvas(vec2 size={1280,720});
    void clear();
    void clear(vec2 size);
    vec2 size() const {return extent;}
    void rect(vec2 topLeft,vec2 size,vec4 color,float radius=0,float stroke=0,float angle=0);
    void line(vec2 a,vec2 b,float width,vec4 color);
    void circle(vec2 center,float radius,vec4 color,float stroke=0);
    void sprite(MaterialId material,vec2 topLeft,vec2 size,vec4 tint=vec4(1),
                vec4 uv={0,0,1,1},float angle=0);
    void text(const Font& font,std::u32string_view text,vec2 topLeft,float height,vec4 tint=vec4(1));
    std::span<const CanvasVertex> vertices() const {return stream;}
    std::span<const CanvasBatch> batches() const {return runs;}
private:
    void quad(MaterialId material,vec2 corner,vec2 size,vec4 color,vec4 uv,
              float radius,float stroke,float angle);
    vec2 extent;
    std::vector<CanvasVertex> stream;
    std::vector<CanvasBatch> runs;
};

} // namespace runeal
