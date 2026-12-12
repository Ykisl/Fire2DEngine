#include "ForwardLightGrid.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Plane.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/RHI/ITexture.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Fire2D {
namespace {
// Shared with LoadForwardTexel in Fire2DShaderc. All addresses are exactly
// representable in RGBA32F. At the maximum budget this fits in 512 x 1036.
constexpr int kWidth=512;
constexpr int kMaxTiles=4096;

// Transform each screen subdivision back to a world-space plane. There is
// no divide by clip.w, so spheres crossing the eye plane stay conservative.
std::vector<Math::Plane> Dividers(const Math::Mat4& vp,int axis,int pixels,int size,int count,float sign) {
    std::vector<Math::Plane> planes;
    planes.reserve(count-1);
    for (int i=1;i<count;++i) {
        const float ndc=2.f*float(i*size)/pixels-1.f;
        auto at=[&](int c) { return sign*vp(c,axis)-ndc*vp(c,3); };
        planes.push_back(Math::Plane{{at(0),at(1),at(2)},at(3)}.Normalized());
    }
    return planes;
}

void Trim(const std::vector<Math::Plane>& dividers,const Math::Vec3& center,float radius,
          int& first,int& end) {
    // Each plane faces the increasing pixel coordinate. Express the range
    // as [first,end) and include both tiles in case of exact contact.
    while (first+1<end && dividers[first].SignedDistance(center)>radius) ++first;
    while (end>first+1 && dividers[end-2].SignedDistance(center)<-radius) --end;
}
}

std::shared_ptr<Graphics::Texture> ForwardLightGrid::Build(const Graphics::BaseCamera& camera,
    bool reference, RenderStats& stats, Graphics::LightConstantsLayout& constants) {
    auto* device=Graphics::CurrentDevice();
    if (!device || lights.empty()) return {};
    const int w=int(camera.ViewportWidth()), h=int(camera.ViewportHeight());
    if (w<=0 || h<=0) return {};
    int size=reference ? std::max(w,h) : 32;
    auto cells=[&](int pixels) { return 1+(pixels-1)/size; };
    while (int64_t(cells(w))*cells(h)>kMaxTiles) size*=2;
    const int cols=cells(w), rows=cells(h), total=cols*rows;
    const bool bottomUp=device->IsYFlipped();
    const auto vp=camera.ViewProjection();
    static_assert(sizeof(LightData)==16*sizeof(float));
    const bool cached=m_Texture && w==m_Width && h==m_Height && m_Size==size &&
        m_BottomUp==bottomUp && std::memcmp(&vp,&m_Projection,sizeof(vp))==0 &&
        lights.size()==m_Previous.size() &&
        std::memcmp(lights.data(),m_Previous.data(),lights.size()*sizeof(LightData))==0;
    if (!cached) {
        auto x=Dividers(vp,0,w,size,cols,1.f);
        auto y=Dividers(vp,1,h,size,rows,bottomUp ? 1.f : -1.f);
        m_Tiles.assign(total,{});
        m_Bounds.clear();
        m_Bounds.reserve(lights.size());
        for (const auto& light:lights) {
            Rect r{0,0,cols,rows};
            if (light.position.w>0 && !reference) {
                Math::Vec3 center{light.position.x,light.position.y,light.position.z};
                const float range=1.f/std::sqrt(light.attenuation.x);
                float radius=range;
                if (light.attenuation.y>0.f && std::isfinite(range)) {
                    // Enclose a spherical spot sector. Narrow beams use a
                    // sphere through the apex and rim, wide beams the rim sphere.
                    const float cosine=std::clamp(-light.attenuation.z/light.attenuation.y,0.f,1.f);
                    const bool narrow=cosine*cosine>.5f;
                    const float shift=narrow ? range/(2.f*cosine) : range*cosine;
                    radius=narrow ? shift : range*std::sqrt(1.f-cosine*cosine);
                    const Math::Vec3 axis{light.axis.x,light.axis.y,light.axis.z};
                    center=center-axis*shift;
                }
                radius+=1e-4f+range*1e-5f;
                Trim(x,center,radius,r.left,r.right);
                Trim(y,center,radius,r.top,r.bottom);
            }
            m_Bounds.push_back(r);
            for (int j=r.top;j<r.bottom;++j)
                for (int i=r.left;i<r.right;++i) ++m_Tiles[j*cols+i].count;
        }

        // Records first, then lists of four indices per texel. The header for
        // tile t lives at the end of the texture, counting backwards from t=0.
        int cursor=int(lights.size())*4;
        int allLightsOffset=-1;
        m_References=m_Peak=0;
        for (auto& tile:m_Tiles) {
            // All fully occupied tiles have identical lists, including order.
            const bool full=tile.count==int(lights.size());
            if (full && allLightsOffset>=0) {
                tile.offset=allLightsOffset;
            } else {
                tile.offset=cursor;
                if (full) allLightsOffset=cursor;
                cursor+=(tile.count+3)/4;
            }
            m_References+=tile.count;
            m_Peak=std::max(m_Peak,tile.count);
        }
        const int required=(cursor+total+kWidth-1)/kWidth;
        if (!m_Texture || int(m_Texture->Height())<required || int(m_Texture->Height())>required*4) {
            Graphics::TextureOptions opts;
            opts.magFilter=opts.minFilter=RHI::TextureFilter::Nearest;
            opts.environmentSource=false;
            m_Texture=Graphics::Texture::FromPixels(nullptr,kWidth,required,
                                                    RHI::PixelFormat::RGBA32F,opts);
            if (!m_Texture) return {};
        }
        const int capacity=kWidth*int(m_Texture->Height());
        m_Pixels.resize(capacity*4);
        std::memcpy(m_Pixels.data(),lights.data(),lights.size()*sizeof(LightData));
        for (int t=0;t<total;++t) {
            auto& tile=m_Tiles[t];
            const int header=(capacity-1-t)*4;
            m_Pixels[header]=float(tile.offset);
            m_Pixels[header+1]=float(tile.count);
            tile.count=0;
        }
        if (allLightsOffset>=0)
            for (size_t id=0;id<lights.size();++id) m_Pixels[allLightsOffset*4+id]=float(id);
        const bool uniform=m_References==total*int(lights.size());
        for (size_t id=0;!uniform && id<m_Bounds.size();++id) {
            const auto& r=m_Bounds[id];
            for (int j=r.top;j<r.bottom;++j) {
                for (int i=r.left;i<r.right;++i) {
                    auto& tile=m_Tiles[j*cols+i];
                    if (tile.offset!=allLightsOffset) m_Pixels[tile.offset*4+tile.count++]=float(id);
                }
            }
        }
        // Raw Update is deliberate: this texture is addressed as a buffer
        // and must have the same row order on GL and D3D.
        m_Texture->Handle()->Update(m_Pixels.data(),0,0,kWidth,m_Texture->Height());
        m_Width=w; m_Height=h; m_Size=size; m_BottomUp=bottomUp;
        m_Projection=vp;
        m_Previous=lights;
    }
    stats.selectedLights=int(lights.size());
    stats.droppedLights=stats.activeLights-stats.culledLights-stats.selectedLights;
    stats.tileCount=total;
    stats.tileSize=size;
    stats.tileLightReferences=m_References;
    stats.maxLightsPerTile=m_Peak;
    constants.u_LightCount.y=float(size);
    constants.u_LightCount.z=float(cols);
    constants.u_LightCount.w=float(m_Texture->Height());
    return m_Texture;
}
} // namespace Fire2D
