#include "Fire2D/Graphics/ReflectionProbe.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Scene/RenderSettings.h"
#include "Fire2D/IO/Texture/Codec/Bc6h.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>

namespace Fire2D::Graphics {
namespace {
using Math::Vec3;
constexpr float pi=std::numbers::pi_v<float>;
constexpr unsigned samples=128;

// Hammersley sequence over the GGX normal distribution, with N along +Z.
Vec3 HalfVector(unsigned i,float roughness) {
    const float a=roughness*roughness;
    unsigned bits=0;
    // Reverse exactly log2(samples) bits, including leading zeroes.
    for (unsigned b=1;b<samples;b*=2) bits=bits*2+((i&b)!=0);
    const float v=(bits+.5f)/samples;
    const float phi=2*pi*(i+.5f)/samples;
    const float z=std::sqrt((1-v)/(1+(a*a-1)*v));
    const float ring=std::sqrt(std::max(0.f,1-z*z));
    return {ring*std::cos(phi),ring*std::sin(phi),z};
}

void Append(IO::TextureData& out,const std::vector<Vec3>& values) {
    const size_t start=out.storage.size();
    out.storage.resize(start+values.size()*8);
    auto half=[](float v){ return IO::Bc6h::FloatToHalf(std::clamp(v,0.f,65504.f)); };
    for (size_t i=0;i<values.size();++i) {
        const auto v=values[i];
        uint16_t rgba[]={half(v.x),half(v.y),half(v.z),half(1.f)};
        std::memcpy(out.storage.data()+start+i*8,rgba,8);
    }
    ++out.mipCount;
}

struct Image {
    int w,h;
    std::vector<Vec3> data;
    Vec3 Read(float u,float v) const {
        const float fx=(u-std::floor(u))*w-.5f,fy=std::clamp(v*h-.5f,0.f,float(h-1));
        const int x=int(std::floor(fx)),y=int(fy);
        auto row=[&](int j) {
            const auto* p=data.data()+j*w;
            return p[(x+w)%w]*(1-(fx-x))+p[(x+1)%w]*(fx-x);
        };
        return row(y)*(1-(fy-y))+row(std::min(y+1,h-1))*(fy-y);
    }
    Image Half() const {
        Image next{std::max(1,w/2),std::max(1,h/2),{}};
        for (int y=0;y<next.h;++y)
            for (int x=0;x<next.w;++x)
                next.data.push_back(Read((x+.5f)/next.w,(y+.5f)/next.h));
        return next;
    }
};

float Visibility(float cosAngle,float k) {
    return cosAngle/(cosAngle*(1-k)+k);
}
}

IO::TextureData ReflectionProbe::IntegrateBRDF() {
    IO::TextureData out;
    out.width=out.height=64;
    out.format=IO::TextureFormat::RGBA16F;
    std::vector<Vec3> lut;
    for (unsigned y=0;y<out.height;++y) {
        const float roughness=(y+.5f)/out.height,k=.5f*roughness*roughness;
        Vec3 normals[samples];
        for (unsigned i=0;i<samples;++i) normals[i]=HalfVector(i,roughness);
        for (unsigned x=0;x<out.width;++x) {
            const float nv=(x+.5f)/out.width;
            const float vx=std::sqrt(1-nv*nv);
            Vec3 sum{};
            for (auto h:normals) {
                const float vh=std::clamp(vx*h.x+nv*h.z,0.f,1.f);
                const float nl=2*vh*h.z-nv;
                if (nl<=0) continue;
                const float g=Visibility(nv,k)*Visibility(nl,k)*vh/(nv*h.z);
                const float f=1-vh,fc=f*f*f*f*f;
                sum.x+=(1-fc)*g;
                sum.y+=fc*g;
            }
            lut.push_back(sum/float(samples));
        }
    }
    Append(out,lut);
    return out;
}

unsigned ReflectionProbe::Resolution(bool high) const {
    if (maps[high]) return maps[high]->Width();
    return std::clamp(std::bit_floor(width),64u,high ? 512u : 256u);
}

IO::TextureData ReflectionProbe::Prefilter(bool high) const {
    IO::TextureData out;
    if (!width || !height) return out;
    out.width=Resolution(high);
    out.height=out.width/2;
    out.format=IO::TextureFormat::RGBA16F;
    const int maxLevel=int(std::bit_width(out.width))-5; // roughest sampled level is 16x8
    Image input{int(width),int(height),pixels};
    Image level{int(out.width),int(out.height),{}};
    for (int y=0;y<level.h;++y)
        for (int x=0;x<level.w;++x)
            level.data.push_back(input.Read((x+.5f)/level.w,(y+.5f)/level.h));
    Append(out,level.data);
    std::vector<Image> pyramid{level};
    while (pyramid.back().w>4) pyramid.push_back(pyramid.back().Half());
    for (int mip=1;mip<=maxLevel;++mip) {
        const float r=float(mip)/maxLevel;
        level=level.Half();
        Vec3 rays[samples];
        for (unsigned i=0;i<samples;++i) {
            auto h=HalfVector(i,r);
            rays[i]=h*(2*h.z)-Vec3{0,0,1};
        }
        // Rotational symmetry: the same pattern of sample offsets applies to
        // every longitude on one latitude. Average radiance, not display RGB.
        for (int y=0;y<level.h;++y) {
            float theta=pi*(y+.5f)/level.h;
            const float st=std::sin(theta),ct=std::cos(theta);
            struct Tap { float u,v,weight; int lod; };
            Tap taps[samples];
            unsigned count=0;
            float weight=0;
            for (auto l:rays) {
                if (l.z<=0) continue;
                const float up=ct*l.z+st*l.y,forward=st*l.z-ct*l.y;
                float v=std::acos(std::clamp(up,-1.f,1.f))/pi;
                // Source footprint from the GGX light-direction PDF (D / 4).
                const float a2=r*r*r*r;
                const float denom=(l.z+1)*.5f*(a2-1)+1;
                const float area=4*pi*denom*denom/(a2*samples);
                const float pixel=2*pi*pi*std::max(.02f,std::sin(pi*v))/(out.width*out.height);
                const int lod=std::clamp(int(std::round(.5f*std::log2(area/pixel))),0,int(pyramid.size())-1);
                taps[count++]={std::atan2(l.x,forward)/(2*pi),v,l.z,lod};
                weight+=l.z;
            }
            for (int x=0;x<level.w;++x) {
                Vec3 sum{};
                for (unsigned i=0;i<count;++i) {
                    auto t=taps[i];
                    sum+=pyramid[t.lod].Read((x+.5f)/level.w+t.u,t.v)*t.weight;
                }
                level.data[y*level.w+x]=sum/weight;
            }
        }
        Append(out,level.data);
    }
    // Complete mip chain for GLES/WebGL sampler completeness.
    while (level.w>1) { level=level.Half(); Append(out,level.data); }
    return out;
}

bool ReflectionProbe::Prepare(bool high) {
    if (brdf && maps[high]) return true;
    TextureOptions options;
    options.environmentSource=false;
    static std::weak_ptr<Texture> sharedLut;
    if (!brdf) brdf=sharedLut.lock();
    if (!brdf) {
        brdf=Texture::Create(IntegrateBRDF(),options);
        sharedLut=brdf;
    }
    if (!brdf) return false;
    if (!maps[high]) {
        options.wrapU=RHI::TextureWrap::Repeat;
        maps[high]=Texture::Create(Prefilter(high),options);
    }
    return bool(maps[high]);
}

void ReflectionBinding::Bind(const RenderSettings& settings,LightConstantsLayout& constants) {
    const float intensity=std::clamp(settings.reflectionIntensity,0.f,16.f);
    auto& params=constants.u_ReflectionParams;
    params.z=-1;
    if (settings.reflectionMode==ReflectionMode::Off || intensity<=0) return;
    auto sky=settings.ResolveSkybox();
    if (settings.reflectionMode==ReflectionMode::Custom) sky={settings.reflectionMap.texture};
    if (!sky.texture) {
        if (settings.reflectionMode==ReflectionMode::Skybox) {
            params.z=0; // previous analytical environment in legacy scenes
            constants.u_ReflectionGain={intensity,intensity,intensity,1};
        }
        return;
    }
    const auto* probe=sky.texture->EnvironmentProbe();
    if (!probe || !probe->reflections) return;
    auto& reflections=*probe->reflections;
    const bool high=settings.highQualityReflections;
    if (!reflections.Prepare(high)) return;
    previousMap=GlobalTexture("_EnvironmentGGX");
    previousBrdf=GlobalTexture("_EnvironmentBRDF");
    SetGlobalTexture("_EnvironmentGGX",reflections.maps[high]);
    SetGlobalTexture("_EnvironmentBRDF",reflections.brdf);
    bound=true;
    const float angle=sky.rotation*pi/180;
    params={std::cos(angle),std::sin(angle),float(std::bit_width(reflections.Resolution(high))-5),
            CurrentDevice()->IsYFlipped() ? 1.f : -1.f};
    constants.u_ReflectionGain=sky.tint*(intensity*std::exp2(std::clamp(sky.exposure,-12.f,12.f)));
    constants.u_ReflectionGain.w=0;
}

ReflectionBinding::~ReflectionBinding() {
    if (!bound) return;
    SetGlobalTexture("_EnvironmentGGX",previousMap);
    SetGlobalTexture("_EnvironmentBRDF",previousBrdf);
}
} // namespace Fire2D::Graphics
