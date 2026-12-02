#include <Graphics/Renderer.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>

using namespace Nova;

namespace
{
    constexpr float PI = 3.14159265358979323846f;

    uint32_t PackColor(const Color& color)
    {
        // Produces RGBA bytes
        const uint32_t r = static_cast<uint8_t>(color.r);
        const uint32_t g = static_cast<uint8_t>(color.g);
        const uint32_t b = static_cast<uint8_t>(color.b);
        const uint32_t a = static_cast<uint8_t>(color.a);
        return r | (g << 8) | (b << 16) | (a << 24);
    }

    GLuint CompileShader(GLenum type, const char* source)
    {
        const GLuint shader = glCreateShader(type);
        if (shader == 0)
            return 0;

        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);

        GLint compiled = GL_FALSE;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);

        if (compiled != GL_TRUE)
        {
            GLint logLength = 0;
            glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);

            std::vector<char> log(static_cast<size_t>(std::max(logLength, 1)));
            glGetShaderInfoLog(shader, logLength, nullptr, log.data());
            std::cerr << "Renderer shader compilation failed: " << log.data() << '\n';

            glDeleteShader(shader);
            return 0;
        }

        return shader;
    }
}

GLuint Renderer::createShaderProgram(const char* vertexSrc, const char* fragmentSrc)
{
    const GLuint vertexShader = CompileShader(GL_VERTEX_SHADER, vertexSrc);
    if (vertexShader == 0)
        return 0;

    const GLuint fragmentShader = CompileShader(GL_FRAGMENT_SHADER, fragmentSrc);
    if (fragmentShader == 0)
    {
        glDeleteShader(vertexShader);
        return 0;
    }

    const GLuint program = glCreateProgram();
    if (program == 0)
    {
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        return 0;
    }

    glAttachShader(program, vertexShader);
    glAttachShader(program, fragmentShader);
    glLinkProgram(program);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);

    if (linked != GL_TRUE)
    {
        GLint logLength = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);

        std::vector<char> log(static_cast<size_t>(std::max(logLength, 1)));
        glGetProgramInfoLog(program, logLength, nullptr, log.data());
        std::cerr << "Renderer shader linking failed: " << log.data() << '\n';

        glDeleteProgram(program);
        return 0;
    }

    return program;
}

void Renderer::pushQuad(GLuint texture, Vector2 pos, Vector2 size, float rotation,
    float tx, float ty, float tw, float th, const Color& color, float depth)
{
    if (m_shader == 0)
        return;

    if (texture == 0)
        texture = m_whiteTexture;

    if (!m_instanceBatch.empty() &&
        (texture != m_currentTexture || m_instanceBatch.size() >= MAX_QUADS))
    {
        Flush();
    }

    m_currentTexture = texture;

    m_instanceBatch.push_back({
        pos,
        size,
        tx,
        ty,
        tw,
        th,
        PackColor(color),
        rotation,
        depth
        });
}


