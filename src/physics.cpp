#include <runeal/physics.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace runeal {
namespace {
constexpr float eps=1e-6f;
vec2 horizontal(vec3 p) { return {p.x,p.z}; }
vec3 upright(vec2 p,float y=0) { return {p.x,y,p.y}; }
vec2 yaw(vec2 q,float angle) {
    float c=std::cos(angle),s=std::sin(angle);
    return {q.x*c+q.y*s,q.y*c-q.x*s};
}
vec3 unrotate(vec3 d,float angle) { return upright(yaw(horizontal(d),-angle),d.y); }
vec2 penetration(vec2 q,vec2 half,float radius) {
    vec2 local=q-glm::clamp(q,-half,half);
    float d2=glm::dot(local,local);
    if(d2>=radius*radius) return {};
    if(d2>eps*eps) return local*(radius/std::sqrt(d2)-1);
    vec2 gap=half-glm::abs(q)+radius;
    return gap.x<gap.y ? vec2(std::copysign(gap.x,q.x),0) : vec2(0,std::copysign(gap.y,q.y));
}

bool intersectBox(vec3 origin,vec3 dir,vec3 lo,vec3 hi,float& near,vec3& normal,float far) {
    near=0;
    normal=-dir;
    for(int axis=0;axis<3;++axis) {
        if(std::abs(dir[axis])<eps) {
            if(origin[axis]<lo[axis] || origin[axis]>hi[axis]) return false;
            continue;
        }
        float a=(lo[axis]-origin[axis])/dir[axis],b=(hi[axis]-origin[axis])/dir[axis];
        if(a>b) std::swap(a,b);
        if(a>near) {
            near=a;
            normal=vec3(0);
            normal[axis]=dir[axis]<0?1.f:-1.f;
        }
        far=std::min(b,far);
        if(near>far) return false;
    }
    return true;
}
vec3 unitRay(vec3 dir,float distance) {
    float len=glm::length(dir);
    if(!(len>eps) || !std::isfinite(len) || !(distance>=0) || !std::isfinite(distance))
        throw std::invalid_argument("Invalid ray");
    return dir/len;
}
vec3 groundNormal(const CollisionWorld::Ground& ground,vec2 p) {
    vec2 dx(0.02f,0),dz(0,0.02f);
    return glm::normalize(vec3(ground(p-dx)-ground(p+dx),0.04f,ground(p-dz)-ground(p+dz)));
}
}

void CollisionWorld::move(Character& b,vec2 desired,bool jump,float dt,uint32_t mask) const {
    if(!(dt>0 && dt<=0.25f && b.radius>0 && b.height>0 && b.stepHeight>=0 && b.maxSlope>=0 && b.maxSlope<90))
        throw std::invalid_argument("Invalid character configuration or time step");
    bool terrain=ground && (mask&1);
    if(jump && b.grounded) { b.velocity.y=b.jumpSpeed; b.grounded=false; }
    vec3 previous=b.feet;
    float speed=glm::length(desired)+std::abs(b.velocity.y)+b.gravity*dt;
    float count=std::ceil(speed*dt/(b.radius*0.4f));
    if(!(count<=256)) throw std::invalid_argument("Character moved too far in a single tick");
    int steps=std::max(1,int(count));
    float delta=dt/steps;
    float slope=std::tan(glm::radians(b.maxSlope));
    for(int i=0;i<steps;++i) {
        vec2 q=horizontal(b.feet),change=desired*delta;
        vec2 next=q+change;
        if(terrain && b.grounded) {
            float rise=ground(next)-ground(q);
            if(rise>slope*glm::length(change)+eps) {
                vec2 normal=horizontal(groundNormal(ground,next));
                float len=glm::length(normal);
                if(len>eps) {
                    normal/=len;
                    change-=normal*std::min(0.f,glm::dot(change,normal));
                    next=q+change;
                }
                if(ground(next)-ground(q)>slope*glm::length(change)+eps) next=q;
            }
        }
        float y=b.feet.y;
        // Resolve the horizontal circle against each box in box-local space.
        for(int iteration=0;iteration<3;iteration++) {
            bool moved=false;
            for(auto& box:boxes) {
                float top=box.center.y+box.halfSize.y;
                if(!(mask&box.layer) || box.center.y-box.halfSize.y>=y+b.height-eps || top<=y+eps) continue;
                vec2 local=yaw(next-horizontal(box.center),-box.heading);
                vec2 correction=penetration(local,horizontal(box.halfSize),b.radius);
                if(glm::dot(correction,correction)<eps*eps) continue;
                if(b.grounded && top-y<=b.stepHeight) { y=top; continue; }
                next+=yaw(correction,box.heading);
                moved=true;
            }
            if(!moved) break;
        }

        b.velocity.y-=b.gravity*delta;
        float landing=terrain?ground(next):-std::numeric_limits<float>::infinity();
        float target=y+b.velocity.y*delta;
        for(auto& box:boxes) {
            if(!(mask&box.layer)) continue;
            vec2 local=yaw(next-horizontal(box.center),-box.heading);
            vec2 gap=local-glm::clamp(local,-horizontal(box.halfSize),horizontal(box.halfSize));
            if(glm::dot(gap,gap)>=b.radius*b.radius) continue;
            float top=box.center.y+box.halfSize.y, underside=box.center.y-box.halfSize.y;
            if(top<=y+eps) landing=std::max(landing,top);
            if(y+b.height<=underside+eps && target+b.height>underside && b.velocity.y>0) {
                target=underside-b.height;
                b.velocity.y=0;
            }
        }
        float snap=b.grounded?std::min(b.stepHeight,glm::length(change)*slope+0.012f):0.f;
        b.grounded=target<=landing+snap && b.velocity.y<=0;
        if(b.grounded) {target=landing; b.velocity.y=0;}
        b.feet=upright(next,target);
    }
    b.velocity.x=(b.feet.x-previous.x)/dt;
    b.velocity.z=(b.feet.z-previous.z)/dt;
}
bool CollisionWorld::overlaps(vec3 p,float radius,uint32_t mask) const {
    if(!(radius>=0)) throw std::invalid_argument("Invalid radius");
    if(ground && (mask&1) && p.y-radius<=ground(horizontal(p))) return true;
    for(auto& box:boxes) {
        if(!(box.layer&mask)) continue;
        vec3 q=unrotate(p-box.center,box.heading);
        vec3 gap=q-glm::clamp(q,-box.halfSize,box.halfSize);
        if(glm::dot(gap,gap)<=radius*radius) return true;
    }
    return false;
}
std::optional<RayHit> CollisionWorld::raycast(vec3 origin,vec3 direction,float distance,uint32_t mask) const {
    vec3 dir=unitRay(direction,distance);
    std::optional<RayHit> hit;
    for(auto& box:boxes) {
        if(!(box.layer&mask)) continue;
        vec3 local=unrotate(origin-box.center,box.heading),normal;
        float t;
        if(intersectBox(local,unrotate(dir,box.heading),-box.halfSize,box.halfSize,t,normal,distance)) {
            hit=RayHit{origin+dir*t,unrotate(normal,-box.heading),t,box.owner,box.layer};
            distance=t;
        }
    }
    if(ground && (mask&1)) {
        auto above=[&](float t) {
            vec3 p=origin+dir*t;
            return p.y>ground(horizontal(p));
        };
        float step=std::max(0.09f,distance/16384.f);
        for(float a=0;;) {
            float b=std::min(a+step,distance);
            if(!above(a) || !above(b)) {
                for(int i=0;i<16;i++) {
                    float mid=(a+b)*0.5f;
                    if(above(mid)) a=mid; else b=mid;
                }
                vec3 p=origin+dir*b;
                hit=RayHit{p,groundNormal(ground,horizontal(p)),b,{},1};
                break;
            }
            if(b>=distance) break;
            a=b;
        }
    }
    return hit;
}

