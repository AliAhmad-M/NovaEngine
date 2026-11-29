#pragma once
#include <box2d/box2d.h>
#include <algorithm>
#include <vector>
#include <Core/ECS/ECS.h>
#include <Core/Components/Transform2D.h>
#include <Physics/Components/RigidBody2D.h>

namespace Nova 
{
    class RigidBodySystem2D : public ISystem
    {
    public:

        RigidBodySystem2D();
        ~RigidBodySystem2D();

        RigidBodySystem2D(const RigidBodySystem2D&) = delete;
        RigidBodySystem2D& operator=(const RigidBodySystem2D&) = delete;

        void Update(float dt);

        void OnEntityAdded(EntityID e);
        void OnEntityRemoved(EntityID e);
        void OnAllEntitiesRemoved();

        Vector2 GetGravity() const;
        void SetGravity(const Vector2& pixelsPerSecSq);

        int GetSubStepCount() const { return m_subStepCount; }
        void SetSubStepCount(int count) { m_subStepCount = std::max(1, count); }

        bool GetEnableSleeping() const { return m_enableSleeping; }
        void SetEnableSleeping(bool enabled);

        bool GetEnableContinuous() const { return m_enableContinuous; }
        void SetEnableContinuous(bool enabled);

        void TeleportEntity(EntityID e);

        b2WorldId GetWorldId() const { return m_worldId; }

    private:
        ECS* m_ecs;
        b2WorldId m_worldId = b2_nullWorldId;
        int m_subStepCount = 4;
        bool m_enableSleeping = true;
        bool m_enableContinuous = true;

        void buildBody(EntityID e, const Transform2D* transform, RigidBody2D* rb);

        void syncFromBox2D();
        void processContacts();
    };
}