void Renderer::Init()
{
    // Unit quad
    static constexpr float quadVertices[] = {
        0.0f, 0.0f,
        1.0f, 0.0f,
        1.0f, 1.0f,
        0.0f, 1.0f
    };

    static constexpr uint32_t indices[] = { 0, 1, 2, 2, 3, 0 };

    static constexpr char vertexShader[] = R"GLSL(
        #version 330 core

        layout(location = 0) in vec2 aQuadPos;
        layout(location = 1) in vec2 aPos;
        layout(location = 2) in vec2 aSize;
        layout(location = 3) in vec4 aUvRect;
        layout(location = 4) in vec4 aColor;
        layout(location = 5) in float aRotation;
        layout(location = 6) in float aDepth;

        uniform mat4 uProj;

        out vec2 vTex;
        out vec4 vColor;

        void main()
        {
            vec2 local = (aQuadPos - vec2(0.5)) * aSize;

            float rad = radians(aRotation);
            float c = cos(rad);
            float s = sin(rad);

            vec2 rotated = vec2(
                local.x * c - local.y * s,
                local.x * s + local.y * c
            );

            vec2 worldPos = rotated + aPos + (aSize * 0.5);
            gl_Position = uProj * vec4(worldPos, aDepth, 1.0);

            vTex = aUvRect.xy + aQuadPos * aUvRect.zw;
            vColor = aColor;
        }
    )GLSL";

    static constexpr char fragmentShader[] = R"GLSL(
        #version 330 core

        in vec2 vTex;
        in vec4 vColor;

        uniform sampler2D uTex;
        out vec4 fColor;

        void main()
        {
            vec4 texColor = texture(uTex, vTex);
            if (texColor.a < 0.5) discard;
            fColor = texColor * vColor;
        }
    )GLSL";

    // Avoid leaking resources
    if (m_shader != 0)
        glDeleteProgram(m_shader);
    if (m_vao != 0)
        glDeleteVertexArrays(1, &m_vao);
    if (m_quadVBO != 0)
        glDeleteBuffers(1, &m_quadVBO);
    if (m_instanceVBO != 0)
        glDeleteBuffers(1, &m_instanceVBO);
    if (m_ibo != 0)
        glDeleteBuffers(1, &m_ibo);
    if (m_whiteTexture != 0)
        glDeleteTextures(1, &m_whiteTexture);

    m_shader = createShaderProgram(vertexShader, fragmentShader);
    if (m_shader == 0)
    {
        std::cerr << "Renderer initialization failed: shader program is invalid.\n";
        return;
    }

    m_instanceBatch.clear();
    m_instanceBatch.reserve(MAX_QUADS);

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_quadVBO);
    glGenBuffers(1, &m_instanceVBO);
    glGenBuffers(1, &m_ibo);

    glBindVertexArray(m_vao);

    // Per vertex quad positions
    glBindBuffer(GL_ARRAY_BUFFER, m_quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    // Static index data
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    // Allocate the instance VBO once; each flush updates this storage
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVBO);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(MAX_QUADS * sizeof(SpriteInstance)),
        nullptr,
        GL_STREAM_DRAW
    );

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(SpriteInstance),
        reinterpret_cast<void*>(offsetof(SpriteInstance, position)));
    glVertexAttribDivisor(1, 1);

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(SpriteInstance),
        reinterpret_cast<void*>(offsetof(SpriteInstance, size)));
    glVertexAttribDivisor(2, 1);

    // UV rectangle: four float values; negative extents support flipped sprites
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(SpriteInstance),
        reinterpret_cast<void*>(offsetof(SpriteInstance, u)));
    glVertexAttribDivisor(3, 1);

    // Packed RGBA color: four normalized 8-bit channels
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SpriteInstance),
        reinterpret_cast<void*>(offsetof(SpriteInstance, color)));
    glVertexAttribDivisor(4, 1);

    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, sizeof(SpriteInstance),
        reinterpret_cast<void*>(offsetof(SpriteInstance, rotation)));
    glVertexAttribDivisor(5, 1);

    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, sizeof(SpriteInstance),
        reinterpret_cast<void*>(offsetof(SpriteInstance, depth)));
    glVertexAttribDivisor(6, 1);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);

    // One-pixel white texture used by untextured primitives
    const uint8_t whitePixel[] = { 255, 255, 255, 255 };

    glGenTextures(1, &m_whiteTexture);
    glBindTexture(GL_TEXTURE_2D, m_whiteTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0,
        GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    m_currentTexture = m_whiteTexture;
    glUseProgram(m_shader);
    glUniform1i(glGetUniformLocation(m_shader, "uTex"), 0);
    glUseProgram(0);
}

void Renderer::Begin(const Matrix4x4& projection)
{
    if (m_shader == 0)
        return;

    // A new frame starts with an empty CPU-side batch
    m_instanceBatch.clear();

    glUseProgram(m_shader);
    const GLint projectionLocation = glGetUniformLocation(m_shader, "uProj");
    if (projectionLocation >= 0)
        glUniformMatrix4fv(projectionLocation, 1, GL_FALSE, &projection.m11);

    const GLint textureLocation = glGetUniformLocation(m_shader, "uTex");
    if (textureLocation >= 0)
        glUniform1i(textureLocation, 0);
}

