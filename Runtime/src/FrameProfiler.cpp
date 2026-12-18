#include <Runtime/FrameProfiler.h>

using namespace Nova;

void FrameProfiler::pollGpu() 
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

void FrameProfiler::Init() 
{
	glGenQueries(kQueries, m_queries);
}

void FrameProfiler::Shutdown() 
{
    EndGpu();
    glDeleteQueries(kQueries, m_queries);
}

void FrameProfiler::BeginFrame()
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

void FrameProfiler::MarkSubmitDone()
{
    m_cpuThisFrame = static_cast<float>(Ms(Clock::now() - m_last).count());
}

void FrameProfiler::BeginGpu()
{
    // Skip this frame's GPU sample rather than stall
    if (m_pending[m_write])
        return;

    glBeginQuery(GL_TIME_ELAPSED, m_queries[m_write]);
    m_gpuActive = true;
}

void FrameProfiler::EndGpu()
{
    if (!m_gpuActive)
        return;

    glEndQuery(GL_TIME_ELAPSED);
    m_pending[m_write] = true;
    m_write = (m_write + 1) % kQueries;
    m_gpuActive = false;
}

const FrameSample& FrameProfiler::GetSample() const
{
    return m_sample;
}

float FrameProfiler::GetFrameMs() const
{
    return m_sample.frameMs;
}

float FrameProfiler::GetFps() const 
{
    return 1000.0f / m_sample.frameMs;
}

float FrameProfiler::GetCpuMs() const
{
    return m_sample.cpuMs;
}

float FrameProfiler::GetGpuMs() const
{
    return m_sample.gpuMs;
}