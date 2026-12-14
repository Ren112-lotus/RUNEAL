#include <runeal/sculpt.hpp>
#include <runeal/spatial.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>

namespace {
using namespace runeal;
void expect(bool value,const char* message) {
    if(!value) throw std::runtime_error(message);
}
template<class F>
void rejects(F action) {
    try {action();}
    catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("Invalid parameters were accepted");
}

// A closed, consistently oriented manifold traverses every undirected edge twice.
double volume(const Mesh& mesh) {
    std::map<std::pair<uint32_t,uint32_t>,int> incidence;
    double signedVolume=0;
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        auto face=mesh.indices.data()+i;
        for(unsigned j=0;j<3;j++) {
            auto a=face[j],b=face[(j+1)%3];
            expect(a!=b,"Duplicate vertices in face");
            incidence[{std::min(a,b),std::max(a,b)}]+=(a>b?1:-1);
        }
        auto p=[&](unsigned k){return mesh.vertices[face[k]].position;};
        signedVolume+=glm::dot(p(0),glm::cross(p(1),p(2)))/6.0;
    }
    for(auto& edge:incidence) expect(!edge.second,"Missing or flipped face");
    return signedVolume;
}
void sculpture() {
    Sculpture model;
    rejects([&]{model.ball(vec3(0),-1);});
    rejects([&]{model.stroke({});});
    rejects([&]{model.build(0.1f);});
    model.ball(vec3(0.2f,-0.31f,1.6f),1);
    rejects([&]{model.build(0);});
    auto sphere=model.build(0.071f);
    double measured=volume(sphere);
    expect(std::abs(measured-4*glm::pi<double>()/3)<0.035,"Wrong enclosed volume");
    for(auto& v:sphere.vertices) {
        auto radius=v.position-vec3(0.2f,-0.31f,1.6f);
        expect(std::abs(1.f-glm::length(radius))<0.007f,"Sphere shape");
        expect(glm::dot(v.normal,radius)>0.98f,"Incorrect gradient orientation");
    }
    std::array<vec4,3> branch{{{0,0,0,0.37f},{0.6f,0.61f,0.88f,0.21f},{1,1,1.2f,0.14f}}};
    model.stroke(branch,{1,0,0});
    model.ball({0.6f,0.5f,0.65f},0.2f);
    size_t touched=0;
    auto tree=model.build(0.045f,[&](Vertex& v,const Sculpture::Brush& brush) {
        if(brush.stroke==1) {
            expect(brush.radius>0.139f && brush.radius<0.371f,"Invalid interpolated radius");
            expect(v.color.x==1 && v.color.y==0,"Wrong tint");
            touched++;
        }
    });
    expect(touched>200 && volume(tree)>measured,"Merged brush missing");
    // A radius change larger than the stroke length reduces to the larger ball.
    Sculpture growing;
    growing.stroke(std::array<vec4,2>{{{0,0,0,0.01f},{0,0.12f,0,1.f}}});
    expect(std::abs(volume(growing.build(0.073f))-measured)<0.01,"Collapsed cone");
}

