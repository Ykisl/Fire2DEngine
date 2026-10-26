#pragma once

#include "Fire2D/Fire2DExport.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace Fire2D::IO {

// Простой fixed-size worker pool. Задача - std::function<void()>; workers
// драйнят очередь по condition_variable. Используется AsyncManifestLoader'ом
// для параллельного CPU-decode'а (stb_image, lz4 decompression и т.п.).
//
// GL upload остаётся на main thread (он привязан к context'у). Worker'ы
// делают только CPU работу - readbytes, parse, decode → ставят результат
// в main-thread queue.
class FIRE2D_EXPORT ThreadPool {
public:
    using Job = std::function<void()>;

    // workerCount = 0 → авто (std::thread::hardware_concurrency() - 1, min 1).
    explicit ThreadPool(std::size_t workerCount = 0);
    ~ThreadPool();

    ThreadPool(const ThreadPool&)            = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    void Submit(Job job);

    std::size_t WorkerCount() const { return m_Workers.size(); }
    std::size_t PendingJobs() const;

private:
    void WorkerLoop();

    std::vector<std::thread> m_Workers;
    std::queue<Job>          m_Queue;
    mutable std::mutex       m_Mutex;
    std::condition_variable  m_Cv;
    std::atomic<bool>        m_Stop{ false };
};

} // namespace Fire2D::IO
