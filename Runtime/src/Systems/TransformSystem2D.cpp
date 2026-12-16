#include <Runtime/Systems/TransformSystem2D.h>
#include <Core/Components/Transform2D.h>
#include <Core/Components/WorldTransform2D.h>
#include <Core/Components/Parent.h>
#include <Core/Debug.h>
#include <Core/Services.h>
#include <Physics/Components/RigidBody2D.h>
#include <algorithm>
#include <cmath>

using namespace Nova;

static WorldTransform2D Combine(const WorldTransform2D& parent, const Transform2D& local)
{
    const float radians = parent.rotation * (3.14159265358979323846f / 180.0f);
    const float cosR = std::cos(radians);
    const float sinR = std::sin(radians);
    const float offsetX = local.position.x * parent.scale.x;
    const float offsetY = local.position.y * parent.scale.y;

    WorldTransform2D world;
    world.position = parent.position + Vector2(
        offsetX * cosR - offsetY * sinR,
        offsetX * sinR + offsetY * cosR);
    world.rotation = parent.rotation + local.rotation;
    world.scale = Vector2(parent.scale.x * local.scale.x, parent.scale.y * local.scale.y);
    return world;
}

TransformSystem2D::TransformSystem2D()
    : m_ecsRef(Services::Fetch<ECS>())
{
}

void TransformSystem2D::WarnOnce(EntityID entity, const char* reason)
{
    if (m_warnedEntities.insert(entity).second)
        Debug::LogWarn("TransformSystem2D: entity %u %s",
            static_cast<unsigned int>(entity), reason);
}

void TransformSystem2D::Update(float)
{
    if (entities.empty()) return;

    auto* transformSet = m_ecsRef->GetComponentSparseSet<Transform2D>();
    auto* worldTransformSet = m_ecsRef->GetComponentSparseSet<WorldTransform2D>();
    auto* parentSet = m_ecsRef->GetComponentSparseSet<Parent>();
    auto* rigidBodySet = m_ecsRef->GetComponentSparseSet<RigidBody2D>();

    // Frame counter
    if (++m_frame == 0)
    {
        for (auto& kv : m_cache) kv.second.lastFrame = 0;
        m_frame = 1;
    }

    for (EntityID entity : entities)
        Resolve(entity, 0, transformSet, worldTransformSet, parentSet, rigidBodySet);
}

void TransformSystem2D::Resolve(EntityID entity, unsigned int depth,
    SparseSet<Transform2D>* transformSet,
    SparseSet<WorldTransform2D>* worldTransformSet,
    SparseSet<Parent>* parentSet,
    SparseSet<RigidBody2D>* rigidBodySet)
{
    Transform2D* local = transformSet->GetData(entity);
    WorldTransform2D* world = worldTransformSet->GetData(entity);
    if (!local || !world) return;

    CacheEntry& c = m_cache[entity];    // references stay valid even if the map rehashes
    if (c.lastFrame == m_frame) return; // already resolved this frame

    // Effective parent
    EntityID parentId = INVALID_ENTITY;
    if (Parent* parent = parentSet->GetData(entity))
    {
        if (!m_ecsRef->EntityExists(parent->id) ||
            !transformSet->HasData(parent->id))
            WarnOnce(entity, "has a missing or invalid parent; treating it as a root");
        else
            parentId = parent->id;
    }
    if (rigidBodySet->HasData(entity))
        parentId = INVALID_ENTITY;

    if (c.visiting)
    {
        WarnOnce(entity, "is part of a parent transform cycle");
        return;
    }
    c.visiting = true;

    // Resolve parent chain first
    WorldTransform2D* parentWorld = nullptr;
    uint32_t          parentVersion = 0;
    if (parentId != INVALID_ENTITY)
    {
        if (depth >= 64)
        {
            WarnOnce(entity, "exceeded the parent transform depth limit of 64");
            parentId = INVALID_ENTITY;
        }
        else
        {
            Resolve(parentId, depth + 1, transformSet, worldTransformSet, parentSet, rigidBodySet);
            parentWorld = worldTransformSet->GetData(parentId);
            if (parentWorld) parentVersion = parentWorld->version;
        }
    }

    const bool localChanged =
        !c.valid
        || local->position.x != c.pos.x
        || local->position.y != c.pos.y
        || local->rotation != c.rot
        || local->scale.x != c.scl.x
        || local->scale.y != c.scl.y
        || parentId != c.parentId;

    const bool parentChanged = c.valid && parentVersion != c.parentVersion;

    if (localChanged || parentChanged)
    {
        WorldTransform2D nw;
        if (parentWorld)
        {
            nw = Combine(*parentWorld, *local);
        }
        else
        {
            nw.position = local->position;
            nw.rotation = local->rotation;
            nw.scale = local->scale;
        }

        if (nw.position != world->position ||
            nw.rotation != world->rotation ||
            nw.scale != world->scale)
        {
            nw.version = world->version + 1;
            *world = nw;
        }

        c.pos = local->position;
        c.rot = local->rotation;
        c.scl = local->scale;
        c.parentId = parentId;
        c.parentVersion = parentVersion;
        c.valid = true;
    }

    c.visiting = false;
    c.lastFrame = m_frame;
}

void TransformSystem2D::OnEntityAdded(EntityID e)
{
    m_cache.try_emplace(e); // allocate the cache slot
}

void TransformSystem2D::OnEntityRemoved(EntityID e)
{
    m_warnedEntities.erase(e);
    m_cache.erase(e);
}

void TransformSystem2D::OnAllEntitiesRemoved()
{
    m_warnedEntities.clear();
    m_cache.clear();
}