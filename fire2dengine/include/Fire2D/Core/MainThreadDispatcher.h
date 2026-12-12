#pragma once

#include <functional>
#include <mutex>
#include <utility>
#include <vector>

namespace Fire2D::detail {

class MainThreadDispatcher {
public:
    void Post(std::function<void()> task) {
        if (!task) return;
        std::lock_guard lock(m_Mutex);
        m_Tasks.push_back(std::move(task));
    }

    // Не держим mutex во время вызова. Вложенные Post ждут следующего кадра.
    void ExecutePending() {
        std::vector<std::function<void()>> tasks;
        {
            std::lock_guard lock(m_Mutex);
            tasks.swap(m_Tasks);
        }
        for (auto& task : tasks) task();
    }

private:
    std::mutex m_Mutex;
    std::vector<std::function<void()>> m_Tasks;
};

} // namespace Fire2D::detail
