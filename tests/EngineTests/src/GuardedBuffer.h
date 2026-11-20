#pragma once

// Охраняемый буфер для тестов разборщиков (LZ4, JSON): данные лежат вплотную к
// недоступной странице, и чтение или запись хоть на байт за конец роняет тест.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <sys/mman.h>
#  include <unistd.h>
#endif

namespace Test {

// Буфер вплотную к недоступной странице: чтение или запись хоть на байт за конец -
// немедленное падение теста. Без этого чтение декодером пары байт за входом
// (не портит результат) обычный тест не видит.
class GuardedBuffer {
public:
    explicit GuardedBuffer(std::size_t size) : m_Size(size) {
#if defined(_WIN32)
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        const std::size_t page = si.dwPageSize;
#else
        const std::size_t page = std::size_t(sysconf(_SC_PAGESIZE));
#endif
        m_Total = (size + page - 1) / page * page + page;
#if defined(_WIN32)
        m_Base = static_cast<uint8_t*>(VirtualAlloc(nullptr, m_Total, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD old;
        VirtualProtect(m_Base + m_Total - page, page, PAGE_NOACCESS, &old);
#else
        m_Base = static_cast<uint8_t*>(mmap(nullptr, m_Total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        mprotect(m_Base + m_Total - page, page, PROT_NONE);
#endif
        m_Data = m_Base + m_Total - page - size;
    }
    GuardedBuffer(const std::vector<uint8_t>& v) : GuardedBuffer(v.size()) { if (!v.empty()) std::memcpy(m_Data, v.data(), v.size()); }
    ~GuardedBuffer() {
#if defined(_WIN32)
        VirtualFree(m_Base, 0, MEM_RELEASE);
#else
        munmap(m_Base, m_Total);
#endif
    }
    GuardedBuffer(const GuardedBuffer&) = delete;
    GuardedBuffer& operator=(const GuardedBuffer&) = delete;

    uint8_t*                 data()       { return m_Data; }
    std::size_t              size() const { return m_Size; }
    std::span<const uint8_t> span() const { return { m_Data, m_Size }; }
    std::string_view         view() const { return { reinterpret_cast<const char*>(m_Data), m_Size }; }
    bool Equals(const std::vector<uint8_t>& v) const { return v.size() == m_Size && (m_Size == 0 || std::memcmp(m_Data, v.data(), m_Size) == 0); }

private:
    uint8_t*    m_Base  = nullptr;
    uint8_t*    m_Data  = nullptr;
    std::size_t m_Size  = 0;
    std::size_t m_Total = 0;
};

} // namespace Test
