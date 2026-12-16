"""CPU-only regression for the installed RayXel/CyNDL shaders.

Run under a VS developer shell with slangc and clang-cl on PATH:
python integration/game/check-guide.py ../Rayxel build/game
"""
from pathlib import Path
import sys
import subprocess

root = Path(sys.argv[1]).resolve()
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=True)
common = (root/'shaders/rayxel/wavefront/WavefrontCommon.slang').read_text(encoding="utf-8")
lighting = (root/'shaders/rayxel/lighting/NeuralDeferred.slang').read_text(encoding="utf-8")
cyndl = root/'vendor/cyndl/shaders'
quality = (cyndl/'quality.slang').read_text(encoding="utf-8")


def extract(text, start, end):
    begin = text.index(start)
    return text[begin:text.index(end, begin)]


# Run the actual shader functions using Slang's C++ backend. No Vulkan loader.
source = r"""
#include "shared.h"
#include "quality.h"
struct Settings { uint guided; uint height; uint width; uint history,temporal,reuse; };
static const Settings q = { 1, 9, 9, 1, 1, 1 };
""" + extract(quality, 'struct History', '#if !defined') + extract(quality, 'bool sameSurface', '#if defined') + \
    extract(common, 'public float3 ndlProbeOrigin', '// Flags') + \
    extract(lighting, 'struct NdlProbeFace', 'groupshared') + r"""
static const uint kNdlProbeHistory = 1u << 14;
struct WavefrontParams {
    uint ndlDim, ndlRays, flags;
    NdlProbeFace* ndlProbes;
};
""" + extract(lighting, 'IndirectGuide sampleNdlGuide', '[shader') + r"""
""" + extract(lighting,'float ndlCurvature','ReflectionGuide reflectionGuide') + \
    extract(quality,'struct Statistics', '#endif') + extract(quality,'float2 unpackPair', '#endif') + r"""
static History past[81];
static Statistics lastStats[81];
#define PASS_QualityResolve 1
#if defined(PASS_QualityResolve)
""" + extract(quality,'bool reproject(uint i', '#if defined(PASS_QualitySelect)\n//') + \
    extract(quality,'float virtualHistory','Radiance readLobes') + r"""
RWStructuredBuffer<float> dataOut;
[shader("compute")]
[numthreads(1,1,1)]
void checkGuide(uint3 tid:SV_DispatchThreadID) {
    NdlProbeFace faces[1296];
    for(uint i=0;i<1296;i++) {
        faces[i].incident=float3(1.f+float(i%6),2,3);
        faces[i].confidence=1.f;
        faces[i].moments=float2(.6f,.36f);
    }
    WavefrontParams p = {};
    p.ndlProbes=&faces[0];
    p.ndlDim=6;
    p.ndlRays=16;
    QualitySurface a = {};
    a.g.position=float3(0,1,0);
    a.g.depth=1.f;
    a.g.normal=float3(0,1,0);
    a.g.view=float3(0,1,0);
    a.g.roughness=.08f;
    IndirectGuide lit=sampleNdlGuide(&p,a);
    dataOut[0]=lit.confidence;
    dataOut[1]=lit.incident.x;
    History h = {};
    h.position=a.g.position; h.depth=1.f; h.normal=a.g.normal;
    h.materialParams=packMaterial(a); h.viewOrTransmission=packView(a);
    dataOut[2]=directionTrust(a,h).x;
    dataOut[3]=sameSurface(a,h)?1.f:0.f;
    a.g.view=float3(.6f,.8f,0);
    dataOut[4]=directionTrust(a,h).x;
    float maxDrift=0.f;
    float minTrust=1.f;
    for(uint step=0;step<360;step++) {
        float angle = 6.283185307f * step / 360.f;
        a.g.view = float3(.6f*cos(angle),.8f,.6f*sin(angle));
        IndirectGuide sample = sampleNdlGuide(&p,a);
        maxDrift = max(maxDrift,length(sample.incident-lit.incident)+abs(sample.confidence-lit.confidence));
        History aligned = h;
        aligned.viewOrTransmission = packView(a);
        minTrust = min(minTrust,directionTrust(a,aligned).x);
    }
    dataOut[5]=maxDrift;
    dataOut[12]=minTrust;
    p.ndlRays=0;
    dataOut[6]=sampleNdlGuide(&p,a).confidence;
    p.flags=kNdlProbeHistory;
    dataOut[7]=sampleNdlGuide(&p,a).confidence;
    a.g.position.x=1.1f;
    dataOut[8]=sampleNdlGuide(&p,a).confidence;
    a.g.position.x=0;
    a.transmission=1.f;
    dataOut[9]=sampleNdlGuide(&p,a).confidence;
    a.transmission=0.f;
    NdlProbeFace hidden[1296];
    for(uint j=0;j<1296;j++){
        hidden[j]=faces[j];
        hidden[j].moments=float2(.01f,.0001f);
    }
    p.ndlProbes=&hidden[0];
    dataOut[10]=sampleNdlGuide(&p,a).confidence;
    float worst=0;
    for(uint k=0;k<3456;k++)worst=max(worst,abs(length(ndlProbeDirection(k,16,42))-1.f));
    dataOut[11]=worst;
    float4 fwd=float4(0,0,-1,1), up=float4(0,1,0,1);
    float3 surfacePrev=float3(-1,0,-2);
    float3 imagePrev=surfacePrev-float3(0,0,ndlVirtualDepth(2,0,1));
    dataOut[13]=(ndlProject(imagePrev,fwd,up)-ndlProject(surfacePrev,fwd,up)).x;
    dataOut[14]=ndlVirtualDepth(2,.5f,1);
    dataOut[15]=ndlVirtualDepth(2,-.25f,1);
    float2 variance=updateVariance(float2(2,1),float2(1,1),float2(0),.2f);
    dataOut[16]=variance.x;
    dataOut[17]=spatialStrength(variance).x;
    dataOut[18]=spatialStrength(variance).y;
    dataOut[19]=planeWeight(float3(0,.1f,0),a.g.normal,.01f);
    dataOut[20]=trackingWeight(1,2,.1f);
    dataOut[21]=unpackPair(packPair(float2(.25f,.125f))).y;
    for(uint pixel=0;pixel<81;pixel++){
        past[pixel]=(History)0;
        lastStats[pixel]=(Statistics)0;
    }
    h.lighting.specular=float3(2,1,1);
    past[41]=h;
    lastStats[41].hitDistance=1;
    ReflectionGuide guide={float2(1.f/9.f,0),1,1};
    float3 light;
    float2 moments;
    dataOut[22]=virtualHistory(40,a,guide,light,moments);
    dataOut[23]=light.x;
    a.instance=42;
    dataOut[24]=virtualHistory(40,a,guide,light,moments);
    a.instance=0;
    guide.hitDistance=4;
    dataOut[25]=virtualHistory(40,a,guide,light,moments);
    guide.hitDistance=1;
    guide.delta=float2(1,0);
    dataOut[26]=virtualHistory(40,a,guide,light,moments);
    guide.delta=float2(0,0);
    dataOut[27]=virtualHistory(40,a,guide,light,moments);
    past[40]=h;
    lastStats[40].diffuse=float3(1);
    lastStats[41].diffuse=float3(3);
    a.motionX=.25f/9.f;
    float3 previousD;
    History previous;
    dataOut[28]=reproject(40,a,previous,previousD)?previousD.x:-1;
    past[41].instance=42;
    dataOut[29]=reproject(40,a,previous,previousD)?previousD.x:-1;
}
"""
slang = out/'check-guide.slang'
slang.write_text(source, encoding='utf-8')
cpp = out/'check-guide.cpp'
subprocess.run(['slangc',slang,'-I',cyndl,'-entry','checkGuide','-stage','compute','-target','cpp','-o',cpp],check=True)
with cpp.open("a", encoding='utf-8') as f:
    f.write(r"""
#include <cmath>
#include <cstdio>
int main() {
    float x[30] = {};
    ComputeThreadVaryingInput tid{};
    GlobalParams_0 inputs{{x,30}};
    checkGuide_Thread(&tid,nullptr,&inputs);
    const char* names[] = {"visible", "+Y lobe", "static reflection", "same surface", "rotated reflection",
        "GI drift", "no history", "frozen", "outside", "glass", "behind wall", "max direction norm error",
        "minimum static trust (360 views)", "plane parallax", "convex mirror depth", "concave fold",
        "log-luma variance", "filter noisy signal", "preserve constant signal", "depth edge rejection",
        "incompatible hit", "packed moments", "virtual sample weight", "shifted specular radiance",
        "different instance", "disoccluded reflection", "offscreen", "zero parallax",
        "subpixel diffuse history", "rejected silhouette tap"};
    float expected[] = {.65f,3,1,1,0,0,0,.65f,0,0,0,0,1,.125f,2.f/3.f,0,.16f,1,0,0,0,.125f,1,2,0,0,0,0,1.5f,1};
    int failed=0;
    for (int i=0;i<30;++i) {
        bool ok=std::isfinite(x[i]) && std::abs(x[i]-expected[i])<1e-5f;
        std::printf("%s %s %.8g\n",ok ? "OK" : "FAIL",names[i],x[i]);
        if (!ok) ++failed;
    }
    return failed;
}
""")
exe = out/'check-guide.exe'
subprocess.run(['clang-cl','/nologo','/std:c++20','/EHsc','/O1','/MD',cpp,'/Fe:'+str(exe)],cwd=out,check=True)
subprocess.run([exe],cwd=out,check=True)
