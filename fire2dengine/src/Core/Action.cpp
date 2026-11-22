#include "Fire2D/Core/Action.h"

#include <atomic>

namespace Fire2D::detail {

std::uint64_t NextActionHandlerId() {
    static std::atomic<std::uint64_t> next{ 1 };
    return next.fetch_add(1, std::memory_order_relaxed);
}

} // namespace Fire2D::detail
