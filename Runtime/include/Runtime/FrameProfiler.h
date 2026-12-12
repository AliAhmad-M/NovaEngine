#pragma once
#include <glad/glad.h>

#include <chrono>
#include <cstdint>

namespace Nova
{
    /** @brief Holds timing metrics for a single completed frame. */
    struct FrameSample
    {
        uint64_t frameIndex = 0; // completed frames so far
        float frameMs = 0.0f;    // wall-clock time of the last completed frame
        float cpuMs = 0.0f;      // that frame's start -> just before SwapBuffers
        float gpuMs = 0.0f;      // mean of GPU results that arrived this frame (lags 1-3 frames)
        bool gpuValid = false;   // false on frames where no GPU result arrived
    };

    /** @brief Measures per-frame wall-clock, CPU, and asynchronous OpenGL GPU execution times. */
    class FrameProfiler
    {
    public:
        /** @brief Allocates the OpenGL timer query objects used by the ring buffer. */
        void Init() { glGenQueries(kQueries, m_queries); }

        /** @brief Ends any active GPU timer query and deletes all allocated OpenGL query objects. */
        void Shutdown()
        {
            EndGpu();
            glDeleteQueries(kQueries, m_queries);
        }

        /** @brief Marks the start of a new frame and finalizes timing metrics for the previous frame. */
        void BeginFrame()
        {
            const Clock::time_point now = Clock::now();

            if (m_started)
            {
                m_sample.frameMs = static_cast<float>(Ms(now - m_last).count());
                m_sample.cpuMs = m_cpuThisFrame;
                ++m_sample.frameIndex;
                pollGpu();
            }

            m_last = now;
            m_started = true;
        }

        /** @brief Records the elapsed CPU time for the current frame prior to buffer presentation. */
        void MarkSubmitDone()
        {
            m_cpuThisFrame = static_cast<float>(Ms(Clock::now() - m_last).count());
        }

        /** @brief Begins an asynchronous OpenGL elapsed-time query for the current frame. */
        void BeginGpu()
        {
            // Ring full: skip this frame's GPU sample rather than stall
            if (m_pending[m_write])
                return;

            glBeginQuery(GL_TIME_ELAPSED, m_queries[m_write]);
            m_gpuActive = true;
        }

        /** @brief Ends the currently active OpenGL elapsed-time query and advances the ring buffer write index. */
        void EndGpu()
        {
            if (!m_gpuActive)
                return;

            glEndQuery(GL_TIME_ELAPSED);
            m_pending[m_write] = true;
            m_write = (m_write + 1) % kQueries;
            m_gpuActive = false;
        }

        /** @brief Retrieves the most recently completed frame timing sample. */
        const FrameSample& GetSample() const { return m_sample; }

        /** @brief Gets the total wall-clock time of the last completed frame in milliseconds. */
        float GetFrameMs() const { return m_sample.frameMs; }

        /** @brief Gets the CPU execution time of the last completed frame in milliseconds. */
        float GetCpuMs() const { return m_sample.cpuMs; }

        /** @brief Gets the most recent resolved GPU execution time in milliseconds. */
        float GetGpuMs() const { return m_sample.gpuMs; }

    private:
        using Clock = std::chrono::steady_clock;
        using Ms = std::chrono::duration<double, std::milli>;

        static constexpr int kQueries = 6;

        void pollGpu()
        {
            double sum = 0.0;
            int count = 0;

            while (m_pending[m_read])
            {
                GLint available = 0;
                glGetQueryObjectiv(m_queries[m_read], GL_QUERY_RESULT_AVAILABLE, &available);
                if (!available)
                    break;

                GLuint64 ns = 0;
                glGetQueryObjectui64v(m_queries[m_read], GL_QUERY_RESULT, &ns);

                sum += static_cast<double>(ns) / 1.0e6;
                ++count;

                m_pending[m_read] = false;
                m_read = (m_read + 1) % kQueries;
            }

            m_sample.gpuValid = count > 0;
            if (count > 0)
                m_sample.gpuMs = static_cast<float>(sum / count);
        }

        FrameSample m_sample;

        Clock::time_point m_last{};
        bool m_started = false;
        float m_cpuThisFrame = 0.0f;

        GLuint m_queries[kQueries]{};
        bool m_pending[kQueries]{};
        int m_read = 0;
        int m_write = 0;
        bool m_gpuActive = false;
    };
}