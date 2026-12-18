#include <Graphics/Systems/SpriteSystem2D.h>
#include <Core/Services.h>
#include <Core/Utilities/Matrix4x4.h>
#include <Core/Debug.h>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

using namespace Nova;

static constexpr float CAMERA_MARGIN = 32.0f;

// Largest expected world space Y
static constexpr float MAX_Y_RANGE = 100000.0f;
static constexpr float INV_MAX_Y_RANGE = 1.0f / MAX_Y_RANGE;
static constexpr uint32_t WHITE_PACKED = 0xFFFFFFFFu;
static constexpr size_t PARALLEL_SPRITE_THRESHOLD = 2048;

SpriteSystem2D::SpriteSystem2D()
{
    m_windowRef = Services::Fetch<Window>();
    m_rendererRef = Services::Fetch<Renderer>();
    m_ecsRef = Services::Fetch<ECS>();
    m_camera2DRef = Services::Has<Camera2D>() ? Services::Fetch<Camera2D>() : nullptr;
    m_threadPoolRef = Services::Has<ThreadPool>() ? Services::Fetch<ThreadPool>() : nullptr;

    const size_t numWorkers = m_threadPoolRef ? std::max<size_t>(1, m_threadPoolRef->GetThreadCount()) : 1;
    m_workerBatches.resize(numWorkers);
}

