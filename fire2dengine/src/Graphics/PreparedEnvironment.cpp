#include "Fire2D/Graphics/PreparedEnvironment.h"
#include "Fire2D/Graphics/ReflectionProbe.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/IO/Texture/Codec/Bc6h.h"
#include "Fire2D/IO/Texture/Codec/Radiance.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace Fire2D::Graphics {
namespace {
static_assert(std::endian::native==std::endian::little);
constexpr uint32_t magic=0x564e4546; // FENV
struct Header {
    uint32_t signature=magic,version=PreparedEnvironment::Version;
    uint64_t key=0;
    uint32_t width=0,height=0,flags=0;
    float sh[27]{};
};
static_assert(sizeof(Header)==136);

uint32_t Flags(const TextureOptions& options) {
    auto wrap=[](RHI::TextureWrap w)->uint32_t {
        return w==RHI::TextureWrap::Repeat ? 1 : w==RHI::TextureWrap::MirroredRepeat ? 2 : 0;
    };
    return wrap(options.wrapU) | (wrap(options.wrapV)<<2) | (options.mipmaps ? 16 : 0)
        | (options.minFilter==RHI::TextureFilter::Nearest ? 32 : 0)
        | (options.magFilter==RHI::TextureFilter::Nearest ? 64 : 0);
}

uint64_t Hash(std::span<const uint8_t> bytes,uint64_t hash=14695981039346656037ull) {
    // Read in chunks without relying on aligned input.
    const uint8_t* p=bytes.data();
    size_t n=bytes.size();
    while (n>=8) {
        uint64_t word;
        std::memcpy(&word,p,8);
        hash=(hash^word)*0x9e3779b185ebca87ull;
        hash=std::rotl(hash,31);
        p+=8;
        n-=8;
    }
    while (n--) hash=(hash^*p++)*1099511628211ull;
    return hash^bytes.size();
}

// Include every source texel for odd dimensions. The HDR input is linear
// RGB with opaque alpha, so averaging is performed before packing to half.
bool AppendMips(IO::TextureData& image,const PreparedEnvironment::Progress& progress) {
    const auto levels=image.MaxMipCount();
    size_t total=image.storage.size()+2*1024*1024;
    for (unsigned m=1;m<levels;++m) total+=image.LevelBytes(m);
    image.storage.reserve(total);
    for (unsigned m=1;m<levels;++m) {
        const auto w=image.LevelWidth(m),h=image.LevelHeight(m);
        const auto sw=image.LevelWidth(m-1),sh=image.LevelHeight(m-1);
        auto start=image.storage.size();
        image.storage.resize(start+image.LevelBytes(m));
        auto* src=image.storage.data()+start-image.LevelBytes(m-1);
        auto* dst=image.storage.data()+start;
        for (unsigned y=0;y<h;++y) {
            if (!(y%64) && progress && !progress(44+5*m/levels)) return false;
            const auto y0=y*sh/h,y1=(y+1)*sh/h;
            for (unsigned x=0;x<w;++x) {
                const auto x0=x*sw/w,x1=(x+1)*sw/w;
                float sum[3]{};
                for (auto sy=y0;sy<y1;++sy) for (auto sx=x0;sx<x1;++sx) {
                    uint16_t rgba[4];
                    std::memcpy(rgba,src+8*(size_t(sy)*sw+sx),8);
                    for (int k=0;k<3;++k) sum[k]+=IO::Bc6h::HalfToFloat(rgba[k]);
                }
                const auto count=float((x1-x0)*(y1-y0));
                uint16_t rgba[4]={0,0,0,0x3c00};
                for (int k=0;k<3;++k) rgba[k]=IO::Bc6h::FloatToHalf(sum[k]/count);
                std::memcpy(dst,rgba,8);
                dst+=8;
            }
        }
        ++image.mipCount;
    }
    return true;
}

unsigned MapWidth(unsigned width,bool high) {
    return std::clamp(std::bit_floor(width),64u,high ? 512u : 256u);
}
}

bool PreparedEnvironment::IsPacked(std::span<const uint8_t> bytes) {
    return bytes.size()>=4 && std::memcmp(bytes.data(),"FENV",4)==0;
}

uint64_t PreparedEnvironment::Key(std::span<const uint8_t> source,const TextureOptions& options) {
    // Bake changes invalidate derived data independently of the FENV wire format.
    constexpr uint64_t bakeRevision=1;
    return Hash(source,14695981039346656037ull^(bakeRevision<<48)^(uint64_t(Version)<<32)^Flags(options));
}

