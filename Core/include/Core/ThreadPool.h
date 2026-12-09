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
                // Leave 1 core for main/OpenGL thread
                numThreads = (hw > 1) ? (hw - 1) : 1;
            }

            m_workers.reserve(numThreads);
            for (size_t i = 0; i < numThreads; ++i)
            {
                m_workers.emplace_back([this, i]() { workerLoop(i); });
            }
        }

        /**
         * @brief Stops all worker threads and waits for them to exit.
         */
        ~ThreadPool()
        {
            {
                /**
                 * @brief Executes the lock operation.
                 * @param m_mutex Parameter value.
                 * @return Result value.
                 */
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
         * @brief Returns the number of worker threads in the pool.
         * @return Worker thread count.
         */
        size_t GetThreadCount() const { return m_workers.size(); }

        // Splits [0, itemCount) across worker threads
        /**
         * @brief Executes a function over a range of items in parallel.
         * @param itemCount Total number of items to process.
         * @param fn Callback invoked with the worker index, start index, and end index.
         */
        void ParallelFor(size_t itemCount, const std::function<void(size_t workerIdx, size_t start, size_t end)>& fn)
        {
            if (itemCount == 0) return;

            // Fall back to main thread for small workloads
            if (m_workers.empty() || itemCount < 2048)
            {
              /**
               * @brief Executes the fn operation.
               * @param itemCount Parameter value.
               * @return Result value.
               */
                fn(0, 0, itemCount);
                return;
            }

            {
                /**
                 * @brief Executes the lock operation.
                 * @param m_mutex Parameter value.
                 * @return Result value.
                 */
                std::lock_guard<std::mutex> lock(m_mutex);
                m_currentTask = &fn;
                m_itemCount = itemCount;
                m_activeWorkers = m_workers.size();
                ++m_generation;
            }

            m_cvStart.notify_all();

            /**
             * @brief Executes the lock operation.
             * @param m_mutex Parameter value.
             * @return Result value.
             */
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cvDone.wait(lock, [this]() { return m_activeWorkers == 0; });
            m_currentTask = nullptr;
        }

    private:
        /**
         * @brief Runs the worker loop for a single thread.
         * @param workerIdx Index of the worker thread.
         */
        void workerLoop(size_t workerIdx)
        {
            size_t lastGen = 0;
            while (true)
            {
                /**
                 * @brief Executes the lock operation.
                 * @param m_mutex Parameter value.
                 * @return Result value.
                 */
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cvStart.wait(lock, [this, lastGen]() { return m_stop || m_generation != lastGen; });

                if (m_stop) return;

                lastGen = m_generation;
                size_t total = m_itemCount;
                size_t numWorkers = m_workers.size();
                auto task = *m_currentTask;
                lock.unlock();

                size_t chunk = (total + numWorkers - 1) / numWorkers;
                size_t start = workerIdx * chunk;
                size_t end = std::min(start + chunk, total);

                if (start < end)
                  /**
                   * @brief Executes the task operation.
                   * @param workerIdx Parameter value.
                   * @param start Parameter value.
                   * @param end Parameter value.
                   * @return Result value.
                   */
                    task(workerIdx, start, end);

                lock.lock();
                if (--m_activeWorkers == 0)
                    m_cvDone.notify_one();
            }
        }

        std::vector<std::thread> m_workers;
        std::mutex m_mutex;
        std::condition_variable m_cvStart;
        std::condition_variable m_cvDone;

        const std::function<void(size_t, size_t, size_t)>* m_currentTask = nullptr;
        size_t m_itemCount = 0;
        size_t m_generation = 0;
        size_t m_activeWorkers = 0;
        bool m_stop = false;
    };
}