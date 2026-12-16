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

static const float CAMERA_MARGIN = 32.0f;

// Largest expected world space Y
static const float MAX_Y_RANGE = 100000.0f;

namespace
{
    uint32_t PackSpriteColor(const Color& color)
    {
        // Produces RGBA bytes in memory
        const uint32_t r = static_cast<uint8_t>(color.r);
        const uint32_t g = static_cast<uint8_t>(color.g);
        const uint32_t b = static_cast<uint8_t>(color.b);
        const uint32_t a = static_cast<uint8_t>(color.a);
        return r | (g << 8) | (b << 16) | (a << 24);
    }
}

SpriteSystem2D::SpriteSystem2D()
{
    m_windowRef = Services::Fetch<Window>();
    m_rendererRef = Services::Fetch<Renderer>();
    m_ecsRef = Services::Fetch<ECS>();
    m_camera2DRef = Services::Has<Camera2D>() ? Services::Fetch<Camera2D>() : nullptr;
}

void SpriteSystem2D::Update(float dt)
{
    m_camera2DRef = Services::Has<Camera2D>() ? Services::Fetch<Camera2D>() : nullptr;

    int windowWidth, windowHeight;
    m_windowRef->GetSize(&windowWidth, &windowHeight);

    Vector2 camOffset = m_camera2DRef ? m_camera2DRef->GetOffset() : Vector2::ZERO;
    float zoom = m_camera2DRef ? m_camera2DRef->GetZoom() : 1.0f;
    if (zoom <= 0.0f)
        zoom = 1.0f;

    const float cullLeft = camOffset.x - CAMERA_MARGIN;
    const float cullRight = camOffset.x + (windowWidth / zoom) + CAMERA_MARGIN;
    const float cullTop = camOffset.y - CAMERA_MARGIN;
    const float cullBottom = camOffset.y + (windowHeight / zoom) + CAMERA_MARGIN;

    m_instances.clear();
    m_bucketOf.clear();
    m_bucketTex.clear();
    m_instances.reserve(m_entities.size());
    m_bucketOf.reserve(m_entities.size());

    const double now = glfwGetTime();

    GLuint lastTex = 0;
    uint32_t lastBucket = 0;

    for (size_t i = 0; i < m_entities.size(); i++)
    {
        const EntityID e = m_entities[i];
        auto* t = m_ecsRef->GetComponent<WorldTransform2D>(e);
        auto* s = m_ecsRef->GetComponent<Sprite2D>(e);
        if (!t || !s || !s->texture)
            continue;

        // Get texture
        const Texture* tex = s->texture;
        const GLuint texHandle = tex->GetHandle();
        const int texWidth = tex->GetWidth();
        const int texHeight = tex->GetHeight();
        const int frameW = tex->GetFrameWidth(s->hframes);
        const int frameH = tex->GetFrameHeight(s->vframes);

        if (texHandle == 0 || texWidth <= 0 || texHeight <= 0 || frameW <= 0 || frameH <= 0)
            continue;

        const float worldW = frameW * t->scale.x;
        const float worldH = frameH * t->scale.y;

        const float boundsLeft   = std::min(t->position.x, t->position.x + worldW);
        const float boundsRight  = std::max(t->position.x, t->position.x + worldW);
        const float boundsTop    = std::min(t->position.y, t->position.y + worldH);
        const float boundsBottom = std::max(t->position.y, t->position.y + worldH);

        if (boundsRight < cullLeft || boundsLeft > cullRight ||
            boundsBottom < cullTop || boundsTop > cullBottom)
            continue;

        // Animation
        int currentFrame = s->frame;
        if (const Sprite2DAnimationData* anim = s->GetActiveAnimation())
        {
            const double framePosition = now * static_cast<double>(anim->speed);
            const size_t frameIndex = static_cast<size_t>(std::max(0.0, framePosition))
                % anim->frames.size();
            currentFrame = anim->frames[frameIndex];

            // Only write when changed to avoid dirtying the cache line
            if (s->frame != currentFrame)
                s->frame = currentFrame;
        }

        const int hframes = std::max(s->hframes, 1);
        const int vframes = std::max(s->vframes, 1);
        const int frame = std::clamp(currentFrame, 0, hframes * vframes - 1);

        s->src.SetCoords(
            static_cast<float>((frame % hframes) * frameW),
            static_cast<float>((frame / hframes) * frameH));
        s->src.SetDimensions(static_cast<float>(frameW), static_cast<float>(frameH));

        const float screenX = (t->position.x - camOffset.x) * zoom;
        const float screenY = (t->position.y - camOffset.y) * zoom;
        const float screenW = worldW * zoom;
        const float screenH = worldH * zoom;

        s->dst.SetCoords(screenX, screenY);
        s->dst.SetDimensions(screenW, screenH);

        float u = s->src.GetX() / static_cast<float>(texWidth);
        float v = s->src.GetY() / static_cast<float>(texHeight);
        float uw = static_cast<float>(frameW) / static_cast<float>(texWidth);
        float vh = static_cast<float>(frameH) / static_cast<float>(texHeight);

        if (s->fliph) { u += uw; uw = -uw; }
        if (s->flipv) { v += vh; vh = -vh; }

        float depth = static_cast<float>(s->zIndex);
        if (s->applyYSort)
        {
            const float ySortOrigin = t->position.y + (worldH / 2.0f) + s->ySortOrigin;
            depth += (ySortOrigin / MAX_Y_RANGE);
        }

        // Find or create this texture's bucket
        uint32_t bucket;
        if (texHandle == lastTex)
        {
            bucket = lastBucket;
        }
        else
        {
            bucket = static_cast<uint32_t>(m_bucketTex.size());
            for (uint32_t b = 0; b < m_bucketTex.size(); ++b)
            {
                if (m_bucketTex[b] == texHandle) { bucket = b; break; }
            }

            if (bucket == m_bucketTex.size())
                m_bucketTex.push_back(texHandle);

            lastTex = texHandle;
            lastBucket = bucket;
        }

        m_instances.push_back({
            { screenX, screenY },
            { screenW, screenH },
            u, v, uw, vh,
            PackSpriteColor(Color::WHITE),
            t->rotation,
            depth
            });
        m_bucketOf.push_back(bucket);
    }

    if (m_instances.empty())
        return;

    // If one texture per bucket, submit as is
    if (m_bucketTex.size() == 1)
    {
        m_rendererRef->SubmitBatch(m_bucketTex[0], m_instances.data(), m_instances.size());
        return;
    }

    // Otherwise, stable counting sort by bucket
    const size_t bucketCount = m_bucketTex.size();
    m_bucketStart.assign(bucketCount + 1, 0);

    for (uint32_t b : m_bucketOf)
        ++m_bucketStart[b + 1];

    for (size_t b = 0; b < bucketCount; ++b)
        m_bucketStart[b + 1] += m_bucketStart[b];

    m_bucketCursor.assign(m_bucketStart.begin(), m_bucketStart.end() - 1);
    m_sorted.resize(m_instances.size());

    for (size_t i = 0; i < m_instances.size(); ++i)
        m_sorted[m_bucketCursor[m_bucketOf[i]]++] = m_instances[i];

    for (size_t b = 0; b < bucketCount; ++b)
    {
        const uint32_t start = m_bucketStart[b];
        const uint32_t count = m_bucketStart[b + 1] - start;
        m_rendererRef->SubmitBatch(m_bucketTex[b], m_sorted.data() + start, count);
    }
}

void SpriteSystem2D::OnEntityAdded(EntityID e)
{
    m_entities.push_back(e);
}

void SpriteSystem2D::OnEntityRemoved(EntityID e)
{
    auto position = std::find(m_entities.begin(), m_entities.end(), e);
    if (position != m_entities.end())
        m_entities.erase(position);
}

void SpriteSystem2D::OnAllEntitiesRemoved()
{
    m_entities.clear();
}