void SpriteSystem2D::Update(float dt)
{
    (void)dt;
    if (m_entities.empty())
        return;

    m_camera2DRef = Services::Has<Camera2D>() ? Services::Fetch<Camera2D>() : nullptr;
    if (!m_threadPoolRef && Services::Has<ThreadPool>())
        m_threadPoolRef = Services::Fetch<ThreadPool>();

    int viewportWidth = m_viewportWidth;
    int viewportHeight = m_viewportHeight;
    if (viewportWidth <= 0 || viewportHeight <= 0)
        m_windowRef->GetSize(&viewportWidth, &viewportHeight);

    const Vector2 camOffset = m_camera2DRef ? m_camera2DRef->GetOffset() : Vector2::ZERO;
    float zoom = m_camera2DRef ? m_camera2DRef->GetZoom() : 1.0f;
    if (zoom <= 0.0f)
        zoom = 1.0f;

    const float invZoom = 1.0f / zoom;
    const float cullLeft = camOffset.x - CAMERA_MARGIN;
    const float cullRight = camOffset.x + (static_cast<float>(viewportWidth) * invZoom) + CAMERA_MARGIN;
    const float cullTop = camOffset.y - CAMERA_MARGIN;
    const float cullBottom = camOffset.y + (static_cast<float>(viewportHeight) * invZoom) + CAMERA_MARGIN;

    const double now = glfwGetTime();

    auto* transformSet = m_ecsRef->GetComponentSparseSet<WorldTransform2D>();
    auto* spriteSet = m_ecsRef->GetComponentSparseSet<Sprite2D>();

    const size_t totalEntities = m_entities.size();
    const EntityID* entityData = m_entities.data();

    const size_t poolThreads = m_threadPoolRef ? std::max<size_t>(1, m_threadPoolRef->GetThreadCount()) : 1;
    if (m_workerBatches.size() < poolThreads)
        m_workerBatches.resize(poolThreads);

    auto processRange = [&](size_t workerIdx, size_t start, size_t end)
    {
        WorkerBatch& wb = m_workerBatches[workerIdx];
        wb.instances.clear();
        wb.bucketOf.clear();
        wb.bucketTex.clear();
        wb.bucketCounts.clear();

        const size_t rangeLen = end - start;
        if (wb.instances.capacity() < rangeLen)
        {
            wb.instances.reserve(rangeLen);
            wb.bucketOf.reserve(rangeLen);
        }

        GLuint lastTex = 0;
        uint32_t lastBucket = 0;

        for (size_t i = start; i < end; i++)
        {
            const EntityID e = entityData[i];
            const WorldTransform2D* t = transformSet->GetData(e);
            Sprite2D* s = spriteSet->GetData(e);
            if (!t || !s || !s->texture)
                continue;

            const Texture* tex = s->texture;
            const GLuint texHandle = tex->GetHandle();
            const int texWidth = tex->GetWidth();
            const int texHeight = tex->GetHeight();
            if (texHandle == 0 || texWidth <= 0 || texHeight <= 0)
                continue;

            const int hframes = (s->hframes > 1) ? s->hframes : 1;
            const int vframes = (s->vframes > 1) ? s->vframes : 1;
            const bool singleFrame = (hframes == 1 && vframes == 1);

            const int frameW = singleFrame ? texWidth : (texWidth / hframes);
            const int frameH = singleFrame ? texHeight : (texHeight / vframes);
            if (frameW <= 0 || frameH <= 0)
                continue;

            const float worldW = static_cast<float>(frameW) * t->scale.x;
            const float worldH = static_cast<float>(frameH) * t->scale.y;

            const float x0 = t->position.x;
            const float x1 = x0 + worldW;
            const float y0 = t->position.y;
            const float y1 = y0 + worldH;

            const float boundsLeft   = (x0 < x1) ? x0 : x1;
            const float boundsRight  = (x0 < x1) ? x1 : x0;
            const float boundsTop    = (y0 < y1) ? y0 : y1;
            const float boundsBottom = (y0 < y1) ? y1 : y0;

            if (boundsRight < cullLeft || boundsLeft > cullRight ||
                boundsBottom < cullTop || boundsTop > cullBottom)
                continue;

            // Compute UV rect in registers without dirtying Sprite2D::src/dst cache lines
            float u, v, uw, vh;
            if (singleFrame)
            {
                u = 0.0f;
                v = 0.0f;
                uw = 1.0f;
                vh = 1.0f;
            }
            else
            {
                int currentFrame = s->frame;
                if (const Sprite2DAnimationData* anim = s->GetActiveAnimation())
                {
                    const double framePosition = now * static_cast<double>(anim->speed);
                    const size_t frameIndex = static_cast<size_t>(framePosition > 0.0 ? framePosition : 0.0)
                        % anim->frames.size();
                    currentFrame = anim->frames[frameIndex];

                    // Only write when changed to avoid dirtying the cache line
                    if (s->frame != currentFrame)
                        s->frame = currentFrame;
                }

                const int maxFrame = hframes * vframes - 1;
                const int frame = std::clamp(currentFrame, 0, maxFrame);

                const float invTexW = 1.0f / static_cast<float>(texWidth);
                const float invTexH = 1.0f / static_cast<float>(texHeight);

                u = static_cast<float>((frame % hframes) * frameW) * invTexW;
                v = static_cast<float>((frame / hframes) * frameH) * invTexH;
                uw = static_cast<float>(frameW) * invTexW;
                vh = static_cast<float>(frameH) * invTexH;
            }

            if (s->fliph) { u += uw; uw = -uw; }
            if (s->flipv) { v += vh; vh = -vh; }

            const float screenX = (x0 - camOffset.x) * zoom;
            const float screenY = (y0 - camOffset.y) * zoom;
            const float screenW = worldW * zoom;
            const float screenH = worldH * zoom;

            float depth = static_cast<float>(s->zIndex);
            if (s->applyYSort)
            {
                const float ySortOrigin = y0 + (worldH * 0.5f) + s->ySortOrigin;
                depth += (ySortOrigin * INV_MAX_Y_RANGE);
            }

            // Find or create this texture's local bucket
            uint32_t bucket;
            if (texHandle == lastTex)
            {
                bucket = lastBucket;
            }
            else
            {
                const uint32_t localCount = static_cast<uint32_t>(wb.bucketTex.size());
                bucket = localCount;
                for (uint32_t b = 0; b < localCount; ++b)
                {
                    if (wb.bucketTex[b] == texHandle)
                    {
                        bucket = b;
                        break;
                    }
                }

                if (bucket == localCount)
                {
                    wb.bucketTex.push_back(texHandle);
                    wb.bucketCounts.push_back(0);
                }

                lastTex = texHandle;
                lastBucket = bucket;
            }

            ++wb.bucketCounts[bucket];
            wb.instances.push_back({
                { screenX, screenY },
                { screenW, screenH },
                u, v, uw, vh,
                WHITE_PACKED,
                t->rotation,
                depth
                });
            wb.bucketOf.push_back(bucket);
        }
    };

    // Pass 1: Parallel culling, animation, UV calculation, and per-worker texture bucketing
    size_t activeWorkers = 1;
    if (m_threadPoolRef && totalEntities >= PARALLEL_SPRITE_THRESHOLD && poolThreads > 1)
    {
        activeWorkers = m_threadPoolRef->ParallelFor(totalEntities, processRange, PARALLEL_SPRITE_THRESHOLD);
    }
    else
    {
        processRange(0, 0, totalEntities);
    }

    // Fast path when executed on a single worker
    if (activeWorkers == 1)
    {
        WorkerBatch& wb = m_workerBatches[0];
        if (wb.instances.empty())
            return;

        const size_t bucketCount = wb.bucketTex.size();
        if (bucketCount == 1)
        {
            m_rendererRef->SubmitBatch(
                wb.bucketTex[0],
                wb.instances.data(),
                wb.instances.size(),
                wb.instances.size() >= 256
            );
            return;
        }

        // Stable counting sort using already-computed bucket counts
        m_bucketStart.resize(bucketCount + 1);
        m_bucketStart[0] = 0;
        for (size_t b = 0; b < bucketCount; ++b)
            m_bucketStart[b + 1] = m_bucketStart[b] + wb.bucketCounts[b];

        m_bucketCursor.assign(m_bucketStart.begin(), m_bucketStart.end() - 1);
        m_sorted.resize(wb.instances.size());

        const size_t count = wb.instances.size();
        const SpriteInstance* srcInst = wb.instances.data();
        const uint32_t* srcBucket = wb.bucketOf.data();
        SpriteInstance* dstSorted = m_sorted.data();
        uint32_t* cursors = m_bucketCursor.data();

        for (size_t i = 0; i < count; ++i)
            dstSorted[cursors[srcBucket[i]]++] = srcInst[i];

        for (size_t b = 0; b < bucketCount; ++b)
        {
            const uint32_t start = m_bucketStart[b];
            const uint32_t bucketSize = m_bucketStart[b + 1] - start;
            if (bucketSize == 0) continue;

            const bool flushNow = (b + 1 < bucketCount) || (bucketSize >= 256);
            m_rendererRef->SubmitBatch(wb.bucketTex[b], dstSorted + start, bucketSize, flushNow);
        }
        return;
    }

    // Multi-worker merge: build global texture buckets and per-worker write cursors
    m_bucketTex.clear();
    m_bucketStart.clear();
    m_bucketStart.push_back(0); // m_bucketStart[b + 1] accumulates counts before prefix sum

    size_t totalInstances = 0;
    for (size_t w = 0; w < activeWorkers; ++w)
    {
        WorkerBatch& wb = m_workerBatches[w];
        totalInstances += wb.instances.size();

        const size_t localBuckets = wb.bucketTex.size();
        wb.localToGlobalBucket.resize(localBuckets);

        for (size_t lb = 0; lb < localBuckets; ++lb)
        {
            const GLuint tex = wb.bucketTex[lb];
            uint32_t gb = static_cast<uint32_t>(m_bucketTex.size());
            for (uint32_t b = 0; b < m_bucketTex.size(); ++b)
            {
                if (m_bucketTex[b] == tex)
                {
                    gb = b;
                    break;
                }
            }

            if (gb == m_bucketTex.size())
            {
                m_bucketTex.push_back(tex);
                m_bucketStart.push_back(0);
            }

            wb.localToGlobalBucket[lb] = gb;
            m_bucketStart[gb + 1] += wb.bucketCounts[lb];
        }
    }

    if (totalInstances == 0)
        return;

    const size_t globalBucketCount = m_bucketTex.size();

    // Fast path: all visible sprites share 1 texture -> stream directly from worker buffers to GPU VBO
    if (globalBucketCount == 1)
    {
        m_submitPtrs.clear();
        m_submitCounts.clear();
        for (size_t w = 0; w < activeWorkers; ++w)
        {
            const auto& inst = m_workerBatches[w].instances;
            if (!inst.empty())
            {
                m_submitPtrs.push_back(inst.data());
                m_submitCounts.push_back(inst.size());
            }
        }
        m_rendererRef->SubmitMultiBatch(
            m_bucketTex[0],
            m_submitPtrs.data(),
            m_submitCounts.data(),
            m_submitPtrs.size()
        );
        return;
    }

    // Prefix sums for global buckets
    for (size_t b = 0; b < globalBucketCount; ++b)
        m_bucketStart[b + 1] += m_bucketStart[b];

    // Assign disjoint destination cursors in m_sorted for every worker's local buckets
    m_bucketCursor.assign(m_bucketStart.begin(), m_bucketStart.end() - 1);
    for (size_t w = 0; w < activeWorkers; ++w)
    {
        WorkerBatch& wb = m_workerBatches[w];
        const size_t localBuckets = wb.bucketTex.size();
        wb.localBucketCursor.resize(localBuckets);

        for (size_t lb = 0; lb < localBuckets; ++lb)
        {
            const uint32_t gb = wb.localToGlobalBucket[lb];
            wb.localBucketCursor[lb] = m_bucketCursor[gb];
            m_bucketCursor[gb] += wb.bucketCounts[lb];
        }
    }

    m_sorted.resize(totalInstances);
    SpriteInstance* dstSorted = m_sorted.data();

    // Pass 2: Parallel scatter into disjoint regions of m_sorted (preserves exact stable order)
    m_threadPoolRef->RunPerWorker(activeWorkers, [&](size_t w)
    {
        WorkerBatch& wb = m_workerBatches[w];
        const size_t count = wb.instances.size();
        const SpriteInstance* srcInst = wb.instances.data();
        const uint32_t* srcBucket = wb.bucketOf.data();
        uint32_t* cursors = wb.localBucketCursor.data();

        for (size_t i = 0; i < count; ++i)
            dstSorted[cursors[srcBucket[i]]++] = srcInst[i];
    });

    // Pass 3: Zero-copy direct GPU upload per texture bucket
    for (size_t b = 0; b < globalBucketCount; ++b)
    {
        const uint32_t start = m_bucketStart[b];
        const uint32_t bucketSize = m_bucketStart[b + 1] - start;
        if (bucketSize == 0) continue;

        const bool flushNow = (b + 1 < globalBucketCount) || (bucketSize >= 256);
        m_rendererRef->SubmitBatch(m_bucketTex[b], dstSorted + start, bucketSize, flushNow);
    }
}

void SpriteSystem2D::OnEntityAdded(EntityID e)
{
    if (e >= m_entityToIndex.size())
        m_entityToIndex.resize(static_cast<size_t>(e) + 1, INVALID_ENTITY);

    m_entityToIndex[e] = static_cast<uint32_t>(m_entities.size());
    m_entities.push_back(e);
}

void SpriteSystem2D::OnEntityRemoved(EntityID e)
{
    if (e >= m_entityToIndex.size())
        return;

    const uint32_t idx = m_entityToIndex[e];
    if (idx == INVALID_ENTITY)
        return;

    const EntityID last = m_entities.back();
    m_entities[idx] = last;
    m_entityToIndex[last] = idx;
    m_entityToIndex[e] = INVALID_ENTITY;
    m_entities.pop_back();
}

void SpriteSystem2D::OnAllEntitiesRemoved()
{
    m_entities.clear();
    m_entityToIndex.clear();
}
