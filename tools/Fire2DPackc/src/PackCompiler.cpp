#include "Fire2D/Tools/PackCompiler.h"
#include "Fire2D/IO/Crc32.h"
#include "Fire2D/IO/Fres/Fres.h"
#include "Fire2D/IO/Compression/Lz4.h"
#include <cstring>
#include <utility>
#include <algorithm>
#include <numeric>
#include <tuple>
#include <unordered_set>
#include <stdexcept>

namespace Fire2D::IO::Pack {
// Попробовать lz4-сжать; если выигрыш < 5% - оставить raw.
StagedEntry StageEntry(AssetFile af, bool forceRaw) {
    if (af.relPath.size()>UINT16_MAX || af.rawData.size()>UINT32_MAX)
        throw std::length_error("FPCK entry exceeds format limits: "+af.relPath+
            " ("+std::to_string(af.rawData.size())+" bytes, path "+std::to_string(af.relPath.size())+" bytes)");
    StagedEntry s;
    s.name    = af.relPath;
    s.rawSize = static_cast<uint32_t>(af.rawData.size());
    s.crc32   = Crc32::Compute(af.rawData.data(), af.rawData.size());

    if (forceRaw || af.rawData.empty() || af.rawData.size()>0x7E000000u) {
        s.codec    = FpckCodec::Raw;
        s.dataBlob = std::move(af.rawData);
        return s;
    }

    namespace Lz4 = Fire2D::IO::Compression::Lz4;
    const std::size_t srcSize = af.rawData.size();
    std::vector<uint8_t> tmp(Lz4::CompressBound(srcSize));
    const std::size_t compressedSize = Lz4::CompressBlock(
        af.rawData.data(), srcSize, tmp.data(), tmp.size(),
        Fire2D::IO::Compression::CompressionLevel::Max);

    const bool worthIt = compressedSize > 0 &&
                         static_cast<double>(compressedSize) < static_cast<double>(srcSize) * 0.95;
    if (!worthIt) {
        s.codec    = FpckCodec::Raw;
        s.dataBlob = std::move(af.rawData);
    } else {
        s.codec = FpckCodec::Lz4;
        tmp.resize(compressedSize);
        s.dataBlob = std::move(tmp);
    }
    return s;
}

// --- Сериализация .fpck blob -------------------------------------------------
//
// Layout:
//   FpckHeader   (32)
//   FpckEntry[N] (32 каждая)
//   StringPool   (UTF-8, plain bytes)
//   DataBlob     (entry blobs последовательно)

std::vector<uint8_t> BuildFpck(const std::vector<StagedEntry>& staged) {
    if (staged.size()>UINT32_MAX) throw std::length_error("Too many FPCK entries");
    // 1. Layout offsets.
    const uint64_t headerOffset = 0;
    const uint64_t tocOffset    = sizeof(FpckHeader);
    const uint64_t tocSize      = staged.size() * sizeof(FpckEntry);

    const uint64_t stringPoolOffset = tocOffset + tocSize;
    uint32_t stringPoolSize = 0;
    std::vector<uint32_t> nameOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        if (staged[i].name.size()>UINT16_MAX || staged[i].name.size()>UINT32_MAX-stringPoolSize ||
            staged[i].dataBlob.size()>UINT32_MAX)
            throw std::length_error("FPCK entry exceeds format limits: "+staged[i].name);
        nameOffsets[i] = stringPoolSize;
        stringPoolSize += static_cast<uint32_t>(staged[i].name.size());
    }

    const uint64_t dataBlobOffset = stringPoolOffset + stringPoolSize;
    uint64_t totalSize = dataBlobOffset;
    std::vector<uint64_t> entryDataOffsets(staged.size());
    for (std::size_t i = 0; i < staged.size(); ++i) {
        entryDataOffsets[i] = totalSize;
        if (staged[i].dataBlob.size()>UINT64_MAX-totalSize)
            throw std::length_error("FPCK size overflow");
        totalSize += staged[i].dataBlob.size();
    }

    // 2. Allocate + write.
    if (totalSize>SIZE_MAX) throw std::length_error("FPCK too large for host");
    std::vector<uint8_t> blob(totalSize, 0);

