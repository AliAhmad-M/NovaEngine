#pragma once
#include "Font.h"
#include <vector>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <glad/glad.h>

#include <Core/Utilities/Vector2.h>
#include <Core/Utilities/Matrix4x4.h>
#include <Core/Utilities/Color.h>

namespace Nova
{

    /**
     * @brief A single vertex with position, texture coordinates, and color.
     */
    struct Vertex
    {
        Vector2 position;
        Vector2 texCoord;
        float r, g, b, a;
        float depth;
    };

    /**
     * @brief Per-sprite data submitted to the instanced renderer.
     * UV values are floats so negative widths/heights can represent flipped sprites.
     */
    struct SpriteInstance
    {
        Vector2 position;
        Vector2 size;
        float u, v, uw, vh;
        uint32_t color;
        float rotation;
        float depth;
    };

    /**
     * @brief Provides batched 2D rendering for sprites and primitives.
     */
    class Renderer
    {
    public:
        /**
         * @brief Initializes OpenGL buffers, shaders, and the white fallback texture.
         */
        void Init();

        /**
         * @brief Releases OpenGL resources owned by the renderer.
         */
        void Shutdown();

        /**
         * @brief Begins a new render frame with the given projection matrix.
         * @param projection Projection matrix (e.g. orthographic).
         */
        void Begin(const Matrix4x4& projection);

        /**
         * @brief Executes the DrawLine operation.
         * @param a Parameter value.
         * @param b Parameter value.
         * @param color Color value.
         * @param thickness Parameter value.
         */
        void DrawLine(Vector2 a, Vector2 b, const Color& color, float thickness = 2.0f);

        /**
         * @brief Draws a textured and tinted quad.
         * @param texture  OpenGL texture ID.
         * @param pos      Top-left position.
         * @param size     Width and height.
         * @param rotation Rotation in degrees.
         * @param tx       Texture coordinate X offset (normalized).
         * @param ty       Texture coordinate Y offset (normalized).
         * @param tw       Texture coordinate width (normalized).
         * @param th       Texture coordinate height (normalized).
         * @param color    Tint color applied to the texture sample.
         * @param depth    Depth value for sorting (lower = closer to camera).
         */
        void DrawQuad(GLuint texture, Vector2 pos, Vector2 size, float rotation,
            float tx, float ty, float tw, float th, const Color& color, float depth);

        /**
         * @brief Submits a contiguous group of sprites that share one texture.
         * @param texture OpenGL texture ID shared by all instances.
         * @param instances Pointer to the first instance in the group.
         * @param count Number of instances to submit.
         * @param flushImmediately If true, streams directly to the GPU without copying into the internal batch buffer.
         */
        void SubmitBatch(GLuint texture, const SpriteInstance* instances, size_t count, bool flushImmediately = false);

        /**
         * @brief Streams multiple disjoint spans of sprites sharing one texture directly to the GPU.
         * @param texture OpenGL texture ID shared by all spans.
         * @param arrays Array of pointers to per-span SpriteInstance buffers.
         * @param counts Array of instance counts corresponding to each span.
         * @param arrayCount Number of spans in arrays/counts.
         */
        void SubmitMultiBatch(GLuint texture, const SpriteInstance* const* arrays, const size_t* counts, size_t arrayCount);

        /**
         * @brief Draws a rectangle, either filled or as a wireframe outline.
         * @param pos       Top-left position of the rectangle.
         * @param size      Width and height of the rectangle.
         * @param rotation  Rotation in degrees.
         * @param color     Fill or outline color.
         * @param outline   If true, draws only the border. If false, draws filled.
         * @param thickness Border thickness in pixels (only used when outline=true).
         */
        void DrawRect(Vector2 pos, Vector2 size, float rotation,
            const Color& color, bool outline = false, float thickness = 2.0f);

        /**
         * @brief Draws a circle, either filled or as a wireframe outline.
         * @param center    World-space center of the circle.
         * @param radius    Radius in pixels.
         * @param color     Fill or outline color.
         * @param outline   If true, draws only the border. If false, draws filled.
         * @param segments  Number of segments used to approximate the circle (higher = smoother).
         * @param thickness Segment quad size in pixels (only used when outline=true).
         */
        void DrawCircle(Vector2 center, float radius, const Color& color,
            bool outline = false, int segments = 32, float thickness = 2.0f);

        /**
         * @brief Draws a string of text in a given font
         * @param font        The pre-loaded Font asset resource containing the texture atlas and glyph metrics.
         * @param text        The string sequence to be rasterized and displayed on screen.
         * @param pos         The initial top-left anchor point or baseline starting coordinate for the text layout block.
         * @param scale       Visual uniform magnification factor (1.0f represents native font pixel sizing).
         * @param color       RGBA color multiplier to dynamically tint the text geometry (defaults to opaque absolute white).
         */
        void DrawText(const Font& font, const std::string& text, Vector2 pos, float scale, const Color& color = Color::WHITE);

        /**
         * @brief Flushes all batched quads to the GPU and draws them.
         */
        void Flush();

    private:
        static constexpr size_t BUFFER_COUNT = 3;
        static constexpr size_t MAX_QUADS = 32768;

        GLuint m_vaos[BUFFER_COUNT]{};
        GLuint m_instanceVBOs[BUFFER_COUNT]{};
        size_t m_bufferIndex = 0;

        GLuint m_quadVBO = 0;
        GLuint m_ibo = 0;

        GLuint m_shader = 0;
        GLuint m_whiteTexture = 0;
        GLuint m_currentTexture = 0;
        GLint m_projLoc = -1;

        std::vector<SpriteInstance> m_instanceBatch;

        /**
         * @brief Creates and compiles OpenGL shader programs.
         * @param vertexSrc Parameter value.
         * @param fragmentSrc Parameter value.
         * @return Result value.
         */
        GLuint createShaderProgram(const char* vertexSrc, const char* fragmentSrc);

        /**
         * @brief Uploads a contiguous slice of instances (<= MAX_QUADS) and issues an instanced draw call.
         *        Assumes shader and texture are already bound.
         */
        void drawChunkBound(const SpriteInstance* data, size_t count);

        /**
         * @brief Binds shader/texture once and streams arbitrary count of instances in MAX_QUADS chunks.
         */
        void uploadAndDrawChunks(GLuint texture, const SpriteInstance* data, size_t count);

        /**
         * @brief Pushes a single quad into the instance batch.
         */
        void pushQuad(GLuint texture, Vector2 pos, Vector2 size, float rotation,
            float tx, float ty, float tw, float th, const Color& color, float depth);
    };
}