void geodesy() {
    Geometry g;
    rejects([&]{g.icosphere(mat4(1),vec3(1),9);});
    rejects([&]{g.icosphere(place(vec3(1),{1,0,1}),vec3(1),1);});
    g.icosphere(place({0,0,1},{-1,1,2}),vec3(1),4);
    auto sphere=g.finish();
    expect(sphere.vertices.size()==2562 && sphere.indices.size()==15360,"Unwelded icosphere");
    expect(std::abs(volume(sphere)-8*glm::pi<double>()/3)<0.034,"Invalid winding or shape");
    for(auto& v:sphere.vertices) {
        auto radius=v.position-vec3(0,0,1);
        expect(glm::dot(v.normal,radius)>0.9999f,"Inverted geodesic normals");
    }
    Noise a(39),b(37);
    vec3 p{1.32f,4.1f,-5};
    expect(a.volume(vec3(-3,0,8))==0 && a.fbm(p)!=b.fbm(p),"Invalid 3D noise field");
    expect(std::abs(a.volume(p)-a.volume(p+vec3(0,0,0.0001f)))<0.0005f,"Discontinuity");
}
void distribution() {
    Geometry g;
    g.vertex({{0,0,0},{0,1,0},{0,0},vec4(1,0,0,1)});
    g.vertex({{0,0,1},{0,1,0},{0,1},vec4(0,1,0,1)});
    g.vertex({{2,0,0},{0,1,0},{1,0},vec4(0,0,1,1)});
    g.triangle(0,1,2);
    auto plane=g.finish();
    mat4 transform=place({1,2,3},{-1,3,2});
    unsigned hits=0;
    vec3 centre(0);
    auto sample=[&](const SurfaceSample& p) {
        ++hits;
        centre+=p.barycentric;
        expect(p.normal==vec3(0,1,0) && p.triangle==0,"Wrong transformed face");
        expect(glm::length(vec3(p.color)-p.barycentric)<0.00001f,"Incorrect colour interpolation");
        auto expected=vec3(1-2*p.uv.x,2,3+2*p.uv.y);
        expect(glm::length(expected-p.point)<0.00001f,"Invalid surface position");
    };
    scatterSurface(plane,transform,2000,1,sample);
    expect(hits==4000,"Sample count did not track world area");
    expect(glm::length(centre/float(hits)-vec3(1.f/3))<0.03f,"Biased surface sampling");
    rejects([&]{scatterSurface(plane,transform,-1,1,sample);});
    rejects([&]{scatterSurface(plane,mat4(0),2000,1,sample);});
}
void intersections() {
    Scene scene;
    Geometry g;
    g.box(vec3(0),vec3(2),vec3(1));
    Model block{scene.mesh(g.finish()),scene.material(Material{})};
    std::vector<Instance> cubes;
    for(int i=0;i<21;i++)
        cubes.push_back({place({float(i)*7,0,0},{1,2,0.5f},0.19f*i),block});
    cubes.push_back({place({0,3,0},{-1,0.5f,1}),block});
    TriangleIndex index(scene,cubes);
    rejects([&]{index.raycast({},vec3(0),10);});
    rejects([&]{index.raycast({},vec3(1),-1);});
    auto down=vec3(0,-9.81f,0);
    expect(!index.blocked({0,5,0},down,1.49f),"Range ignored");
    auto hit=index.raycast({0,5,0},down,1.5f);
    expect(hit && hit->instance==21 && hit->point.y==3.5f,"Missed shared edge");
    expect(hit->normal.y>0.999f,"Mirrored triangle normal");
    auto b=hit->barycentric;
    expect(std::abs(b.x+b.y+b.z-1.f)<0.00001f,"Incorrect barycentric coordinates");
    for(int i=1;i<21;i++) {
        vec3 p(7.f*i,10,0);
        hit=index.raycast(p,down,100);
        expect(hit && int(hit->instance)==i && std::abs(hit->distance-8)<0.0001f,"Instance transform");
        expect(!index.blocked(p+vec3(3,0,0),down,100),"Hit despite clearance");
    }
    cubes.back().world=mat4(0.f);
    rejects([&]{TriangleIndex invalid(scene,cubes);});
    TriangleIndex empty(scene,{});
    expect(!empty.raycast(vec3(0),down,1),"Empty index returned a hit");
}
void profiles() {
    Geometry g;
    rejects([&]{g.roundedBox(mat4(1),vec3(1),0);});
    g.roundedBox(place(vec3(2,4,-2),vec3(2,1,1)),vec3(1),0.073f,3);
    auto cube=g.finish();
    expect(glm::length(cube.bounds.extent()-vec3(1,0.5f,0.5f))<1.e-5f,"Changed fillet bounds");
    for(auto& v:cube.vertices)
        expect(glm::dot(v.normal,v.position-cube.bounds.center())>0.47f,"Wrong fillet normal");
    std::array<vec2,4> section{{{-1,-1},{1,-1},{1,1},{-1,1}}};
    std::array<vec3,4> path{{{0,0,0},{0,0.1f,2},{0,0.1f,4},{0,0,6}}};
    rejects([&]{g.sweep({},section,vec3(0,1,0),vec3(1));});
    g.sweep(path,section,vec3(0,1,0),vec3(1));
    auto rail=g.finish();
    expect(rail.indices.size()==(4*3*2+8)*3,"Wrong sweep index count");
    for(size_t i=0;i<4;i++) {
        auto& a=rail.vertices[5*i];
        auto& b=rail.vertices[5*i+4];
        expect(glm::length(a.position-b.position)<1e-6f && a.uv.x==0 && b.uv.x==1,"Open sweep seam");
    }
}
}
int main() try {
    sculpture();
    geodesy();
    distribution();
    intersections();
    profiles();
    std::cout<<"Procedural surface tests passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