bool PreparedEnvironment::Bake(std::vector<uint8_t> source,const TextureOptions& opts,
                               std::string& error,const Progress& progress) {
    *this=PreparedEnvironment{};
    Header header;
    header.flags=Flags(opts);
    header.key=Key(source,opts);
    auto step=[&](unsigned percent) { return !progress || progress(percent); };
    if (!step(12) || !IO::DecodeRadiance(source.data(),source.size(),base,&error,sizeof(Header),2*1024*1024))
        return false;
    std::vector<uint8_t>().swap(source);
    if (!step(44)) return false;
    if (opts.mipmaps && !AppendMips(base,progress)) return false;
    options=opts;
    options.environmentSource=false;
    header.width=base.width;
    header.height=base.height;
    auto probe=DiffuseProbe::Project(base);
    coefficients=probe.coefficients;
    for (size_t j=0;j<9;++j) {
        const auto v=coefficients[j];
        header.sh[3*j]=v.x;
        header.sh[3*j+1]=v.y;
        header.sh[3*j+2]=v.z;
    }
    auto& out=base.storage;
    std::memcpy(out.data(),&header,sizeof(header));
    auto append=[&](const IO::TextureData& data) {
        out.insert(out.end(),data.storage.begin(),data.storage.end());
    };
    for (int level=0;level<2;++level) {
        if (!step(level ? 66 : 50)) return false;
        filtered[level]=probe.reflections->Prefilter(level!=0);
        append(filtered[level]);
    }
    if (!step(88)) return false;
    static const auto sharedLut=ReflectionProbe::IntegrateBRDF();
    lut=sharedLut;
    append(lut);
    const auto checksum=Hash(out);
    out.resize(out.size()+sizeof(checksum));
    std::memcpy(out.data()+out.size()-sizeof(checksum),&checksum,sizeof(checksum));
    return step(94);
}

bool PreparedEnvironment::Read(std::vector<uint8_t> bytes,std::string& error,uint64_t expectedKey) {
    auto fail=[&] { error="Invalid or outdated environment cache"; return false; };
    if (bytes.size()<sizeof(Header)+8 || bytes.size()>MaxFileSize) return fail();
    Header h;
    std::memcpy(&h,bytes.data(),sizeof h);
    if (h.signature!=magic || (h.version!=Version && h.version!=1) || (expectedKey && h.key!=expectedKey) ||
        !h.width || !h.height || h.width>32768 || h.height>32768 ||
        uint64_t(h.width)*h.height>128ull*1024*1024 || h.flags>127 ||
        (h.flags&3)==3 || ((h.flags>>2)&3)==3) return fail();
    const auto end=bytes.size()-8;
    const auto checksum=Hash({bytes.data(),end});
    if (std::memcmp(bytes.data()+end,&checksum,8)) return fail();
    for (float v:h.sh) if (!std::isfinite(v)) return fail();
    PreparedEnvironment result;
    for (size_t j=0;j<9;++j) result.coefficients[j]={h.sh[3*j],h.sh[3*j+1],h.sh[3*j+2]};
    auto wrap=[](uint32_t v) {
        return v==1 ? RHI::TextureWrap::Repeat : v==2 ? RHI::TextureWrap::MirroredRepeat : RHI::TextureWrap::ClampToEdge;
    };
    result.options.wrapU=wrap(h.flags&3);
    result.options.wrapV=wrap((h.flags>>2)&3);
    result.options.mipmaps=(h.flags&16)!=0;
    if (h.flags&32) result.options.minFilter=RHI::TextureFilter::Nearest;
    if (h.flags&64) result.options.magFilter=RHI::TextureFilter::Nearest;
    result.options.environmentSource=false;
    auto& image=result.base;
    image.format=IO::TextureFormat::RGBA16F;
    image.width=h.width;
    image.height=h.height;
    // Version 1 packed only the base level, even when mipmaps were requested.
    image.mipCount=(h.version>=2 && result.options.mipmaps) ? image.MaxMipCount() : 1;
    image.dataOffset=sizeof h;
    size_t offset=sizeof h;
    for (uint32_t m=0;m<image.mipCount;++m) offset+=image.LevelBytes(m);
    if (offset>end) return fail();
    auto extract=[&](IO::TextureData& dest,unsigned w,unsigned height,bool chain) {
        dest.width=w;
        dest.height=height;
        dest.format=IO::TextureFormat::RGBA16F;
        dest.mipCount=chain ? dest.MaxMipCount() : 1;
        size_t length=0;
        for (unsigned j=0;j<dest.mipCount;++j) length+=dest.LevelBytes(j);
        if (length>end-offset) return false;
        dest.storage.assign(bytes.begin()+offset,bytes.begin()+offset+length);
        offset+=length;
        return true;
    };
    for (int j=0;j<2;++j) {
        const auto w=MapWidth(h.width,j!=0);
        if (!extract(result.filtered[j],w,w/2,true)) return fail();
    }
    if (!extract(result.lut,64,64,false) || offset!=end) return fail();
    image.storage=std::move(bytes);
    *this=std::move(result);
    error.clear();
    return true;
}

