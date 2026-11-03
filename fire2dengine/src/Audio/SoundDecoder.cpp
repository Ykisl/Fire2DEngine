#include "Audio/SoundDecoder.h"

#include "Fire2D/Core/Log.h"

#include "qoa.h"
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"   // декларации; реализация - в Fire2DSoundCodec

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace Fire2D {

namespace {

constexpr float kInt16ToFloat = 1.0f / 32767.0f;   // симметрично энкоду тула (x * 32767)

// --- Pcm16: interleaved int16 LE --------------------------------------------
class Pcm16Decoder final : public SoundDecoder {
public:
    explicit Pcm16Decoder(const IO::FsndView& v) : m_Data(v.payload) {
        m_Channels   = v.header.channels;
        m_SampleRate = v.header.sampleRate;
        m_FrameCount = v.header.frameCount;
    }

    uint32_t Read(float* out, uint32_t frames) override {
        const uint64_t left = m_FrameCount - m_Cursor;
        const uint32_t n    = static_cast<uint32_t>(std::min<uint64_t>(frames, left));
        const std::size_t count = static_cast<std::size_t>(n) * m_Channels;
        const uint8_t* src = m_Data + static_cast<std::size_t>(m_Cursor) * m_Channels * 2;
        for (std::size_t i = 0; i < count; ++i) {
            const int16_t s = static_cast<int16_t>(src[i * 2] | (src[i * 2 + 1] << 8));
            out[i] = s * kInt16ToFloat;
        }
        m_Cursor += n;
        return n;
    }

    bool Seek(uint64_t frame) override {
        m_Cursor = std::min(frame, m_FrameCount);
        return true;
    }

private:
    const uint8_t* m_Data;
    uint64_t       m_Cursor = 0;
};

// --- Qoa: кадры по QOA_FRAME_LEN сэмплов, каждый несёт LMS-состояние --------
class QoaDecoder final : public SoundDecoder {
public:
    bool Init(const IO::FsndView& v) {
        m_Data = v.payload;
        m_Size = v.payloadSize;
        if (m_Size > 0x7fffffffu || !qoa_decode_header(m_Data, static_cast<int>(m_Size), &m_Desc)) {
            FIRE2D_ERROR("SoundDecoder: bad QOA payload");
            return false;
        }
        if (m_Desc.channels != v.header.channels || m_Desc.samplerate != v.header.sampleRate ||
            m_Desc.samples != v.header.frameCount) {
            FIRE2D_ERROR("SoundDecoder: QOA payload does not match .fsnd header");
            return false;
        }
        m_Channels   = m_Desc.channels;
        m_SampleRate = m_Desc.samplerate;
        m_FrameCount = m_Desc.samples;
        m_FullFrameBytes = QOA_FRAME_SIZE(m_Channels, QOA_SLICES_PER_FRAME);
        m_Buf.resize(static_cast<std::size_t>(QOA_FRAME_LEN) * m_Channels);
        return Seek(0);
    }

    uint32_t Read(float* out, uint32_t frames) override {
        uint32_t done = 0;
        while (done < frames) {
            if (m_BufPos >= m_BufLen && !DecodeFrame(m_FrameIndex + 1)) break;
            const uint32_t n = std::min(frames - done, m_BufLen - m_BufPos);
            const short* src = m_Buf.data() + static_cast<std::size_t>(m_BufPos) * m_Channels;
            float*       dst = out + static_cast<std::size_t>(done) * m_Channels;
            for (std::size_t i = 0; i < static_cast<std::size_t>(n) * m_Channels; ++i)
                dst[i] = src[i] * kInt16ToFloat;
            m_BufPos += n;
            done     += n;
        }
        return done;
    }

    bool Seek(uint64_t frame) override {
        frame = std::min(frame, m_FrameCount);
        if (frame == m_FrameCount) {               // конец: пустой буфер, дальше кадров нет
            m_FrameIndex = static_cast<uint32_t>((m_FrameCount + QOA_FRAME_LEN - 1) / QOA_FRAME_LEN);
            m_BufLen = m_BufPos = 0;
            return true;
        }
        if (!DecodeFrame(static_cast<uint32_t>(frame / QOA_FRAME_LEN))) return false;
        m_BufPos = static_cast<uint32_t>(frame % QOA_FRAME_LEN);
        return true;
    }

private:
    bool DecodeFrame(uint32_t index) {
        m_FrameIndex = index;
        m_BufLen = m_BufPos = 0;
        const uint64_t offset = 8ull + static_cast<uint64_t>(index) * m_FullFrameBytes;
        if (offset >= m_Size) return false;
        unsigned int len = 0;
        const unsigned int used = qoa_decode_frame(m_Data + offset, static_cast<unsigned int>(m_Size - offset),
                                                   &m_Desc, m_Buf.data(), &len);
        if (!used || !len) return false;
        m_BufLen = len;
        return true;
    }

    const uint8_t*     m_Data = nullptr;
    std::size_t        m_Size = 0;
    qoa_desc           m_Desc{};
    uint32_t           m_FullFrameBytes = 0;
    std::vector<short> m_Buf;            // один декодированный кадр
    uint32_t           m_FrameIndex = 0; // кадр, лежащий в m_Buf
    uint32_t           m_BufLen = 0;
    uint32_t           m_BufPos = 0;
};

// --- Vorbis: stb_vorbis поверх .ogg в памяти ---------------------------------
class VorbisDecoder final : public SoundDecoder {
public:
    ~VorbisDecoder() override { if (m_Vorbis) stb_vorbis_close(m_Vorbis); }

    bool Init(const IO::FsndView& v) {
        if (v.payloadSize > 0x7fffffffu) return false;
        int err = 0;
        m_Vorbis = stb_vorbis_open_memory(v.payload, static_cast<int>(v.payloadSize), &err, nullptr);
        if (!m_Vorbis) {
            FIRE2D_ERROR("SoundDecoder: bad Vorbis payload (stb_vorbis error " + std::to_string(err) + ")");
            return false;
        }
        const stb_vorbis_info info = stb_vorbis_get_info(m_Vorbis);
        if (static_cast<uint32_t>(info.channels) != v.header.channels ||
            info.sample_rate != v.header.sampleRate) {
            FIRE2D_ERROR("SoundDecoder: Vorbis payload does not match .fsnd header");
            return false;
        }
        m_Channels   = v.header.channels;
        m_SampleRate = v.header.sampleRate;
        m_FrameCount = v.header.frameCount;
        return true;
    }

    uint32_t Read(float* out, uint32_t frames) override {
        if (m_Cursor >= m_FrameCount) return 0;
        const uint32_t want = static_cast<uint32_t>(std::min<uint64_t>(frames, m_FrameCount - m_Cursor));
        uint32_t done = 0;
        while (done < want) {
            const int got = stb_vorbis_get_samples_float_interleaved(
                m_Vorbis, static_cast<int>(m_Channels), out + static_cast<std::size_t>(done) * m_Channels,
                static_cast<int>((want - done) * m_Channels));
            if (got <= 0) break;
            done += static_cast<uint32_t>(got);
        }
        m_Cursor += done;
        return done;
    }

    bool Seek(uint64_t frame) override {
        frame = std::min(frame, m_FrameCount);
        m_Cursor = frame;
        if (frame == m_FrameCount) return true;
        return stb_vorbis_seek(m_Vorbis, static_cast<unsigned int>(frame)) != 0;
    }

private:
    stb_vorbis* m_Vorbis = nullptr;
    uint64_t    m_Cursor = 0;
};

} // namespace

std::unique_ptr<SoundDecoder> SoundDecoder::Create(const IO::FsndView& view) {
    switch (view.header.codec) {
        case IO::SoundCodec::Pcm16:
            return std::make_unique<Pcm16Decoder>(view);
        case IO::SoundCodec::Qoa: {
            auto d = std::make_unique<QoaDecoder>();
            if (!d->Init(view)) return nullptr;
            return d;
        }
        case IO::SoundCodec::Vorbis: {
            auto d = std::make_unique<VorbisDecoder>();
            if (!d->Init(view)) return nullptr;
            return d;
        }
    }
    return nullptr;
}

} // namespace Fire2D