    FpckHeader header{};
    std::memcpy(header.magic, kFpckBinaryMagic, 4);
    header.version          = kFpckBinaryVersion;
    header.flags            = 0;
    header.entryCount       = static_cast<uint32_t>(staged.size());
    header.stringPoolOffset = stringPoolOffset;
    header.stringPoolSize   = stringPoolSize;
    std::memcpy(blob.data() + headerOffset, &header, sizeof(header));

    for (std::size_t i = 0; i < staged.size(); ++i) {
        FpckEntry e{};
        e.nameOffset     = nameOffsets[i];
        e.nameLen        = static_cast<uint16_t>(staged[i].name.size());
        e.codec          = staged[i].codec;
        e.crc32          = staged[i].crc32;
        e.rawSize        = staged[i].rawSize;
        e.dataOffset     = entryDataOffsets[i];
        e.compressedSize = static_cast<uint32_t>(staged[i].dataBlob.size());
        std::memcpy(blob.data() + tocOffset + i * sizeof(FpckEntry),
                    &e, sizeof(FpckEntry));
    }

    for (std::size_t i = 0; i < staged.size(); ++i) {
        std::memcpy(blob.data() + stringPoolOffset + nameOffsets[i],
                    staged[i].name.data(), staged[i].name.size());
    }

    for (std::size_t i = 0; i < staged.size(); ++i) {
        if (!staged[i].dataBlob.empty()) std::memcpy(blob.data() + entryDataOffsets[i],
                    staged[i].dataBlob.data(), staged[i].dataBlob.size());
    }

    return blob;
}


namespace {
void CheckName(const std::string& path) {
    if (path.empty() || path.size()>UINT16_MAX || path.find('\0')!=path.npos)
        throw std::length_error("Invalid FRES name ("+std::to_string(path.size())+" bytes): "+path);
}
void AddSize(uint64_t& total,uint64_t bytes) {
    if (bytes>UINT64_MAX-total) throw std::length_error("Package size overflow");
    total+=bytes;
}
}

PackPlan PlanPacks(const std::vector<EntrySpec>& entries,uint64_t inlineLimit,uint64_t packLimit) {
    if (entries.empty() || entries.size()>UINT32_MAX || !packLimit)
        throw std::invalid_argument("Invalid package count or size limit");
    PackPlan result;
    std::unordered_set<std::string> paths;
    uint64_t pool=0,fpckSize=sizeof(FpckHeader);
    for (const auto& entry:entries) {
        CheckName(entry.name);
        if (!paths.insert(entry.name).second) throw std::invalid_argument("Duplicate asset: "+entry.name);
        if (entry.storedSize>UINT32_MAX)
            throw std::length_error(entry.name+" ("+std::to_string(entry.storedSize)+" bytes) exceeds FPCK entry limit");
        if (entry.group.empty() || entry.group.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=entry.group.npos)
            throw std::invalid_argument("Invalid pack group: "+entry.group);
        pool+=entry.name.size();
        if (pool>UINT32_MAX) throw std::length_error("FRES path pool exceeds 32 bits");
        AddSize(fpckSize,sizeof(FpckEntry)+entry.name.size()+entry.storedSize);
    }
    const std::string embedded="scene";
    result.inlineSize=sizeof(FresHeader)+sizeof(FresFpckEntry)+uint64_t(entries.size())*sizeof(FresAssetEntry)
                      +embedded.size()+pool;
    AddSize(result.inlineSize,fpckSize);
    std::vector<size_t> order(entries.size());
    std::iota(order.begin(),order.end(),size_t(0));
    result.external=result.inlineSize>inlineLimit || pool+embedded.size()>UINT32_MAX;
    if (!result.external) {
        std::sort(order.begin(),order.end(),[&](size_t a,size_t b){return entries[a].name<entries[b].name;});
        result.parts.push_back({embedded,std::move(order),fpckSize});
        return result;
    }
    std::sort(order.begin(),order.end(),[&](size_t a,size_t b){
        const auto& x=entries[a]; const auto& y=entries[b];
        return std::tie(x.group,x.affinity,x.name)<std::tie(y.group,y.affinity,y.name);
    });
    std::string group;
    size_t number=0;
    for (auto index:order) {
        const auto& entry=entries[index];
        const auto bytes=sizeof(FpckEntry)+entry.name.size()+entry.storedSize;
        if (group!=entry.group || result.parts.back().size>packLimit ||
            bytes>packLimit-result.parts.back().size) {
            if (group!=entry.group) {group=entry.group;number=0;}
            if (result.parts.size()>UINT16_MAX) throw std::length_error("Too many external FPCK files");
            auto suffix=std::to_string(number++);
            auto name=group+"-"+std::string(suffix.size()<3 ? 3-suffix.size() : 0,'0')+suffix+".fpck";
            CheckName(name);
            pool+=name.size();
            if (pool>UINT32_MAX) throw std::length_error("FRES name pool exceeds 32 bits");
            result.parts.push_back({std::move(name),{},sizeof(FpckHeader)});
        }
        auto& part=result.parts.back();
        part.indices.push_back(index);
        part.size+=bytes;
        part.oversized=part.size>packLimit;
    }
    return result;
}