std::shared_ptr<Texture> PreparedEnvironment::Placeholder() {
    auto white=Texture::White();
    return white ? Texture::FromBorrowedHandle(white->Handle(),white) : nullptr;
}

std::shared_ptr<Texture> PreparedEnvironment::Upload(const std::shared_ptr<Texture>& previous) const {
    if (!base.IsValid() || !lut.IsValid() || !filtered[0].IsValid() || !filtered[1].IsValid()) return {};
    return FinishUpload(Texture::Create(base,options),previous);
}

unsigned PreparedEnvironment::UploadPercent() const {
    size_t done=0,total=0;
    for (uint32_t m=0;m<base.mipCount;++m) {
        total+=base.LevelBytes(m);
        if (m<level) done=total;
        else if (m==level) done+=size_t(row)*base.LevelWidth(m)*8;
    }
    return total ? unsigned(100ull*done/total) : 0;
}

PreparedEnvironment::Transfer PreparedEnvironment::UploadStep(const std::shared_ptr<Texture>& destination) {
    auto* device=CurrentDevice();
    if (!device || !destination || !base.IsValid() || !lut.IsValid() || !filtered[0].IsValid() ||
        !filtered[1].IsValid()) return Transfer::Failed;
    if (!staging) {
        if (level || !device->SupportsTextureFormat(RHI::PixelFormat::RGBA16F)) return Transfer::Failed;
        RHI::TextureDesc desc{};
        desc.width=base.width;
        desc.height=base.height;
        desc.format=RHI::PixelFormat::RGBA16F;
        desc.mipDataCount=base.mipCount;
        desc.minFilter=options.minFilter;
        desc.magFilter=options.magFilter;
        desc.wrapU=options.wrapU;
        desc.wrapV=options.wrapV;
        auto handle=device->CreateTexture(desc);
        if (!handle) return Transfer::Failed;
        staging=std::shared_ptr<Texture>(new Texture());
        staging->m_OwnedHandle=std::move(handle);
        staging->m_NearestFiltered=options.magFilter==RHI::TextureFilter::Nearest;
        return Transfer::Pending;
    }
    if (level==base.mipCount)
        return FinishUpload(std::move(staging),destination) ? Transfer::Complete : Transfer::Failed;

    size_t budget=UploadBudget;
    while (level<base.mipCount) {
        const size_t stride=size_t(base.LevelWidth(level))*8;
        if (budget<stride) break;
        const auto count=std::min(uint32_t(budget/stride),base.LevelHeight(level)-row);
        if (!staging->Handle()->UploadHalfRows(level,row,count,base.Level(level).data()+row*stride))
            return Transfer::Failed;
        budget-=count*stride;
        row+=count;
        if (row==base.LevelHeight(level)) { ++level; row=0; }
    }
    return Transfer::Pending;
}

std::shared_ptr<Texture> PreparedEnvironment::FinishUpload(std::shared_ptr<Texture> result,
                                                          const std::shared_ptr<Texture>& previous) const {
    if (!result) return {};
    auto diffuse=std::make_unique<DiffuseProbe>();
    diffuse->coefficients=coefficients;
    auto& reflection=diffuse->reflections;
    reflection=std::make_shared<ReflectionProbe>(0,0);
    TextureOptions lookup;
    lookup.environmentSource=false;
    static std::weak_ptr<Texture> sharedLut;
    reflection->brdf=sharedLut.lock();
    if (!reflection->brdf) {
        reflection->brdf=Texture::Create(lut,lookup);
        if (!reflection->brdf) return {};
        sharedLut=reflection->brdf;
    }
    lookup.wrapU=RHI::TextureWrap::Repeat;
    for (int j=0;j<2;++j) {
        reflection->maps[j]=Texture::Create(filtered[j],lookup);
        if (!reflection->maps[j]) return {};
    }
    result->m_Probe=std::move(diffuse);
    if (!previous) return result;
    // Keep references held by loaded materials, play worlds and previews valid.
    previous->m_OwnedHandle.swap(result->m_OwnedHandle);
    previous->m_Probe.swap(result->m_Probe);
    previous->m_BorrowedHandle=nullptr;
    previous->m_LifetimeAnchor.reset();
    previous->m_NearestFiltered=result->m_NearestFiltered;
    previous->m_Premultiplied=false;
    return previous;
}
}
