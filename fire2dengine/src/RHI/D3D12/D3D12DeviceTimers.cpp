#include "D3D12Device.h"

#include "Fire2D/Core/Log.h"

namespace Fire2D::RHI::D3D12 {

// Время на GPU: метка времени (EndQuery TIMESTAMP) в начале и конце отрезка.
// У каждого слота кадра в полёте - своя часть кучи запросов и readback-буфера:
// Present разрешает запросы кадра в readback (ResolveQueryData в том же списке),
// BeginFrame - после fence слота (GPU кадр закончил) - читает и пересчитывает в
// миллисекунды частотой очереди.

void D3D12Device::InitTimers() {
    if (FAILED(m_Queue->GetTimestampFrequency(&m_TimerFrequency)) || m_TimerFrequency == 0) return;
    D3D12_QUERY_HEAP_DESC qd{};
    qd.Type  = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    qd.Count = kTimerQueriesPerFrame * kFramesInFlight;
    if (FAILED(m_Device->CreateQueryHeap(&qd, __uuidof(ID3D12QueryHeap), reinterpret_cast<void**>(m_TimerHeap.Put())))) {
        m_TimerHeap.Reset();
        return;
    }
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = uint64_t(qd.Count) * sizeof(uint64_t); rd.Height = 1; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(m_Device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST,
                                                 nullptr, __uuidof(ID3D12Resource),
                                                 reinterpret_cast<void**>(m_TimerReadback.Put())))) {
        m_TimerHeap.Reset();
        m_TimerReadback.Reset();
    }
}

void D3D12Device::BeginGpuTimer(const char* name) {
    if (!m_TimerHeap || m_DeviceLost) return;
    const uint32_t slot = m_FrameIndex;
    auto& scopes = m_TimerScopes[slot];
    // Каждый открытый отрезок держит место под свою конечную метку.
    if (m_TimerQueries[slot] + 2 * uint32_t(m_TimerStack.size() + 1) > kTimerQueriesPerFrame) {
        m_TimerStack.push_back(UINT32_MAX);   // переполнение кадра - отрезок без времени
        return;
    }
    const uint32_t q = m_TimerQueries[slot]++;
    m_List->EndQuery(m_TimerHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * kTimerQueriesPerFrame + q);
    GpuTimerScope s;
    s.name  = name ? name : "";
    s.depth = uint32_t(m_TimerStack.size());
    s.begin = q;
    scopes.push_back(std::move(s));
    m_TimerStack.push_back(uint32_t(scopes.size() - 1));
}

void D3D12Device::EndGpuTimer() {
    if (m_TimerStack.empty()) return;
    const uint32_t index = m_TimerStack.back();
    m_TimerStack.pop_back();
    if (index == UINT32_MAX || !m_TimerHeap || m_DeviceLost) return;
    const uint32_t slot = m_FrameIndex;
    auto& scopes = m_TimerScopes[slot];
    if (index >= scopes.size() || m_TimerQueries[slot] >= kTimerQueriesPerFrame) return;
    const uint32_t q = m_TimerQueries[slot]++;
    m_List->EndQuery(m_TimerHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * kTimerQueriesPerFrame + q);
    scopes[index].end = q;
}

void D3D12Device::ResolveTimers() {
    const uint32_t slot = m_FrameIndex;
    // Отрезки, не закрытые к Present, - без времени (закроются уже в другом кадре).
    m_TimerStack.clear();
    if (!m_TimerHeap || m_TimerQueries[slot] == 0) return;
    const uint32_t base = slot * kTimerQueriesPerFrame;
    m_List->ResolveQueryData(m_TimerHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, base, m_TimerQueries[slot],
                             m_TimerReadback.Get(), uint64_t(base) * sizeof(uint64_t));
}

void D3D12Device::CollectTimers(uint32_t slot) {
    auto& scopes = m_TimerScopes[slot];
    const uint32_t count = m_TimerQueries[slot];
    m_TimerQueries[slot] = 0;
    if (!m_TimerReadback || scopes.empty() || count == 0) {
        scopes.clear();
        return;
    }
    const uint32_t base = slot * kTimerQueriesPerFrame;
    D3D12_RANGE range{ std::size_t(base) * sizeof(uint64_t), std::size_t(base + count) * sizeof(uint64_t) };
    void* mapped = nullptr;
    if (SUCCEEDED(m_TimerReadback->Map(0, &range, &mapped)) && mapped) {
        const uint64_t* ticks = static_cast<const uint64_t*>(mapped) + base;
        m_TimerResults.clear();
        const double toMs = 1000.0 / double(m_TimerFrequency);
        for (const GpuTimerScope& s : scopes) {
            if (s.end == UINT32_MAX || s.end >= count || s.begin >= count) continue;
            const uint64_t a = ticks[s.begin], b = ticks[s.end];
            m_TimerResults.push_back({ s.name, s.depth, b >= a ? double(b - a) * toMs : 0.0 });
        }
        D3D12_RANGE none{ 0, 0 };
        m_TimerReadback->Unmap(0, &none);
        m_TimerFresh = true;
    }
    scopes.clear();
}

bool D3D12Device::ReadGpuTimings(std::vector<GpuTiming>& out) {
    if (!m_TimerFresh) return false;
    out = m_TimerResults;
    m_TimerFresh = false;
    return true;
}

} // namespace Fire2D::RHI::D3D12
