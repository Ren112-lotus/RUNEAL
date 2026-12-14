#include <runeal/spatial.hpp>
#include <runeal/geometry.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <unordered_map>

namespace runeal {
void scatterSurface(const Mesh& mesh,const mat4& world,float density,uint32_t seed,
                    const std::function<void(const SurfaceSample&)>& visit) {
    glm::mat3 linear(world);
    float det=glm::determinant(linear);
    if(!(density>=0 && std::isfinite(density) && std::abs(det)>1e-18f && std::isfinite(det))
       || mesh.indices.size()%3 || !visit)
        throw std::invalid_argument("Invalid sampling density, transform or surface");
    if(!density) return;
    auto normalMatrix=glm::transpose(glm::inverse(linear));
    Random random(seed);
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        const auto& a=mesh.vertices.at(mesh.indices[i]);
        const auto& b=mesh.vertices.at(mesh.indices[i+1]);
        const auto& c=mesh.vertices.at(mesh.indices[i+2]);
        auto edge1=linear*(b.position-a.position);
        auto edge2=linear*(c.position-a.position);
        vec3 face=glm::cross(edge1,edge2);
        double count=0.5*glm::length(face)*density;
        if(!(count<UINT32_MAX))
            throw std::length_error("Too many samples on a face");
        uint32_t total=uint32_t(std::floor(count+double(random.unit())));
        if(!total) continue;
        vec3 p=vec3(world*vec4(a.position,1));
        for(uint32_t j=0;j<total;j++) {
            float t=std::sqrt(random.unit());
            float u=t*random.unit();
            vec3 w{1-t,u,t-u};
            auto n=normalMatrix*(a.normal*w.x+b.normal*w.y+c.normal*w.z);
            if(glm::dot(n,n)<1.e-16f) n=face;
            visit({p+edge1*w.y+edge2*w.z,glm::normalize(n),
                   a.uv*w.x+b.uv*w.y+c.uv*w.z,
                   a.color*w.x+b.color*w.y+c.color*w.z,w,uint32_t(i/3)});
        }
    }
}

namespace {
using glm::dvec3;

struct Ray {
    dvec3 origin,direction;
    unsigned x,y,z;
    double dx,dy,dz;
    Ray(dvec3 p,dvec3 d):origin(p),direction(d) {
        auto a=glm::abs(d);
        z=a.x>a.y?0:1;
        if(a.z>a[z]) z=2;
        x=(z+1)%3;
        y=(x+1)%3;
        if(d[z]<0) std::swap(x,y);
        dz=1/d[z];
        dx=d[x]*dz;
        dy=d[y]*dz;
    }

    bool intersects(const Bounds& b,double range) const {
        double first=0;
        for(unsigned i=0;i<3;i++) {
            if(direction[i]==0) {
                if(origin[i]<b.min[i] || origin[i]>b.max[i]) return false;
                continue;
            }
            double a=(b.min[i]-origin[i])/direction[i];
            double c=(b.max[i]-origin[i])/direction[i];
            if(a>c) std::swap(a,c);
            first=std::max(first,a);
            range=std::min(range,c);
            if(first>range) return false;
        }
        return true;
    }

    // Project along the dominant component so adjacent triangles evaluate
    // exactly the same edge functions with opposite signs.
    bool triangle(dvec3 a,dvec3 b,dvec3 c,double& range,vec3& weights) const {
        a-=origin;
        b-=origin;
        c-=origin;
        double ax=a[x]-dx*a[z],ay=a[y]-dy*a[z];
        double bx=b[x]-dx*b[z],by=b[y]-dy*b[z];
        double cx=c[x]-dx*c[z],cy=c[y]-dy*c[z];
        double u=cx*by-cy*bx,v=ax*cy-ay*cx,w=bx*ay-by*ax;
        if((u<0 || v<0 || w<0) && (u>0 || v>0 || w>0)) return false;
        double det=u+v+w;
        if(det==0) return false;
        double t=(u*a[z]+v*b[z]+w*c[z])*dz/det;
        if(t<0 || t>range) return false;
        weights=vec3(u/det,v/det,w/det);
        range=t;
        return true;
    }
};

struct Tree {
    struct Branch {
        Bounds box;
        uint32_t start=0,count=0;
    };
    std::vector<Branch> nodes;
    std::vector<uint32_t> order;

    void split(std::span<const Bounds> boxes,uint32_t node,uint32_t start,uint32_t end) {
        Bounds b,centers;
        for(uint32_t i=start;i<end;i++) {
            auto& item=boxes[order[i]];
            b.expand(item.min);b.expand(item.max);
            centers.expand(item.center());
        }
        if(end-start<=6) {
            nodes[node]={b,start,end-start};
            return;
        }
        vec3 ext=centers.extent();
        unsigned axis=ext.x>ext.y?0:1;
        if(ext.z>ext[axis]) axis=2;
        uint32_t middle=start+(end-start)/2;
        std::nth_element(order.begin()+start,order.begin()+middle,order.begin()+end,
            [&](auto a,auto b){return boxes[a].center()[axis]<boxes[b].center()[axis];});
        auto child=uint32_t(nodes.size());
        nodes[node]={b,child,0};
        nodes.resize(child+2);
        split(boxes,child,start,middle);
        split(boxes,child+1,middle,end);
    }