std::optional<Pick> pick(const Scene& scene,vec3 origin,vec3 direction,float distance) {
    std::optional<Pick> result;
    vec3 dir=unitRay(direction,distance);
    std::vector<Instance> instances;
    std::vector<PointLight> lights;
    std::vector<Entity> owners;
    scene.gather(instances,lights,&owners);
    for(size_t i=0;i<instances.size();++i) {
        auto& object=instances[i];
        const auto& mesh=scene.get(object.model.mesh);
        if(object.model.tint.a<=0) continue;
        mat4 transform=object.world;
        auto bounds=mesh.bounds.transformed(transform);
        std::vector<vec3> deformed;
        if(object.model.skin) {
            auto joints=scene.jointMatrices(object.model.skin);
            transform=mat4(1);
            bounds={};
            deformed=mesh.skinnedPositions(joints);
            for(auto p:deformed) bounds.expand(p);
        }
        float t; vec3 normal;
        if(!intersectBox(origin,dir,bounds.min,bounds.max,t,normal,distance)) continue;
        if(std::abs(glm::determinant(glm::mat3(transform)))<1e-12f) continue;
        mat4 inverse=glm::inverse(transform);
        // Keeping the local direction unnormalised preserves t in world metres.
        vec3 local=vec3(inverse*vec4(origin,1)),delta=glm::mat3(inverse)*dir;
        for(size_t j=0;j<mesh.indices.size();j+=3) {
            const auto& a=mesh.vertices[mesh.indices[j]];
            const auto& b=mesh.vertices[mesh.indices[j+1]];
            const auto& c=mesh.vertices[mesh.indices[j+2]];
            vec3 v0=deformed.empty()?a.position:deformed[mesh.indices[j]];
            vec3 e1=(deformed.empty()?b.position:deformed[mesh.indices[j+1]])-v0;
            vec3 e2=(deformed.empty()?c.position:deformed[mesh.indices[j+2]])-v0;
            vec3 p=glm::cross(delta,e2);
            float det=glm::dot(e1,p);
            if(std::abs(det)<1e-10f) continue;
            float inv=1.f/det;
            vec3 s=local-v0;
            float u=glm::dot(s,p)*inv;
            if(u<0 || u>1) continue;
            vec3 q=glm::cross(s,e1);
            float v=glm::dot(delta,q)*inv;
            if(v<0 || u+v>1) continue;
            float depth=glm::dot(e2,q)*inv;
            if(depth<0 || depth>distance) continue;
            distance=depth;
            vec3 n=glm::normalize(glm::transpose(glm::mat3(inverse))*glm::cross(e1,e2));
            if(glm::dot(n,dir)>0) n=-n;
            vec2 uv=a.uv+(b.uv-a.uv)*u+(c.uv-a.uv)*v;
            result=Pick{origin+dir*depth,n,uv,depth,owners[i],object.model.mesh,object.model.material};
        }
    }
    return result;
}
} // namespace runeal
