#pragma once
#include "Fire2D/Graphics/Texture.h"
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace Fire2D::Graphics {

// FENV stores linear top-down pixels, SH, two complete GGX chains and the
// split-sum lookup. Baking and validation require no device or asset manager.
struct FIRE2D_EXPORT PreparedEnvironment {
    static constexpr uint32_t Version=1;
    static constexpr uint64_t MaxFileSize=128ull*1024*1024*8+2*1024*1024;
    using Progress=std::function<bool(unsigned)>;
    static bool IsPacked(std::span<const uint8_t> bytes);
    static uint64_t Key(std::span<const uint8_t> source,const TextureOptions& options);
    bool Bake(std::vector<uint8_t> source,const TextureOptions& options,std::string& error,
              const Progress& progress={});
    bool Read(std::vector<uint8_t> bytes,std::string& error,uint64_t expectedKey=0);
    const std::vector<uint8_t>& Bytes() const { return base.storage; }
    std::vector<uint8_t> TakeBytes() && { return std::move(base.storage); }
    // Render thread only. A failed upload never changes the previous texture.
    std::shared_ptr<Texture> Upload(const std::shared_ptr<Texture>& previous={}) const;
    static std::shared_ptr<Texture> Placeholder();
private:
    IO::TextureData base;
    IO::TextureData filtered[2],lut;
    std::array<Math::Vec3,9> coefficients{};
    TextureOptions options;
};
}
