#pragma once
#include <Core/ECS/Types.h>

namespace Nova 
{
    /**
     * @brief Stores the parent entity identifier for hierarchical relationships.
     */
    struct Parent
    {
        EntityID id;
    };
}