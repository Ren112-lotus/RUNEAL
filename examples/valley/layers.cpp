#include "layers.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

namespace valley {
namespace {

// Four coverage samples and filtered material attributes per texel. There is
// no lighting in the atlas: albedo, normal and ambient occlusion remain
// separate so that shadows and the sun can move across the foliage.
struct Texel {
    vec3 colour{0},normal{0};
    float occlusion=0;
    uint32_t coverage=0;
    unsigned weight=0;
};

struct Slice {
    std::vector<Texel> texels;
    int side;
    explicit Slice(int n):texels(size_t(n)*n),side(n) {}
    void triangle(vec2 p,vec2 q,vec2 r,const Vertex& a,const Vertex& b,const Vertex& c) {
        vec2 u=q-p,v=r-p;
        float det=u.x*v.y-u.y*v.x;
        if(std::abs(det)<1.e-9f) return;
        vec2 xAxis=vec2(v.y,-u.y)/det, yAxis=vec2(-v.x,u.x)/det;
        glm::ivec2 lo(glm::max(glm::min(p,glm::min(q,r)),vec2(0)));
        glm::ivec2 hi(glm::min(glm::max(p,glm::max(q,r)),vec2(side-1)));
        auto inside=[](vec2 w) {return w.x>=0 && w.y>=0 && w.x+w.y<=1.f;};
        for(int y=lo.y;y<=hi.y;y++) {
            vec2 start=yAxis*(float(y)+0.25f-p.y);
            for(int x=lo.x;x<=hi.x;x++) {
                vec2 w=start+xAxis*(float(x)+0.25f-p.x);
                unsigned mask=unsigned(inside(w)) | (unsigned(inside(w+0.5f*xAxis))<<1) |
                    (unsigned(inside(w+0.5f*yAxis))<<2) | (unsigned(inside(w+0.5f*(xAxis+yAxis)))<<3);
                if(!mask) continue;
                auto& t=texels[y*side+x];
                float weight=float(std::popcount(mask));
                // Average the attributes at covered points. The mean of the
                // sample positions has the same affine barycentric weights.
                vec2 d=float(std::popcount(mask&10u))*xAxis+float(std::popcount(mask&12u))*yAxis;
                vec2 bc=w*weight+d*0.5f;
                float ac=weight-bc.x-bc.y;
                t.colour+=vec3(a.color)*ac+vec3(b.color)*bc.x+vec3(c.color)*bc.y;
                t.normal+=a.normal*ac+b.normal*bc.x+c.normal*bc.y;
                t.occlusion+=a.detail.x*ac+b.detail.x*bc.x+c.detail.x*bc.y;
                t.coverage|=mask;
                t.weight+=unsigned(weight);
            }
        }
    }
    void write(LayerAtlas& output,int left,int top) const {
        auto encode=[](uint8_t* dst,vec4 value) {
            auto v=glm::clamp(value,0.f,1.f)*255.f+0.5f;
            for(int i=0;i<4;i++) dst[i]=uint8_t(v[i]);
        };
        int width=int(output.colour.width);
        for(int y=0;y<side;y++) for(int x=0;x<side;x++) {
            auto& t=texels[y*side+x];
            if(!t.weight) continue;
            float coverage=float(std::popcount(t.coverage))*0.25f;
            float inv=1.f/float(t.weight);
            vec3 rgb=glm::sqrt(glm::max(vec3(0),t.colour*(0.25f*inv)));
            float square=glm::dot(t.normal,t.normal);
            vec3 n=square>1.e-12f?t.normal/std::sqrt(square):vec3(0,1,0);
            auto offset=4*((top+y)*width+left+x);
            // Premultiply both maps so that ordinary bilinear filtering
            // and the Vulkan mip chain do not produce dark fringes.
            encode(output.colour.rgba.data()+offset,vec4(rgb,1)*coverage);
            encode(output.normals.rgba.data()+offset,vec4(n*0.5f+0.5f,t.occlusion*inv)*coverage);
        }
    }
};

void project(const Mesh& source,LayerAtlas& output,AtlasPlan plan,int left,int top) {
    vec3 center=source.bounds.center(),extent=glm::max(source.bounds.extent(),vec3(0.0001f));
    int side=int(plan.edge),layers=int(plan.slices);
    constexpr float pad=3.f;
    std::vector<vec3> local;
    local.reserve(source.vertices.size());
    for(auto& v:source.vertices)
        local.push_back(0.5f+0.5f*(v.position-center)/extent);
    std::vector<Slice> slices;
    for(int i=0;i<layers;i++) slices.emplace_back(side);
    for(int axis=0;axis<3;axis++) {
        auto uv=[&](vec3 p) {
            return vec2(p[(axis+1)%3],p[(axis+2)%3])*(float(side)-2*pad)+pad;
        };
        for(auto& slice:slices) std::fill(slice.texels.begin(),slice.texels.end(),Texel{});
        auto& idx=source.indices;
        auto& v=source.vertices;
        for(size_t i=0;i<idx.size();i+=3) {
            auto a=idx[i],b=idx[i+1],c=idx[i+2];
            float z=(local[a][axis]+local[b][axis]+local[c][axis])/3;
            auto& slice=slices[std::clamp(int(z*layers),0,layers-1)];
            slice.triangle(uv(local[a]),uv(local[b]),uv(local[c]),v[a],v[b],v[c]);
        }
        for(int i=0;i<layers;i++) slices[i].write(output,left+axis*side,top+i*side);
    }
}

// A rectangular cutout for each orthogonal projection of each slice.
// Include a gutter to cover linear and mip filtering. A completely empty
// projection collapses to a point. Only its other two axes may be visible.
struct Cell {
    glm::ivec2 lo,hi;
    Cell(const Image& image,int x0,int y0,int side) {
        lo=glm::ivec2(side);
        hi=glm::ivec2(0);
        for(int y=0;y<side;y++) {
            const auto* row=image.rgba.data()+4*((y+y0)*image.width+x0);
            for(int x=0;x<side;x++) if(row[4*x+3]) {
                lo=glm::min(lo,glm::ivec2(x,y));
                hi=glm::max(hi,glm::ivec2(x+1,y+1));
            }
        }
        if(hi.x==0) lo=hi=glm::ivec2(side/2);
        else {
            int gutter=std::max(3,side/20);
            lo=glm::max(lo-gutter,glm::ivec2(3));
            hi=glm::min(hi+gutter,glm::ivec2(side-3));
        }
    }
    glm::uvec2 corner(glm::ivec2 p) const {
        return {unsigned(p.x?hi.x:lo.x),unsigned(p.y?hi.y:lo.y)};
    }
};
Mesh layerGeometry(const Mesh& source,const Image& image,AtlasPlan plan,int left,int top) {
    vec3 center=source.bounds.center(),extent=glm::max(source.bounds.extent(),vec3(0.0001f));
    int side=int(plan.edge),layers=int(plan.slices);
    // Position keeps the conservative source bounds. Normal stores the
    // half extents, UV the cell origin in texels, colour.rgb the pivot.
    // Each fp32 carries three exact 8-bit values for the X or Y corner
    // (colour.a or detail.x). The vertex shader selects one byte per axis.
    Geometry proxy;
    for(int i=0;i<layers;i++) {
        float z=(float(i)+0.5f)*2.f/float(layers)-1.f;
        int y=top+i*side;
        Cell a(image,left,y,side),b(image,left+side,y,side),c(image,left+2*side,y,side);
        auto start=uint32_t(proxy.mesh.vertices.size());
        for(auto p:std::array<glm::ivec2,4>{{{0,0},{1,0},{1,1},{0,1}}}) {
            auto packed=a.corner(p)|(b.corner(p)<<8u)|(c.corner(p)<<16u);
            vec3 position=center+extent*vec3(2.f*vec2(p)-1.f,z);
            proxy.vertex({position,extent,vec2(left,y),vec4(center,float(packed.x)),
                          {float(packed.y),source.windExtent}});
        }
        proxy.quad(start,start+1,start+2,start+3);
    }
    return proxy.finish();
}
} // namespace

LayerAtlas makeAtlas(const Scene& scene,std::span<const Model> models,AtlasPlan plan) {
    if(models.empty() || !plan.slices || plan.edge<=6 || plan.edge>255) throw std::invalid_argument("Invalid atlas dimensions");
    LayerAtlas atlas;
    atlas.material=scene.get(models[0].material);
    atlas.material.projectionAtlas=plan.edge;
    atlas.material.alphaCutoff=plan.cutoff;
    uint32_t n=uint32_t(models.size());
    uint32_t columns=std::max(1u,uint32_t(std::ceil(std::sqrt(n*plan.slices/3.f))));
    uint32_t rows=(n+columns-1)/columns;
    auto width=columns*3*plan.edge,height=rows*plan.slices*plan.edge;
    atlas.colour={width,height,std::vector<uint8_t>(size_t(width)*height*4)};
    atlas.normals=atlas.colour;
    return atlas;
}
void trimLayers(const Scene& scene,std::span<const Model> models,AtlasPlan plan,LayerAtlas& atlas) {
    uint32_t columns=atlas.colour.width/(3*plan.edge);
    atlas.proxies.reserve(models.size());
    for(size_t i=0;i<models.size();++i) {
        auto& mesh=scene.get(models[i].mesh);
        auto left=int((i%columns)*3*plan.edge),top=int((i/columns)*plan.slices*plan.edge);
        atlas.proxies.push_back(layerGeometry(mesh,atlas.colour,plan,left,top));
    }
}
void bakeLayers(const Scene& scene,std::span<const Model> models,AtlasPlan plan,LayerAtlas& output,
                runeal::detail::Workers& workers) {
    uint32_t columns=output.colour.width/(3*plan.edge);
    workers.run(models.size(),[&](size_t i) {
        project(scene.get(models[i].mesh),output,plan,int((i%columns)*3*plan.edge),
                int((i/columns)*plan.slices*plan.edge));
    });
}
} // namespace valley
