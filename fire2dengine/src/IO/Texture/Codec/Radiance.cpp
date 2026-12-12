#include <Fire2D/IO/Texture/Codec/Radiance.h>
#include <Fire2D/IO/Texture/Codec/Bc6h.h>

#include <array>
#include <cmath>
#include <cstring>
#include <sstream>
#include <string_view>

namespace Fire2D::IO {
namespace {
using Pixel = std::array<uint8_t,4>;

struct Reader {
    const uint8_t* data;
    size_t left;

    bool Line(std::string_view& line) {
        const auto* end=static_cast<const uint8_t*>(std::memchr(data,'\n',std::min(left,size_t(8192))));
        if (!end) return false;
        line={reinterpret_cast<const char*>(data),size_t(end-data)};
        left-=line.size()+1;
        data=end+1;
        if (line.ends_with('\r')) line.remove_suffix(1);
        return true;
    }

    bool Scanline(std::vector<Pixel>& row) {
        if (left<4) return false;
        const size_t width=row.size();
        if (width>=8 && width<=32767 && data[0]==2 && data[1]==2 && !(data[2]&128)) {
            if ((size_t(data[2])<<8 | data[3])!=width) return false;
            data+=4;
            left-=4;
            // Each of the four channels has its own literal and repeat packets.
            for (int c=0;c<4;++c) {
                size_t x=0;
                while (x<width) {
                    if (left<2) return false;
                    const unsigned code=*data++;
                    --left;
                    const bool repeat=code>128;
                    const size_t count=repeat ? code-128 : code;
                    const size_t bytes=repeat ? 1 : count;
                    if (!count || count>width-x || bytes>left) return false;
                    for (size_t i=0;i<count;++i) row[x++][c]=data[repeat ? 0 : i];
                    data+=bytes;
                    left-=bytes;
                }
            }
        } else {
            // Flat RGBE and old-style (1,1,1,n) run lengths.
            unsigned shift=0;
            size_t x=0;
            while (x<width) {
                if (left<4) return false;
                if (data[0]==1 && data[1]==1 && data[2]==1) {
                    if (!x || shift>=32) return false;
                    const uint64_t count=uint64_t(data[3])<<shift;
                    if (count>width-x) return false;
                    const auto last=row[x-1];
                    std::fill_n(row.begin()+x,count,last);
                    x+=count;
                    shift+=8;
                } else {
                    std::memcpy(row[x++].data(),data,4);
                    shift=0;
                }
                data+=4;
                left-=4;
            }
        }
        return true;
    }
};
}

bool IsRadiance(const void* bytes,size_t size) {
    if (!bytes) return false;
    const std::string_view data(static_cast<const char*>(bytes),size);
    return data.starts_with("#?RADIANCE") || data.starts_with("#?RGBE");
}

bool DecodeRadiance(const void* bytes,size_t size,TextureData& out,std::string* error,size_t prefix,size_t tailReserve) {
    auto fail=[&](const char* reason) { if (error) *error=reason; return false; };
    Reader reader{static_cast<const uint8_t*>(bytes),size};
    std::string_view line;
    if (!bytes || !reader.Line(line) || (line!="#?RADIANCE" && line!="#?RGBE"))
        return fail("Invalid Radiance HDR signature");
    bool format=false;
    for (;;) {
        if (size-reader.left>65536 || !reader.Line(line)) return fail("Invalid HDR header");
        if (line.empty()) break;
        if (line.starts_with("FORMAT=")) {
            if (line!="FORMAT=32-bit_rle_rgbe") return fail("Only Radiance RGBE is supported");
            format=true;
        }
    }
    if (!format || !reader.Line(line)) return fail("Missing RGBE format or resolution");
    std::istringstream sizes{std::string(line)};
    std::string major,minor,extra;
    int rows=0,cols=0;
    auto axis=[](const std::string& s) { return s=="+X" || s=="-X" || s=="+Y" || s=="-Y"; };
    if (!(sizes>>major>>rows>>minor>>cols) || sizes>>extra || !axis(major) || !axis(minor) ||
        major[1]==minor[1] || rows<1 || cols<1 || rows>32768 || cols>32768 ||
        uint64_t(rows)*cols>128u*1024*1024 || reader.left<size_t(rows)*4)
        return fail("Invalid, truncated or oversized HDR image");

    // Validate packet lengths before allocating a potentially large output.
    std::vector<Pixel> row(cols);
    auto check=reader;
    for (int y=0;y<rows;++y) if (!check.Scanline(row)) return fail("Invalid HDR scanline");
    const bool vertical=major[1]=='Y';
    TextureData result;
    result.width=vertical ? cols : rows;
    result.height=vertical ? rows : cols;
    result.format=TextureFormat::RGBA16F;
    result.mipCount=1;
    const size_t bytesRequired=result.LevelBytes(0);
    if (prefix>result.storage.max_size()-bytesRequired ||
        tailReserve>result.storage.max_size()-prefix-bytesRequired) return fail("HDR storage overflow");
    result.dataOffset=prefix;
    result.storage.reserve(prefix+bytesRequired+tailReserve);
    result.storage.resize(prefix+bytesRequired);
    const bool flipX=(vertical ? minor : major)[0]=='-';
    const bool flipY=(vertical ? major : minor)[0]=='+';
    for (int i=0;i<rows;++i) {
        if (!reader.Scanline(row)) return fail("Invalid HDR scanline");
        for (int j=0;j<cols;++j) {
            uint32_t x=vertical ? j : i, y=vertical ? i : j;
            if (flipX) x=result.width-1-x;
            if (flipY) y=result.height-1-y;
            const auto& pixel=row[j];
            const float scale=pixel[3] ? std::ldexp(1.f,int(pixel[3])-136) : 0.f;
            uint16_t rgba[]{0,0,0,0x3c00};
            for (int c=0;c<3;++c) rgba[c]=Bc6h::FloatToHalf(pixel[c]*scale);
            std::memcpy(result.storage.data()+prefix+8*(size_t(y)*result.width+x),rgba,8);
        }
    }
    out=std::move(result);
    if (error) error->clear();
    return true;
}
} // namespace Fire2D::IO
