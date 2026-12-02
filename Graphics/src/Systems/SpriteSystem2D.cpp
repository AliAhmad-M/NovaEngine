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

    float cullLeft = camOffset.x - CAMERA_MARGIN;
    float cullRight = camOffset.x + (windowWidth / zoom) + CAMERA_MARGIN;
    float cullTop = camOffset.y - CAMERA_MARGIN;
    float cullBottom = camOffset.y + (windowHeight / zoom) + CAMERA_MARGIN;

    glClear(GL_DEPTH_BUFFER_BIT);

    // Keep each instance paired with its texture

    std::vector<SpriteInstance> instances;
    std::vector<GLuint> textures;
    instances.reserve(m_entities.size());
    textures.reserve(m_entities.size());

    const double now = glfwGetTime();

    for (size_t i = 0; i < m_entities.size(); i++)
    {
        EntityID e = m_entities[i];
        auto* t = m_ecsRef->GetComponent<WorldTransform2D>(e);
        auto* s = m_ecsRef->GetComponent<Sprite2D>(e);
        if (!t || !s || !s->texture)
            continue;

        GLuint texHandle = s->texture->GetHandle();
        int texWidth = s->GetTextureWidth();
        int texHeight = s->GetTextureHeight();
        int frameW = s->GetFrameWidth();
        int frameH = s->GetFrameHeight();

        // Avoid invalid UV division
        if (texHandle == 0 || texWidth <= 0 || texHeight <= 0 || frameW <= 0 || frameH <= 0)
            continue;

        float worldW = frameW * t->scale.x;
        float worldH = frameH * t->scale.y;

        // Cull in the world space
        float boundsLeft = std::min(t->position.x, t->position.x + worldW);
        float boundsRight = std::max(t->position.x, t->position.x + worldW);
        float boundsTop = std::min(t->position.y, t->position.y + worldH);
        float boundsBottom = std::max(t->position.y, t->position.y + worldH);

        if (boundsRight < cullLeft || boundsLeft > cullRight ||
            boundsBottom < cullTop || boundsTop > cullBottom)
            continue;

        int currentFrame = s->frame;
        const std::string& animationName = s->GetAnimation();
        if (!s->animations.empty() && animationName != "none")
        {
            auto animIt = s->animations.find(animationName);
            if (animIt != s->animations.end())
            {
                const Sprite2DAnimationData& animData = animIt->second;
                if (!animData.frames.empty())
                {
                    const double framePosition = now * static_cast<double>(animData.speed);
                    const size_t frameIndex = static_cast<size_t>(std::max(0.0, framePosition))
                        % animData.frames.size();
                    currentFrame = animData.frames[frameIndex];
                    s->frame = currentFrame;
                }
            }
        }

        int hframes = std::max(s->hframes, 1);
        int vframes = std::max(s->vframes, 1);
        int totalFrames = hframes * vframes;
        int frame = std::clamp(currentFrame, 0, totalFrames - 1);

        // Update the source/destination
        s->src.SetCoords(
            static_cast<float>((frame % hframes) * frameW),
            static_cast<float>((frame / hframes) * frameH));
        s->src.SetDimensions(static_cast<float>(frameW), static_cast<float>(frameH));

        float screenX = (t->position.x - camOffset.x) * zoom;
        float screenY = (t->position.y - camOffset.y) * zoom;
        float screenW = worldW * zoom;
        float screenH = worldH * zoom;

        s->dst.SetCoords(screenX, screenY);
        s->dst.SetDimensions(screenW, screenH);

        // Use signed floating point UV extents
        float u = s->src.GetX() / static_cast<float>(texWidth);
        float v = s->src.GetY() / static_cast<float>(texHeight);
        float uw = static_cast<float>(frameW) / static_cast<float>(texWidth);
        float vh = static_cast<float>(frameH) / static_cast<float>(texHeight);

        if (s->fliph) { u += uw; uw = -uw; }
        if (s->flipv) { v += vh; vh = -vh; }

        // Sprite rendering depth
        float depth = static_cast<float>(s->zIndex);
        if (s->applyYSort)
        {
            float ySortOrigin = t->position.y + (worldH / 2.0f) + s->ySortOrigin;
            depth += (ySortOrigin / MAX_Y_RANGE);
        }

        instances.push_back({
            { screenX, screenY },
            { screenW, screenH },
            u, v, uw, vh,
            PackSpriteColor(Color::WHITE),
            t->rotation,
            depth
            });
        textures.push_back(texHandle);
    }

    // Submit consecutive texture runs
    size_t begin = 0;
    while (begin < instances.size())
    {
        size_t end = begin + 1;
        while (end < instances.size() && textures[end] == textures[begin])
            ++end;

        m_rendererRef->SubmitBatch(textures[begin], instances.data() + begin, end - begin);
        begin = end;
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
