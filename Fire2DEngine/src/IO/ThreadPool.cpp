#include "Fire2D/IO/ThreadPool.h"

#include <algorithm>

namespace Fire2D::IO {

ThreadPool::ThreadPool(std::size_t workerCount) {
    if (workerCount == 0) {
        const unsigned hw = std::thread::hardware_concurrency();
        // -1 чтобы оставить main thread не задушенным; min 1.
        workerCount = hw > 1 ? hw - 1 : 1;
    }
    m_Workers.reserve(workerCount);
    for (std::size_t i = 0; i < workerCount; ++i) {
        m_Workers.emplace_back([this]{ WorkerLoop(); });
    }
}

ThreadPool::~ThreadPool() {
    {
        std::lock_guard lk(m_Mutex);
        m_Stop = true;
    }
    m_Cv.notify_all();
    for (auto& t : m_Workers) {
        if (t.joinable()) t.join();
    }
}

void ThreadPool::Submit(Job job) {
    {
        std::lock_guard lk(m_Mutex);
        m_Queue.push(std::move(job));
    }
    m_Cv.notify_one();
}

std::size_t ThreadPool::PendingJobs() const {
    std::lock_guard lk(m_Mutex);
    return m_Queue.size();
}

void ThreadPool::WorkerLoop() {
    while (true) {
        Job job;
        {
            std::unique_lock lk(m_Mutex);
            m_Cv.wait(lk, [this]{ return m_Stop || !m_Queue.empty(); });
            if (m_Stop && m_Queue.empty()) return;
            job = std::move(m_Queue.front());
            m_Queue.pop();
        }
        try {
            job();
        } catch (...) {
            // Worker не должен умирать от exception в job - лог уже идёт
            // через AsyncManifestLoader.
        }
    }
}

} // namespace Fire2D::IO
