// CPU test using Slang's C++ output for the actual QualityFilter kernel.
// Compile with the generated quality-filter.cpp on the include path.
#include "quality-filter.cpp"
#include <cmath>
#include <cstdio>

int main() {
    using V = Vector<float,3>;
    constexpr unsigned width = 17, height = 11, n = width*height;
    QualityParams_0 q{};
    q.width_0 = width;
    q.height_0 = height;
    q.reconstruct_0 = 1;
    QualitySurface_0 surface[n]{};
    History_0 history[n]{};
    Statistics_0 stats[n]{};
    Radiance_0 resolved[n]{};
    Pixel_0 result[n]{};
    GlobalParams_0 inputs{&q, {surface,n}, {history,n}, {stats,n}, {resolved,n}, {result,n}};
    for (unsigned i=0; i<n; ++i) {
        auto& a = surface[i];
        unsigned x=i%width, y=i/width;
        a.g_0.normal_0 = a.g_0.view_0 = history[i].normal_1 = V(0,0,1);
        a.g_0.position_0 = history[i].position_1 = V(float(x)/height,float(y)/height,0);
        a.g_0.depth_0 = history[i].depth_1 = 1.f;
        a.instance_0 = history[i].instance_1 = unsigned(x>=8);
        a.kd_0 = V(1,1,1);
        a.f0_0 = V(.5f,.5f,.5f);
        float noise = (x+y)%2 ? .08f : -.08f;
        float d = x<8 ? 1.f+noise : 1.16f;
        stats[i].diffuse_1 = V(d,d,d);
        stats[i].variance_0 = 0x24002400u; // two FP16 values of 1/64
        history[i].lighting_0.specular_0 = V(0,0,x<8 ? 1.f+noise : 1.16f);
        resolved[i].transmitted_0 = V(0,(x==11 ? .6f : 0.f),0);
    }
    auto run = [&] {
        ComputeVaryingInput dispatch{};
        dispatch.endGroupID = Vector<uint32_t,3>((n+127)/128,1,1);
        QualityFilter(&dispatch,nullptr,&inputs);
    };
    run();
    float before=0, after=0, specError=0, edge=0, through=0;
    for (unsigned i=0; i<n; ++i) {
        unsigned x=i%width;
        V v=result[i].litHDR_0;
        if (!std::isfinite(v.x+v.y+v.z)) return 1;
        if (x<8) {
            before+=std::abs(stats[i].diffuse_1.x-1);
            after+=std::abs(v.x-1);
            specError+=std::abs(2*(v.z-v.x)-1);
        } else {
            edge=std::max(edge,std::abs(v.x-1.16f));
        }
        through=std::max(through,std::abs(v.y-v.x-(x==11 ? .6f : 0.f)));
    }
    for (auto& s : stats) s.variance_0=0;
    run();
    float unchanged=0;
    for (unsigned i=0;i<n;++i)
        unchanged=std::max(unchanged,std::abs(result[i].litHDR_0.x-stats[i].diffuse_1.x));
    std::printf("CPU QualityFilter 17x11, synthetic checkerboard\n");
    std::printf("MAE diffuse %.6f -> %.6f, specular %.6f -> %.6f\n",before/88,after/88,before/88,specError/88);
    std::printf("Max error across instance %.7f, transmission %.7f, zero variance %.7f\n",edge,through,unchanged);
    return after<before && specError<before && edge<1e-5f && through<1e-5f && unchanged<1e-5f ? 0 : 1;
}
