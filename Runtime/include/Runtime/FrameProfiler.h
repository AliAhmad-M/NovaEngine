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
        void Init();

        /** @brief Ends any active GPU timer query and deletes all allocated OpenGL query objects. */
        void Shutdown();


        /** @brief Marks the start of a new frame and finalizes timing metrics for the previous frame. */
        void BeginFrame();

        /** @brief Records the elapsed CPU time for the current frame prior to buffer presentation. */
        void MarkSubmitDone();

        /** @brief Begins an asynchronous OpenGL elapsed-time query for the current frame. */
        void BeginGpu();

        /** @brief Ends the currently active OpenGL elapsed-time query and advances the ring buffer write index. */
        void EndGpu();

        /** @brief Retrieves the most recently completed frame timing sample. */
        const FrameSample& GetSample() const;

        /** @brief Gets the total wall-clock time of the last completed frame in milliseconds. */
        float GetFrameMs() const;

        /** @brief Gets the total frames per second computed as 1000 / time of last frame in ms */
        float GetFps() const;

        /** @brief Gets the CPU execution time of the last completed frame in milliseconds. */
        float GetCpuMs() const;

        /** @brief Gets the most recent resolved GPU execution time in milliseconds. */
        float GetGpuMs() const;

    private:
        using Clock = std::chrono::steady_clock;
        using Ms = std::chrono::duration<double, std::milli>;

        static constexpr int kQueries = 6;

        void pollGpu();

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