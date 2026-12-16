// CPU regression for Slang's generated QualityGather and QualityFilter kernels.
// Generate both with -target cpp, using the same definitions as the GPU build.
#include "slang-cpp-prelude.h"
namespace filter {
#include "quality-filter.cpp"
}
namespace gather {
#include "quality-gather.cpp"
}
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace {
using namespace filter;
using V = Vector<float,3>;
constexpr unsigned w=17, h=17, n=w*h, count=((w+1)/2)*((h+1)/2), centre=8*w+8;
constexpr float epsilon=2e-5f;
void require(bool ok,const char* why) {
    if (!ok) throw std::runtime_error(why);
}
bool equal(V a,V b) {
    return std::abs(a.x-b.x)<epsilon && std::abs(a.y-b.y)<epsilon && std::abs(a.z-b.z)<epsilon;
}
struct Fixture {
    QualitySurface_0 surface[n]{};
    Radiance_0 sources[n]{};
    Statistics_0 stats[n]{};
    History_0 history[n]{};
    Pixel_0 base[n]{}, output[n]{};
    ScreenLight_0 light[count]{};
    Fixture() {
        for(unsigned i=0;i<n;++i){
            float x=(int(i%w)-8)*.02f, y=(int(i/w)-8)*.02f;
            auto& a=surface[i];
            a.g_0.position_0=V(x,y,-1);
            a.g_0.normal_0=a.g_0.view_0=V(0,0,1);
            a.g_0.depth_0=1;
            a.kd_0=a.f0_0=V(1,1,1);
            stats[i].diffuse_1=sources[i].diffuse_0=V(.5f,.5f,.5f);
            history[i].lighting_0.diffuse_0=V(.25f,.25f,.25f);
            history[i].lighting_0.specular_0=sources[i].specular_0=V(.1f,.1f,.1f);
        }
    }
    void wall(float z,V color){
        for(unsigned i=0;i<n;++i)if(i%w>8){
            auto& a=surface[i];
            a.g_0.position_0.z=z;
            a.g_0.depth_0=-z;
            a.g_0.normal_0=V(-1,0,0);
            a.instance_0=1;
            stats[i].diffuse_1=sources[i].diffuse_0=color;
        }
    }
    V run(unsigned mask,bool temporal){
        QualityParams_0 q{};
        q.width_0=w; q.height_0=h; q.screen_0=mask; q.guided_0=1;
        q.radius_0=.45f; q.pixelSpread_0=.02f; q.reconstruct_0=temporal;
        gather::QualityParams_0 gq{};
        gather::QualitySurface_0 gs[n]{};
        gather::Radiance_0 gr[n]{};
        gather::ScreenLight_0 gl[count]{};
        static_assert(sizeof(gs)==sizeof(surface) && sizeof(gr)==sizeof(sources));
        static_assert(sizeof(gl)==sizeof(light) && sizeof(gq)==sizeof(q) && sizeof(q)==120);
        std::memcpy(&gq,&q,sizeof(q));
        std::memcpy(gs,surface,sizeof(gs));
        std::memcpy(gr,sources,sizeof(gr));
        ComputeVaryingInput dispatch{};
        dispatch.endGroupID=Vector<uint32_t,3>((count+127)/128,1,1);
        gather::GlobalParams_0 g{&gq,{gs,n},{gr,n},{gl,count}};
        if(mask)gather::QualityGather(&dispatch,nullptr,&g);
        std::memcpy(light,gl,sizeof(light));
        GlobalParams_0 f{&q,{surface,n},{history,n},{stats,n},{sources,n},{base,n},{light,count},{output,n}};
        dispatch.endGroupID=Vector<uint32_t,3>((n+127)/128,1,1);
        if(mask || temporal)QualityFilter(&dispatch,nullptr,&f);
        for(unsigned i=0;i<count;++i){
            const auto& l=light[i];
            require(l.coverage_0>=0 && l.coverage_0<=l.occlusion_0+epsilon &&
                    l.occlusion_0<=1+epsilon,"Unbounded horizon");
        }
        for(unsigned i=0;i<n;++i)if(mask){
            V c=output[i].litHDR_0;
            require(std::isfinite(c.x+c.y+c.z) && c.x>=0 && c.y>=0 && c.z>=0,"Nonfinite or negative pixel");
        }
        V raw=sources[centre].diffuse_0+sources[centre].specular_0;
        if(temporal)require(equal(base[centre].litHDR_0,raw),"Baseline modified");
        return mask ? output[centre].litHDR_0 : raw;
    }
};
}

int main() try {
    for (bool temporal : {false,true}) {
        Fixture f;
        V ref=f.run(0,temporal);
        for(unsigned m:{1u,2u,3u})require(equal(f.run(m,temporal),ref),"Self-shadow on a flat receiver");
        f.wall(-.94f,V(1,.1f,.05f));
        V ao=f.run(1,temporal), gi=f.run(2,temporal), both=f.run(3,temporal);
        require(ao.x<ref.x && ao.x>=.35f && equal(ao,V(ao.x,ao.x,ao.x)),"Contact shadow");
        require(gi.x>ref.x && gi.z<ref.z && gi.x>gi.y,"Red diffuse bounce");
        require(both.z<gi.z && both.x>ao.x && both.z>=.35f,"Combined budget");
        require(equal(f.run(0,temporal),ref) && equal(f.run(3,temporal),both),"Feedback or toggle drift");
        std::printf("Temporal %d | baseline %.5f | GTAO %.5f | SSGI %.5f %.5f %.5f | both %.5f %.5f %.5f\n",
                    int(temporal),ref.x,ao.x,gi.x,gi.y,gi.z,both.x,both.y,both.z);
        f.wall(-.94f,V(.25f,.25f,.25f));
        require(equal(f.run(2,temporal),ref),"Double-counted uniform incoming light");
        f.history[centre].lighting_0.diffuse_0=V(.5f,.5f,.5f);
        require(equal(f.run(1,temporal),ref),"GTAO darkened direct light");
        f.history[centre].lighting_0.diffuse_0=V(.25f,.25f,.25f);
        f.surface[centre].transmission_0=1;
        require(equal(f.run(3,temporal),ref),"Glass receiver");
        f.surface[centre].transmission_0=0;
        f.surface[centre].g_0.metallic_0=1;
        require(equal(f.run(3,temporal),ref),"Metal receiver");
        f.surface[centre].g_0.metallic_0=0;
        for(unsigned i=0;i<n;++i)if(i%w>8)f.surface[i].g_0.emissive_0=V(100,100,100);
        require(equal(f.run(3,temporal),ref),"Primary emission counted again");
        f.wall(-.25f,V(4,4,0));
        for(unsigned i=0;i<n;++i)f.surface[i].g_0.emissive_0=V(0,0,0);
        require(equal(f.run(3,temporal),ref),"Out of radius");
    }
    std::puts("OK independent switches, odd size, contacts, color, bounded energy and exclusions");
} catch(const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
