#include "Fire2D/Graphics/DiffuseProbe.h"
#include "Fire2D/Graphics/ReflectionProbe.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/IO/Texture/TextureData.h"
#include "Fire2D/IO/Texture/Codec/Bc6h.h"
#include "Fire2D/IO/Texture/Codec/Bc7.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace Fire2D::Graphics {
namespace {
using namespace IO;
using Math::Vec3;

std::array<float,9> Basis(Vec3 n) {
    const auto [x,y,z]=n;
    return {1,x,y,z,x*y,y*z,z*x,x*x-y*y,3*z*z-1};
}

struct Sampler {
    const TextureData& data;
    const uint8_t* pixels;
    size_t lastBlock = size_t(-1);
    uint8_t rgba[64]{};
    uint16_t rgb[48]{};

    Vec3 Read(unsigned x,unsigned y) {
        if (data.rowsBottomUp) y=data.height-1-y;
        const auto offset=size_t(y)*data.width+x;
        const auto fmt=data.format;
        const uint8_t* color=nullptr;
        uint16_t half[3];
        if (fmt==TextureFormat::RGBA16F) std::memcpy(half,pixels+offset*8,sizeof(half));
        else if (fmt==TextureFormat::RGBA8) color=pixels+offset*4;
        else if (fmt==TextureFormat::BC6H || fmt==TextureFormat::BC7) {
            const size_t block=(y/4)*size_t((data.width+3)/4)+x/4;
            if (block!=lastBlock) {
                if (fmt==TextureFormat::BC7) Bc7::DecodeBlock(pixels+block*16,rgba);
                else Bc6h::DecodeBlock(pixels+block*16,rgb);
                lastBlock=block;
            }
            const auto idx=(y%4)*4+x%4;
            if (fmt==TextureFormat::BC7) color=rgba+idx*4;
            else std::memcpy(half,rgb+idx*3,sizeof(half));
        } else return {};
        if (color) {
            auto decode=[&](uint8_t v){ return data.srgb ? SrgbToLinear(v/255.f) : v/255.f; };
            return {decode(color[0]),decode(color[1]),decode(color[2])};
        }
        auto decode=[](uint16_t v) {
            float f=Bc6h::HalfToFloat(v);
            return std::isfinite(f) ? std::max(0.f,f) : 0.f;
        };
        return {decode(half[0]),decode(half[1]),decode(half[2])};
    }
};
}

DiffuseProbe DiffuseProbe::Project(const IO::TextureData& source) {
    if (!source.IsValid()) return {};
    Sampler sampler{source,source.Level(0).data()};
    // Bound the integration cost even for 16K maps. Sample over the sphere,
    // with uniform longitude and constant solid angle within each row.
    const unsigned w=std::clamp(source.width,64u,512u),h=std::clamp(source.height,32u,256u);
    constexpr double pi=std::numbers::pi;
    auto reflections=std::make_shared<ReflectionProbe>(w,h);
    double sum[9][3]{},weight=0;
    for (unsigned j=0;j<h;++j) {
        const double theta=pi*(j+.5)/h;
        const double ring=std::sin(theta);
        for (unsigned k=0;k<w;++k) {
            const double phi=2*pi*((k+.5)/w-.5);
            const auto basis=Basis({float(ring*std::sin(phi)),float(std::cos(theta)),float(-ring*std::cos(phi))});
            const auto c=sampler.Read(unsigned((k+.5)*source.width/w),unsigned((j+.5)*source.height/h));
            reflections->Set(k,j,c);
            weight+=ring;
            for (size_t t=0;t<9;++t) {
                const double factor=ring*basis[t];
                sum[t][0]+=factor*c.x;
                sum[t][1]+=factor*c.y;
                sum[t][2]+=factor*c.z;
            }
        }
    }
    // Squared basis normalization times Lambert convolution (1, 2/3, 1/4).
    constexpr double scale[]={1,2,2,2,3.75,3.75,3.75,.9375,.3125};
    DiffuseProbe result;
    result.reflections=std::move(reflections);
    for (size_t t=0;t<9;++t) {
        auto channel=[&](int i){ return float(sum[t][i]*scale[t]/weight); };
        result.coefficients[t]={channel(0),channel(1),channel(2)};
    }
    return result;
}

Math::Vec3 DiffuseProbe::Evaluate(Math::Vec3 normal) const {
    auto basis=Basis(normal);
    Math::Vec3 result{};
    for (size_t t=0;t<9;++t) result+=coefficients[t]*basis[t];
    return {std::max(0.f,result.x),std::max(0.f,result.y),std::max(0.f,result.z)};
}
}
