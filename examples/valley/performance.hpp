#pragma once
#include <runeal/runtime.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>

namespace valley {
using namespace runeal;

struct Performance {
    double prepare=0,record=0,triangles=0;
    std::array<double,8> stages{};
    std::vector<double> gpu;
    unsigned samples=0;
    void gather(Renderer& renderer) {
        while(auto result=renderer.nextTiming()) {
            samples++;
            prepare+=result->prepareMs;
            record+=result->recordMs;
            triangles+=double(result->triangles);
            if(result->hasGpuTimes) {
                for(size_t i=0;i<stages.size();++i) stages[i]+=result->gpuMs[i];
                gpu.push_back(std::accumulate(result->gpuMs.begin(),result->gpuMs.end(),0.0));
            }
        }
    }
    double averageGpuMs() const {
        return gpu.empty()?0:std::accumulate(stages.begin(),stages.end(),0.0)/double(gpu.size());
    }
    void print(double seconds,bool benchmark) {
        if(!samples) return;
        std::cout<<std::fixed<<std::setprecision(3);
        if(benchmark && seconds>0)
            std::cout<<"Offscreen   "<<samples<<" frames / "<<seconds<<" s, "
                     <<samples/seconds<<" FPS, "<<1000*seconds/samples<<" ms/frame\n";
        std::cout<<"CPU mean    "<<prepare/samples<<" ms visibility and instance upload, "
                 <<record/samples<<" ms command recording\n"
                 <<"Geometry    "<<triangles/(1e6*samples)<<" M triangles/frame (all passes)\n";
        if(gpu.empty()) {
            std::cout<<"GPU timestamps unavailable on this queue.\n";
            return;
        }
        std::sort(gpu.begin(),gpu.end());
        auto percentile=[&](double fraction){return gpu[size_t(std::ceil(fraction*gpu.size()))-1];};
        std::cout<<"GPU total   "<<averageGpuMs()<<" ms mean, "<<percentile(0.5)
                 <<" ms median, "<<percentile(0.95)<<" ms p95, "<<percentile(0.99)<<" ms p99\n";
        constexpr const char* names[]={"Near shadow","Far shadow","Lake reflection","Main view",
            "Water, AO and light shafts","Temporal AA","Bloom","Finish and output"};
        for(size_t i=0;i<stages.size();i++)
            std::cout<<"  "<<std::setw(9)<<stages[i]/double(gpu.size())<<" ms  "<<names[i]<<'\n';
    }
};

// Measure presented frames from the second present onwards. GPU time is
// measured separately, so that a vsync cap is not mistaken for GPU work.
struct LiveCounter {
    using Timer=std::chrono::steady_clock;
    bool enabled=false;
    std::string label;
    Performance performance;
    Timer::time_point start{};
    int frames=0;
    void update(Renderer& renderer) {
        performance.gather(renderer);
        auto now=Timer::now();
        if(start==Timer::time_point{}) {
            start=now;
            return;
        }
        ++frames;
        double seconds=std::chrono::duration<double>(now-start).count();
        if(seconds<0.5) return;
        std::ostringstream line;
        double rate=frames/seconds;
        line<<std::fixed<<std::setprecision(rate<1?3:1)<<rate<<" FPS";
        if(!performance.gpu.empty()) {
            double ms=performance.averageGpuMs();
            line<<"    GPU ";
            if(ms>=1000) line<<std::setprecision(2)<<ms/1000.0<<" s";
            else line<<std::setprecision(1)<<ms<<" ms";
        }
        line<<std::setprecision(1);
        line<<"    "<<double(renderer.stats().triangles)/1.e6<<" M tris";
        label=line.str();
        frames=0;
        performance={};
        start=now;
    }
};

} // namespace valley