void Renderer::SubmitBatch(GLuint texture, const SpriteInstance* instances, size_t count)
{
    if (m_shader == 0 || instances == nullptr || count == 0)
        return;

    if (texture == 0)
        texture = m_whiteTexture;

    // A draw call can contain only one texture
    if (!m_instanceBatch.empty() && texture != m_currentTexture)
        Flush();

    m_currentTexture = texture;

    size_t offset = 0;
    while (offset < count)
    {
        if (m_instanceBatch.size() == MAX_QUADS)
            Flush();

        const size_t available = MAX_QUADS - m_instanceBatch.size();
        const size_t chunkSize = std::min(available, count - offset);

        m_instanceBatch.insert(
            m_instanceBatch.end(),
            instances + offset,
            instances + offset + chunkSize
        );

        offset += chunkSize;
    }
}

void Renderer::DrawLine(Vector2 a, Vector2 b, const Color& color, float thickness)
{
    const Vector2 direction = { b.x - a.x, b.y - a.y };
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);

    if (length < 0.0001f || thickness <= 0.0f)
        return;

    const float angle = std::atan2(direction.y, direction.x) * (180.0f / PI);
    const Vector2 midpoint = { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f };
    const Vector2 quadPosition = {
        midpoint.x - length * 0.5f,
        midpoint.y - thickness * 0.5f
    };

    pushQuad(m_whiteTexture, quadPosition, { length, thickness },
        angle, 0.0f, 0.0f, 1.0f, 1.0f, color, 0.0f);
}

void Renderer::DrawQuad(GLuint texture, Vector2 pos, Vector2 size, float rotation,
    float tx, float ty, float tw, float th, const Color& color, float depth)
{
    pushQuad(texture, pos, size, rotation, tx, ty, tw, th, color, depth);
}

void Renderer::DrawRect(Vector2 pos, Vector2 size, float rotation,
    const Color& color, bool outline, float thickness)
{
    if (!outline)
    {
        pushQuad(m_whiteTexture, pos, size, rotation,
            0.0f, 0.0f, 1.0f, 1.0f, color, 0.0f);
        return;
    }

    if (thickness <= 0.0f)
        return;

    const float radians = rotation * (PI / 180.0f);
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    const float halfWidth = size.x * 0.5f;
    const float halfHeight = size.y * 0.5f;
    const Vector2 center = { pos.x + halfWidth, pos.y + halfHeight };

    auto rotatePoint = [&](float x, float y) -> Vector2
        {
            return {
                center.x + x * cosine - y * sine,
                center.y + x * sine + y * cosine
            };
        };

    const Vector2 topLeft = rotatePoint(-halfWidth, -halfHeight);
    const Vector2 topRight = rotatePoint(halfWidth, -halfHeight);
    const Vector2 bottomRight = rotatePoint(halfWidth, halfHeight);
    const Vector2 bottomLeft = rotatePoint(-halfWidth, halfHeight);

    DrawLine(topLeft, topRight, color, thickness);
    DrawLine(topRight, bottomRight, color, thickness);
    DrawLine(bottomRight, bottomLeft, color, thickness);
    DrawLine(bottomLeft, topLeft, color, thickness);
}

