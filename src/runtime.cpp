#include <runeal/runtime.hpp>
#if RUNEAL_WINDOW
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace runeal {

bool Input::down(Key key) const {return current.at(size_t(key));}
bool Input::pressed(Key key) const {return down(key) && !previous.at(size_t(key));}
bool Input::released(Key key) const {return !down(key) && previous.at(size_t(key));}
bool Window::supported() {return RUNEAL_WINDOW!=0;}

#if RUNEAL_WINDOW
namespace {
unsigned openWindows=0;
constexpr int keyCodes[]={
    GLFW_KEY_W,GLFW_KEY_A,GLFW_KEY_S,GLFW_KEY_D,GLFW_KEY_Q,GLFW_KEY_E,GLFW_KEY_R,GLFW_KEY_F,
    GLFW_KEY_G,GLFW_KEY_P,GLFW_KEY_T,GLFW_KEY_C,GLFW_KEY_M,GLFW_KEY_SPACE,GLFW_KEY_LEFT_SHIFT,
    GLFW_KEY_LEFT_CONTROL,GLFW_KEY_ESCAPE,GLFW_KEY_TAB,GLFW_KEY_LEFT,GLFW_KEY_RIGHT,
    GLFW_KEY_UP,GLFW_KEY_DOWN,GLFW_KEY_1,GLFW_KEY_2,GLFW_KEY_3,GLFW_KEY_4,GLFW_KEY_5,GLFW_KEY_6,
    GLFW_KEY_ENTER,GLFW_KEY_F11,GLFW_KEY_F3
};
static_assert(std::size(keyCodes)==size_t(Key::MouseLeft));
void error(const char* context) {
    const char* reason=nullptr;
    glfwGetError(&reason);
    throw std::runtime_error(std::string(context)+(reason?reason:"unknown GLFW error"));
}
}
Window::Window(Size size,std::string_view title) {
    if(!size.width || !size.height) throw std::invalid_argument("Window size must be positive");
    if(!openWindows && !glfwInit()) error("GLFW initialization failed. Use an offscreen render without a display. ");
    glfwWindowHint(GLFW_CLIENT_API,GLFW_NO_API);
    handle=glfwCreateWindow(int(size.width),int(size.height),std::string(title).c_str(),nullptr,nullptr);
    if(!handle) {
        if(!openWindows) glfwTerminate();
        error("Cannot create window: ");
    }
    ++openWindows;
    glfwSetWindowUserPointer(handle,this);
    glfwSetScrollCallback(handle,[](GLFWwindow* w,double,double dy){
        static_cast<Window*>(glfwGetWindowUserPointer(w))->pendingScroll+=float(dy);
    });
}
Window::~Window() {
    glfwDestroyWindow(handle);
    if(--openWindows==0) glfwTerminate();
}
void Window::poll() {
    glfwPollEvents();
    state.previous=state.current;
    for(size_t i=0;i<std::size(keyCodes);++i) state.current[i]=glfwGetKey(handle,keyCodes[i])==GLFW_PRESS;
    state.current[size_t(Key::MouseLeft)]=glfwGetMouseButton(handle,GLFW_MOUSE_BUTTON_LEFT)==GLFW_PRESS;
    state.current[size_t(Key::MouseRight)]=glfwGetMouseButton(handle,GLFW_MOUSE_BUTTON_RIGHT)==GLFW_PRESS;
    double x,y;
    glfwGetCursorPos(handle,&x,&y);
    vec2 p(x,y);
    state.motion=firstMotion ? vec2(0) : p-state.pointer;
    state.pointer=p;
    firstMotion=false;
    state.scroll=std::exchange(pendingScroll,0.f);
}
void Window::wait() {glfwWaitEventsTimeout(0.1);}
bool Window::closed() const {return glfwWindowShouldClose(handle);}
void Window::close() {glfwSetWindowShouldClose(handle,GLFW_TRUE);}
void Window::captureMouse(bool capture) {
    glfwSetInputMode(handle,GLFW_CURSOR,capture?GLFW_CURSOR_DISABLED:GLFW_CURSOR_NORMAL);
    firstMotion=true;
}
void Window::title(std::string_view title) {glfwSetWindowTitle(handle,std::string(title).c_str());}
Size Window::framebufferSize() const {
    int w,h; glfwGetFramebufferSize(handle,&w,&h);
    return {uint32_t(w),uint32_t(h)};
}
void Window::resize(Size size) {
    if(!size.width || !size.height) throw std::invalid_argument("Window size must be positive");
    glfwSetWindowSize(handle,int(size.width),int(size.height));
}
bool Window::fullscreen() const {return glfwGetWindowMonitor(handle)!=nullptr;}
void Window::fullscreen(bool enabled) {
    if(enabled==fullscreen()) return;
    auto& [x,y,w,h]=windowedRect;
    if(enabled) {
        glfwGetWindowPos(handle,&x,&y);
        glfwGetWindowSize(handle,&w,&h);
        int count=0;
        auto monitors=glfwGetMonitors(&count);
        GLFWmonitor* target=nullptr;
        int area=-1;
        for(int i=0;i<count;i++) {
            const auto* mode=glfwGetVideoMode(monitors[i]);
            if(!mode) continue;
            int u,v;
            glfwGetMonitorPos(monitors[i],&u,&v);
            int dx=std::max(0,std::min(x+w,u+mode->width)-std::max(x,u));
            int dy=std::max(0,std::min(y+h,v+mode->height)-std::max(y,v));
            if(dx*dy>area) {target=monitors[i];area=dx*dy;}
        }
        const auto* mode=target?glfwGetVideoMode(target):nullptr;
        if(!mode) return;
        glfwSetWindowMonitor(handle,target,0,0,mode->width,mode->height,mode->refreshRate);
    } else glfwSetWindowMonitor(handle,nullptr,x,y,w,h,GLFW_DONT_CARE);
    firstMotion=true;
}
#else
Window::Window(Size,std::string_view) {throw std::runtime_error("Configure with -DRUNEAL_WINDOW=ON for windowed rendering");}
Window::~Window()=default;
void Window::poll() {}
void Window::wait() {}
bool Window::closed() const {return true;}
void Window::close() {}
void Window::captureMouse(bool) {}
void Window::title(std::string_view) {}
Size Window::framebufferSize() const {return {0,0};}
void Window::resize(Size) {}
bool Window::fullscreen() const {return false;}
void Window::fullscreen(bool) {}
#endif

Clock::Clock(double tickRate,unsigned maxSteps):interval(1.0/tickRate),limit(maxSteps) {
    if(!std::isfinite(tickRate) || tickRate<=0 || !limit) throw std::invalid_argument("Invalid tick rate");
}
void Clock::advance(double elapsed,const std::function<void(double)>& step) {
    if(!std::isfinite(elapsed) || elapsed<0) throw std::invalid_argument("Invalid elapsed time");
    remainder+=std::min(elapsed,interval*limit);
    unsigned i=0;
    while(remainder>=interval*(1.0-1e-12) && i<limit) {
        step(interval);
        remainder=std::max(0.0,remainder-interval);
        ++count; ++i;
    }
}
void FlyCamera::update(Camera& camera,const Input& keys,float dt,bool look) const {
    vec3 dir=camera.direction();
    float yaw=std::atan2(dir.x,-dir.z);
    float pitch=std::asin(std::clamp(dir.y,-1.f,1.f));
    vec2 mouse=look?keys.motion:vec2(0);
    auto axis=[&](Key pos,Key neg) { return float(keys.down(pos))-float(keys.down(neg)); };
    yaw+=mouse.x*sensitivity+axis(Key::Right,Key::Left)*dt*1.6f;
    pitch=std::clamp(pitch-mouse.y*sensitivity+axis(Key::Up,Key::Down)*dt*1.6f,-1.54f,1.54f);
    dir={std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
    vec3 right(std::cos(yaw),0,std::sin(yaw));
    vec3 walk=dir*axis(Key::W,Key::S)+right*axis(Key::D,Key::A)+vec3(0,1,0)*axis(Key::E,Key::Q);
    camera.position+=walk/std::max(1.f,glm::length(walk))*speed*dt*(keys.down(Key::Shift)?4.f:1.f);
    camera.target=camera.position+dir;
    camera.verticalFov=std::clamp(camera.verticalFov-keys.scroll*2.f,16.f,100.f);
}
void Loop::run(Window& window,Renderer& renderer,Scene& scene) {
    using Timer=std::chrono::steady_clock;
    auto previous=Timer::now();
    Clock timer(tickRate);
    while(!window.closed()) {
        window.poll();
        auto now=Timer::now();
        double elapsed=std::chrono::duration<double>(now-previous).count();
        previous=now;
        auto extent=window.framebufferSize();
        if(!extent.width || !extent.height) {window.wait(); continue;}
        if(input) input(window.input(),std::min(elapsed,0.15));
        if(window.closed()) break;
        timer.advance(elapsed,[&](double dt){
            scene.time+=dt;
            if(fixed) fixed(dt);
        });
        if(frame) frame(timer.alpha());
        Image image;
        if(renderer.render(scene,screenshot.empty()?nullptr:&image,overlay)) {
            if(!screenshot.empty()) {image.write(screenshot); screenshot.clear();}
            if(presented) presented(renderer.stats());
        }
    }
    renderer.wait();
}
} // namespace runeal