std::vector<uint8_t> BuildFresIndex(const std::vector<PackIndex>& packs,std::span<const uint8_t> inlinePack) {
    const bool embedded=!inlinePack.empty();
    if (packs.empty() || packs.size()>uint64_t(UINT16_MAX)+1 ||
        (embedded && (packs.size()!=1 || packs[0].size!=inlinePack.size())))
        throw std::invalid_argument("Invalid FRES pack count or inline size");
    uint64_t pool=0,count=0;
    std::unordered_set<std::string> names,assets;
    auto reserve=[&](const std::string& name,auto& seen){
        CheckName(name);
        if (!seen.insert(name).second) throw std::invalid_argument("Duplicate FRES path: "+name);
        pool+=name.size();
        if (pool>UINT32_MAX) throw std::length_error("FRES name pool exceeds 32 bits");
    };
    for (const auto& pack:packs) {
        reserve(pack.name,names);
        if (pack.paths.size()>UINT32_MAX-count) throw std::length_error("Too many FRES assets");
        count+=pack.paths.size();
        for (const auto& path:pack.paths) reserve(path,assets);
    }
    FresHeader header{};
    std::memcpy(header.magic,kFresBinaryMagic,4);
    header.version=kFresBinaryVersion;
    header.fpckCount=uint32_t(packs.size());
    header.assetCount=uint32_t(count);
    header.stringPoolSize=uint32_t(pool);
    const uint64_t table=sizeof(header)+uint64_t(packs.size())*sizeof(FresFpckEntry);
    header.stringPoolOffset=table+count*sizeof(FresAssetEntry);
    const uint64_t end=header.stringPoolOffset+pool;
    if (end>SIZE_MAX || inlinePack.size()>SIZE_MAX-end) throw std::length_error("FRES too large for host");
    std::vector<uint8_t> out(end+inlinePack.size());
    std::memcpy(out.data(),&header,sizeof(header));
    uint32_t offset=0;
    auto store=[&](auto& record,const std::string& name){
        record.nameOffset=offset;
        record.nameLen=uint16_t(name.size());
        std::memcpy(out.data()+header.stringPoolOffset+offset,name.data(),name.size());
        offset+=record.nameLen;
    };
    size_t global=0;
    for (size_t i=0;i<packs.size();++i) {
        const auto& pack=packs[i];
        FresFpckEntry fp{};
        store(fp,pack.name);
        fp.flags=uint16_t(embedded ? FresFpckFlags::Inline : FresFpckFlags::External);
        fp.crc32=pack.crc32;
        fp.fileOffset=embedded ? end : 0;
        fp.fileSize=pack.size;
        std::memcpy(out.data()+sizeof(header)+i*sizeof(fp),&fp,sizeof(fp));
        for (size_t j=0;j<pack.paths.size();++j) {
            FresAssetEntry asset{};
            store(asset,pack.paths[j]);
            asset.fpckIndex=uint16_t(i);
            asset.entryIndex=uint32_t(j);
            std::memcpy(out.data()+table+global++*sizeof(asset),&asset,sizeof(asset));
        }
    }
    if (embedded) std::memcpy(out.data()+end,inlinePack.data(),inlinePack.size());
    return out;
}

std::vector<uint8_t> BuildFres(const std::vector<StagedEntry>& staged,const std::vector<uint8_t>& blob,
                               const std::string& name,bool inlinePack) {
    PackIndex index{name,blob.size(),Crc32::Compute(blob.data(),blob.size()),{}};
    for (const auto& entry:staged) index.paths.push_back(entry.name);
    return BuildFresIndex({index},inlinePack ? std::span<const uint8_t>(blob) : std::span<const uint8_t>{});
}
} // namespace Fire2D::IO::Pack