void Renderer::DrawCircle(Vector2 center, float radius, const Color& color,
    bool outline, int segments, float thickness)
{
    if (radius <= 0.0f || segments < 3)
        return;

    const float angleStep = (2.0f * PI) / static_cast<float>(segments);

    for (int i = 0; i < segments; ++i)
    {
        const float angle = static_cast<float>(i) * angleStep;
        const float nextAngle = static_cast<float>(i + 1) * angleStep;

        const Vector2 p1 = {
            center.x + std::cos(angle) * radius,
            center.y + std::sin(angle) * radius
        };
        const Vector2 p2 = {
            center.x + std::cos(nextAngle) * radius,
            center.y + std::sin(nextAngle) * radius
        };

        if (outline)
        {
            DrawLine(p1, p2, color, thickness);
            continue;
        }

        // Render each filled wedge as a triangle fan slice represented by a quad
        const float midX = (p1.x + p2.x) * 0.5f;
        const float midY = (p1.y + p2.y) * 0.5f;
        const float dx = p2.x - p1.x;
        const float dy = p2.y - p1.y;
        const float chordLength = std::sqrt(dx * dx + dy * dy);
        const float midpointDistance = std::sqrt(
            (midX - center.x) * (midX - center.x) +
            (midY - center.y) * (midY - center.y));

        const float renderAngle = std::atan2(midY - center.y, midX - center.x)
            * (180.0f / PI);

        const Vector2 quadPosition = {
            center.x + (midX - center.x) * 0.5f - chordLength * 0.5f,
            center.y + (midY - center.y) * 0.5f - midpointDistance * 0.5f
        };

        pushQuad(m_whiteTexture, quadPosition,
            { chordLength, midpointDistance }, renderAngle,
            0.0f, 0.0f, 1.0f, 1.0f, color, 0.0f);
    }
}

void Renderer::DrawText(const Font& font, const std::string& text, Vector2 pos,
    float scale, const Color& color)
{
    Vector2 cursor = pos;
    const GLuint textureHandle = font.GetTextureHandle();

    for (const char character : text)
    {
        const GlyphInfo* glyph = font.GetGlyph(character);
        if (glyph == nullptr)
            continue;

        if (character == ' ')
        {
            cursor.x += glyph->advance * scale;
            continue;
        }

        const float x = cursor.x + glyph->bearing.x * scale;
        const float y = cursor.y - glyph->bearing.y * scale;
        const float width = glyph->size.x * scale;
        const float height = glyph->size.y * scale;

        const float tx = glyph->uvMin.x;
        const float ty = glyph->uvMin.y;
        const float tw = glyph->uvMax.x - glyph->uvMin.x;
        const float th = glyph->uvMax.y - glyph->uvMin.y;

        pushQuad(textureHandle, { x, y }, { width, height }, 0.0f,
            tx, ty, tw, th, color, 0.0f);

        cursor.x += glyph->advance * scale;
    }
}

void Renderer::Flush()
{
    if (m_instanceBatch.empty() || m_shader == 0 ||
        m_vao == 0 || m_instanceVBO == 0)
    {
        return;
    }

    const size_t instanceCount = m_instanceBatch.size();
    if (instanceCount > MAX_QUADS ||
        instanceCount > static_cast<size_t>(std::numeric_limits<GLsizei>::max()))
    {
        std::cerr << "Renderer::Flush rejected invalid instance count: "
            << instanceCount << '\n';
        m_instanceBatch.clear();
        return;
    }

    const size_t byteSize = instanceCount * sizeof(SpriteInstance);

    glUseProgram(m_shader);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_currentTexture);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVBO);

    // Update the preallocated VBO without reallocating its storage
    void* destination = glMapBufferRange(
        GL_ARRAY_BUFFER,
        0,
        static_cast<GLsizeiptr>(byteSize),
        GL_MAP_WRITE_BIT |
        GL_MAP_INVALIDATE_BUFFER_BIT
    );

    if (destination == nullptr)
    {
        // Fallback upload still uses the existing allocation
        glBufferSubData(
            GL_ARRAY_BUFFER,
            0,
            static_cast<GLsizeiptr>(byteSize),
            m_instanceBatch.data()
        );
    }
    else
    {
        std::memcpy(destination, m_instanceBatch.data(), byteSize);

        if (glUnmapBuffer(GL_ARRAY_BUFFER) != GL_TRUE)
        {
            std::cerr << "Renderer::Flush: instance VBO contents became invalid.\n";
            m_instanceBatch.clear();
            return;
        }
    }

    glDrawElementsInstanced(
        GL_TRIANGLES,
        6,
        GL_UNSIGNED_INT,
        nullptr,
        static_cast<GLsizei>(instanceCount)
    );

    m_instanceBatch.clear();
}
