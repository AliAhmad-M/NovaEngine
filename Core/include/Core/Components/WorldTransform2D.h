#pragma once
#include <Core/Utilities/Vector2.h>
#include <cstdint>

namespace Nova
{
    /**
     * @brief Stores the computed world-space transform for a 2D entity.
     */
    struct WorldTransform2D
    {
        Vector2  position = Vector2::ZERO;
        float    rotation = 0.0f;
        Vector2  scale    = Vector2::ONE;
        uint32_t version  = 0;
    };
}