    void build(std::span<const Bounds> boxes) {
        if(boxes.empty()) return;
        if(boxes.size()>UINT32_MAX/2) throw std::length_error("Too many collision primitives");
        order.resize(boxes.size());
        std::iota(order.begin(),order.end(),0u);
        nodes.reserve(boxes.size()/2+1);
        nodes.resize(1);
        split(boxes,0,0,uint32_t(order.size()));
    }

    template<class Visit>
    bool traverse(const Ray& ray,const double& limit,Visit visit) const {
        if(nodes.empty()) return false;
        // Median splits bound depth by the number of index bits.
        uint32_t stack[33]={0};
        int top=1;
        while(top) {
            auto& node=nodes[stack[--top]];
            if(!ray.intersects(node.box,limit)) continue;
            if(!node.count) {
                stack[top++]=node.start;
                stack[top++]=node.start+1;
            } else {
                for(uint32_t i=0;i<node.count;i++)
                    if(visit(order[node.start+i])) return true;
            }
        }
        return false;
    }
};

struct Shape {
    std::vector<vec3> points;
    std::vector<glm::uvec3> faces;
    Tree tree;
    explicit Shape(const Mesh& mesh) {
        points.reserve(mesh.vertices.size());
        for(auto& v:mesh.vertices) points.push_back(v.position);
        std::vector<Bounds> bounds;
        bounds.reserve(mesh.indices.size()/3);
        faces.reserve(mesh.indices.size()/3);
        for(size_t i=0;i<mesh.indices.size();i+=3) {
            auto id=mesh.indices.data()+i;
            auto& face=faces.emplace_back(id[0],id[1],id[2]);
            auto& box=bounds.emplace_back();
            for(int k=0;k<3;k++) box.expand(points[face[k]]);
        }
        tree.build(bounds);
    }
};

struct Entry {
    glm::dmat4 local;
    uint32_t shape;
};
} // namespace

struct TriangleIndex::Impl {
    Tree root;
    std::vector<Shape> shapes;
    std::vector<Entry> transforms;

    Impl(const Scene& scene,std::span<const Instance> instances) {
        std::unordered_map<uint32_t,uint32_t> keys;
        std::vector<Bounds> boxes;
        for(auto& it:instances) {
            auto& model=it.model;
            auto& mesh=scene.get(model.mesh);
            glm::dmat4 world(it.world);
            if(model.skin || !(std::abs(glm::determinant(glm::dmat3(world)))>1.e-20))
                throw std::invalid_argument("Collision meshes require nonsingular rigid transforms");
            auto [key,inserted]=keys.emplace(model.mesh.index,uint32_t(shapes.size()));
            if(inserted) shapes.emplace_back(mesh);
            transforms.push_back({glm::inverse(world),key->second});
            Bounds bounds=mesh.bounds.transformed(it.world);
            auto e=0.000001f*(vec3(1)+glm::max(glm::abs(bounds.min),glm::abs(bounds.max)));
            bounds.min-=e;
            bounds.max+=e;
            boxes.push_back(bounds);
        }
        root.build(boxes);
    }

    std::optional<SurfaceHit> cast(vec3 origin,vec3 direction,float distance,bool first) const {
        if(!(distance>=0 && std::isfinite(glm::length(origin)) && glm::length(direction)>1.e-17f
            && std::isfinite(glm::length(direction)))) throw std::invalid_argument("Invalid ray");
        Ray world(origin,glm::normalize(dvec3(direction)));
        double range=distance;
        std::optional<SurfaceHit> result;
        root.traverse(world,range,[&](uint32_t i) {
            auto& item=transforms[i];
            auto& shape=shapes[item.shape];
            glm::dmat3 axes(item.local);
            Ray local(axes*world.origin+dvec3(item.local[3]),axes*world.direction);
            return shape.tree.traverse(local,range,[&](uint32_t tri) {
                auto face=shape.faces[tri];
                auto& points=shape.points;
                dvec3 a(points[face.x]),b(points[face.y]),c(points[face.z]);
                vec3 weights;
                if(!local.triangle(a,b,c,range,weights)) return false;
                auto n=glm::normalize(glm::transpose(axes)*glm::cross(b-a,c-a));
                if(glm::dot(n,world.direction)>0) n=-n;
                result=SurfaceHit{vec3(world.origin+range*world.direction),vec3(n),weights,float(range),i,tri};
                return first;
            });
        });
        return result;
    }
};

TriangleIndex::TriangleIndex(const Scene& scene,std::span<const Instance> objects)
    :impl(std::make_unique<Impl>(scene,objects)) {}
TriangleIndex::~TriangleIndex()=default;
TriangleIndex::TriangleIndex(TriangleIndex&&) noexcept=default;
TriangleIndex& TriangleIndex::operator=(TriangleIndex&&) noexcept=default;
std::optional<SurfaceHit> TriangleIndex::raycast(vec3 p,vec3 d,float range) const {
    return impl->cast(p,d,range,false);
}
bool TriangleIndex::blocked(vec3 p,vec3 d,float range) const {
    return impl->cast(p,d,range,true).has_value();
}
} // namespace runeal
