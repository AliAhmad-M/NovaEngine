#pragma once
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <atomic>
#include <algorithm>

namespace Nova
{
    /**
     * @brief Executes work items in parallel across a pool of worker threads.
     */
    class ThreadPool
    {
    public:
        /**
         * @brief Constructs a thread pool with the requested number of worker threads.
         * @param numThreads Number of worker threads to create, or 0 to auto-select.
         */
        explicit ThreadPool(size_t numThreads = 0)
        {
            if (numThreads == 0)
            {
                unsigned int hw = std::thread::hardware_concurrency();
                numThreads = (hw > 0) ? static_cast<size_t>(hw) : 1;
            }

            m_totalThreads = std::max<size_t>(1, numThreads);

            // Calling thread acts as worker 0; spawn (m_totalThreads - 1) background workers
            const size_t bgWorkers = m_totalThreads - 1;
            m_workers.reserve(bgWorkers);
            for (size_t i = 0; i < bgWorkers; ++i)
            {
                m_workers.emplace_back([this, workerIdx = i + 1]() { workerLoop(workerIdx); });
            }
        }

        /**
         * @brief Stops all worker threads and waits for them to exit.
         */
        ~ThreadPool()
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_stop = true;
            }
            m_cvStart.notify_all();
            for (auto& t : m_workers)
            {
                if (t.joinable()) t.join();
            }
        }

        /**
         * @brief Returns the total number of participating threads (including the calling thread).
         * @return Participating thread count.
         */
        size_t GetThreadCount() const { return m_totalThreads; }

        /**
         * @brief Executes a function over a range of items in parallel.
         * @param itemCount Total number of items to process.
         * @param fn Callback invoked with the worker index, start index, and end index.
         * @param minParallelItems Minimum item count required to dispatch across worker threads.
         * @return Number of participating workers that were invoked (1 when executed serially).
         */
        size_t ParallelFor(
            size_t itemCount,
            const std::function<void(size_t workerIdx, size_t start, size_t end)>& fn,
            size_t minParallelItems = 2048)
        {
            if (itemCount == 0) return 0;

            // Fall back to main thread for small workloads or single-threaded pools
            if (m_workers.empty() || itemCount < minParallelItems)
            {
                fn(0, 0, itemCount);
                return 1;
            }

            const size_t activeThreads = std::min(m_totalThreads, itemCount);
            const size_t bgCount = activeThreads - 1;
            const size_t chunk = (itemCount + activeThreads - 1) / activeThreads;

            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_currentTask = &fn;
                m_currentWorkerTask = nullptr;
                m_itemCount = itemCount;
                m_chunkSize = chunk;
                m_dispatchThreads = activeThreads;
                m_activeWorkers.store(bgCount, std::memory_order_release);
                ++m_generation;
            }

            m_cvStart.notify_all();

            // Calling thread executes worker 0's slice immediately
            const size_t mainEnd = std::min(chunk, itemCount);
            if (mainEnd > 0)
                fn(0, 0, mainEnd);

            waitForWorkers();
            m_currentTask = nullptr;
            return activeThreads;
        }

        /**
         * @brief Invokes a callback once per participating worker index in parallel.
         * @param workerCount Number of worker indices [0, workerCount) to execute.
         * @param fn Callback invoked with each worker index.
         */
        void RunPerWorker(size_t workerCount, const std::function<void(size_t workerIdx)>& fn)
        {
            if (workerCount == 0) return;

            const size_t activeThreads = std::min(workerCount, m_totalThreads);
            if (m_workers.empty() || activeThreads <= 1)
            {
                for (size_t i = 0; i < workerCount; ++i)
                    fn(i);
                return;
            }

            const size_t bgCount = activeThreads - 1;

            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_currentTask = nullptr;
                m_currentWorkerTask = &fn;
                m_itemCount = workerCount;
                m_chunkSize = 0;
                m_dispatchThreads = activeThreads;
                m_activeWorkers.store(bgCount, std::memory_order_release);
                ++m_generation;
            }

            m_cvStart.notify_all();

            // Calling thread executes worker 0 (and any strided extras if workerCount > m_totalThreads)
            for (size_t i = 0; i < workerCount; i += activeThreads)
                fn(i);

            waitForWorkers();
            m_currentWorkerTask = nullptr;
        }

    private:
        void waitForWorkers()
        {
            if (m_activeWorkers.load(std::memory_order_acquire) != 0)
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cvDone.wait(lock, [this]() {
                    return m_activeWorkers.load(std::memory_order_acquire) == 0;
                });
            }
        }

        /**
         * @brief Runs the worker loop for a single background thread.
         * @param workerIdx Index of the worker thread (1-based; 0 is the calling thread).
         */
        void workerLoop(size_t workerIdx)
        {
            size_t lastGen = 0;
            while (true)
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cvStart.wait(lock, [this, lastGen]() { return m_stop || m_generation != lastGen; });

                if (m_stop) return;

                lastGen = m_generation;
                const size_t dispatchThreads = m_dispatchThreads;
                const size_t total = m_itemCount;
                const size_t chunk = m_chunkSize;
                const auto* rangeTask = m_currentTask;
                const auto* workerTask = m_currentWorkerTask;
                lock.unlock();

                if (workerIdx < dispatchThreads)
                {
                    if (rangeTask)
                    {
                        const size_t start = workerIdx * chunk;
                        const size_t end = std::min(start + chunk, total);
                        if (start < end)
                            (*rangeTask)(workerIdx, start, end);
                    }
                    else if (workerTask)
                    {
                        for (size_t i = workerIdx; i < total; i += dispatchThreads)
                            (*workerTask)(i);
                    }

                    if (m_activeWorkers.fetch_sub(1, std::memory_order_acq_rel) == 1)
                    {
                        std::lock_guard<std::mutex> doneLock(m_mutex);
                        m_cvDone.notify_one();
                    }
                }
            }
        }

        std::vector<std::thread> m_workers;
        size_t m_totalThreads = 1;
        std::mutex m_mutex;
        std::condition_variable m_cvStart;
        std::condition_variable m_cvDone;

        const std::function<void(size_t, size_t, size_t)>* m_currentTask = nullptr;
        const std::function<void(size_t)>* m_currentWorkerTask = nullptr;
        size_t m_itemCount = 0;
        size_t m_chunkSize = 0;
        size_t m_dispatchThreads = 0;
        size_t m_generation = 0;
        std::atomic<size_t> m_activeWorkers{ 0 };
        bool m_stop = false;
    };
}