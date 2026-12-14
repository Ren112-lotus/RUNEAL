#pragma once

#include "scene.hpp"
#include <array>
#include <functional>

struct GLFWwindow;

namespace runeal {

struct Size {
    uint32_t width = 1280;
    uint32_t height = 720;
    bool operator==(const Size&) const = default;
};

enum class Key {
    W, A, S, D, Q, E, R, F, G, P, T, C, M, Space, Shift, Control, Escape, Tab,
    Left, Right, Up, Down, One, Two, Three, Four, Five, Six, Enter, F11, F3, MouseLeft, MouseRight,
    Count
};

class Input {
public:
    bool down(Key key) const;
    bool pressed(Key key) const;
    bool released(Key key) const;
    vec2 pointer{0};
    vec2 motion{0};
    float scroll = 0;
private:
    friend class Window;
    std::array<bool, size_t(Key::Count)> current{}, previous{};
};

class Window {
public:
    explicit Window(Size size = {}, std::string_view title = "Runeal");
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    void poll();
    void wait();
    bool closed() const;
    void close();
    void captureMouse(bool capture);
    void title(std::string_view title);
    void resize(Size size);
    void fullscreen(bool enabled);
    bool fullscreen() const;
    Size framebufferSize() const;
    const Input& input() const { return state; }
    GLFWwindow* native() const { return handle; }
    static bool supported();
private:
    GLFWwindow* handle{};
    Input state;
    bool firstMotion = true;
    float pendingScroll = 0;
    std::array<int,4> windowedRect{};
};

enum class Quality { Draft, Balanced, High, Ultra };

struct RendererConfig {
    Size size{}; // Offscreen extent. A window supplies its own pixel extent.
    Quality quality = Quality::High;
    bool validation = false;
    bool vsync = true;
    float renderScale = 1.0f;
    bool temporalAA = false;
    bool profiling = false;
};
struct RenderStats {
    Size size;
    uint32_t drawCalls = 0;
    uint32_t visible = 0;
    uint64_t triangles = 0;
    uint32_t lights = 0;
    // Indexed geometry only, in view / lake / inner / outer shadow order.
    std::array<uint64_t,4> passTriangles{};
};
struct FrameTimings {
    double prepareMs=0,recordMs=0;
    // GPU timestamps delimiting near/far shadows, reflection, main view,
    // water + AO, temporal AA, bloom, finish + HUD and output transfers.
    std::array<double,8> gpuMs{};
    bool hasGpuTimes=false;
    uint64_t triangles=0;
};

// A window passed here must outlive the renderer. Passing nullptr needs no display server.
class Canvas;
class Renderer {
public:
    explicit Renderer(RendererConfig config = {}, Window* window = nullptr);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    bool render(const Scene& scene, Image* capture = nullptr, const Canvas* overlay = nullptr);
    void resize(Size size);
    void wait();
    void resetHistory(); // use on cuts and teleports
    const RenderStats& stats() const;
    // Pop one completed sample without waiting. At most the last 256
    // results are retained. wait() also resolves frames still in flight.
    std::optional<FrameTimings> nextTiming();
    std::string_view deviceName() const;
    uint32_t validationErrors() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// Fixed simulation time step with bounded catch-up after a pause.
class Clock {
public:
    explicit Clock(double tickRate = 60, unsigned maxSteps = 8);
    void advance(double elapsed, const std::function<void(double dt)>& step);
    float alpha() const {return float(remainder / interval);}
    uint64_t ticks() const {return count;}
private:
    double interval, remainder = 0;
    unsigned limit;
    uint64_t count = 0;
};

class FlyCamera {
public:
    float speed = 6;
    float sensitivity = 0.0025f;
    void update(Camera& camera, const Input& input, float dt, bool look = true) const;
};

// frame() runs once per display frame. fixed() can run zero or more times per frame.
struct Loop {
    double tickRate = 60;
    std::function<void(const Input&,double dt)> input;
    std::function<void(double dt)> fixed;
    std::function<void(float interpolation)> frame;
    std::function<void(const RenderStats&)> presented;
    const Canvas* overlay=nullptr;
    std::filesystem::path screenshot;
    void run(Window& window,Renderer& renderer,Scene& scene);
};

} // namespace runeal
