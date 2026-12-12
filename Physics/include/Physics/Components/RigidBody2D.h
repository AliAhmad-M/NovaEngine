#pragma once

#include <Core/Utilities/Vector2.h>
#include <Core/Utilities/Shape2D.h>
#include <box2d/box2d.h>
#include <bitset>
#include <algorithm>

namespace Nova
{
    static constexpr float PHYSICS_PPM = 64.0f;

    /** @brief Defines how a 2D physics body is simulated (Static, Dynamic, or Kinematic). */
    enum class RigidBodyType2D { Static = 0, Dynamic = 1, Kinematic = 2 };

    /** @brief Represents a 2D rigid body component backed by Box2D. */
    struct RigidBody2D
    {
    public:
        b2BodyId  body = b2_nullBodyId;
        b2ShapeId fixture = b2_nullShapeId;

        Vector2 centerOffset;
        Vector2 normal = Vector2::ZERO;
        bool isColliding = false;

        Vector2 moveVelocity = Vector2::ZERO;
        Vector2 slideVelocity = Vector2::ZERO;
        bool moveRequested = false;

        Vector2 lastSyncedPosition;
        float   lastSyncedRotation = 0.0f;
        Vector2 lastSyncedScale = Vector2(1.0f, 1.0f);

        /**
         * @brief Creates a circular 2D physics body.
         * @param centerOffset Shifting offset from the entity's position in pixels.
         * @param r Full radius of the circle in pixels.
         * @param type Static, Dynamic, or Kinematic simulation mode.
         * @param isSensor If true, objects pass through without collision resolution while still triggering events.
         * @param density Mass per unit area in kilograms per meter squared.
         * @param restitution Bounciness coefficient clamped between 0 and 1.
         * @param friction Surface friction coefficient clamped between 0 and 1.
         * @param lockRotation If true, prevents forces from rotating the body.
         * @param linearDamping Damping applied to reduce linear velocity over time.
         * @param angularDamping Damping applied to reduce angular velocity over time.
         */
        RigidBody2D(
            const Vector2& centerOffset,
            float r,
            RigidBodyType2D type = RigidBodyType2D::Dynamic,
            bool  isSensor = false,
            float density = 1.0f,
            float restitution = 0.2f,
            float friction = 0.5f,
            bool  lockRotation = false,
            float linearDamping = 0.0f,
            float angularDamping = 0.0f
        )
            : centerOffset(centerOffset)
            , m_shape(Shape2D::CIRCLE)
            , m_bodyType(type)
            , m_isSensor(isSensor)
            , m_density(std::max(0.0f, density))
            , m_restitution(std::clamp(restitution, 0.0f, 1.0f))
            , m_friction(std::clamp(friction, 0.0f, 1.0f))
            , m_lockRotation(lockRotation)
            , m_linearDamping(std::max(0.0f, linearDamping))
            , m_angularDamping(std::max(0.0f, angularDamping))
        {
            m_circle.radius = std::max(0.001f, r);
            m_layer.set(0);
            m_mask.set(0);
        }

        /**
         * @brief Creates a box-shaped 2D physics body.
         * @param centerOffset Shifting offset from the entity's position in pixels.
         * @param w Total width of the box in pixels.
         * @param h Total height of the box in pixels.
         * @param type Static, Dynamic, or Kinematic simulation mode.
         * @param isSensor If true, objects pass through without collision resolution while still triggering events.
         * @param density Mass per unit area in kilograms per meter squared.
         * @param restitution Bounciness coefficient clamped between 0 and 1.
         * @param friction Surface friction coefficient clamped between 0 and 1.
         * @param lockRotation If true, prevents forces from rotating the body.
         * @param linearDamping Damping applied to reduce linear velocity over time.
         * @param angularDamping Damping applied to reduce angular velocity over time.
         */
        RigidBody2D(
            const Vector2& centerOffset,
            float w,
            float h,
            RigidBodyType2D type = RigidBodyType2D::Dynamic,
            bool  isSensor = false,
            float density = 1.0f,
            float restitution = 0.2f,
            float friction = 0.5f,
            bool  lockRotation = false,
            float linearDamping = 0.0f,
            float angularDamping = 0.0f
        )
            : centerOffset(centerOffset)
            , m_shape(Shape2D::BOX)
            , m_bodyType(type)
            , m_isSensor(isSensor)
            , m_density(std::max(0.0f, density))
            , m_restitution(std::clamp(restitution, 0.0f, 1.0f))
            , m_friction(std::clamp(friction, 0.0f, 1.0f))
            , m_lockRotation(lockRotation)
            , m_linearDamping(std::max(0.0f, linearDamping))
            , m_angularDamping(std::max(0.0f, angularDamping))
        {
            m_box.halfW = std::max(0.001f, w * 0.5f);
            m_box.halfH = std::max(0.001f, h * 0.5f);
            m_layer.set(0);
            m_mask.set(0);
        }

        /**
         * @brief Gets the geometric shape type assigned to this body.
         * @return Shape2D classification flag.
         */
        Shape2D GetShape() const { return m_shape; }

        /**
         * @brief Gets the stored circle radius.
         * @return Radius in pixels, or 0.0f if the shape is not a circle.
         */
        float GetRadius() const { return m_shape == Shape2D::CIRCLE ? m_circle.radius : 0.0f; }

        /**
         * @brief Updates the circle radius dynamically.
         * @param radius New radius in pixels.
         * @param currentScale Optional uniform scale multiplier.
         */
        void SetRadius(float radius, float currentScale = 1.0f)
        {
            if (m_shape != Shape2D::CIRCLE) return;
            m_circle.radius = std::max(0.001f, radius);

            if (B2_IS_NON_NULL(fixture))
            {
                // The body origin is the shape center, so the shape has no local offset
                b2Circle circle;
                circle.center = { 0.0f, 0.0f };
                circle.radius = (m_circle.radius * currentScale) / PHYSICS_PPM;

                b2Shape_SetCircle(fixture, &circle);
                synchronizeMassData();
            }
        }

        /**
         * @brief Gets the stored box half-width.
         * @return Half-width in pixels, or 0.0f if the shape is not a box.
         */
        float GetHalfWidth()  const { return m_shape == Shape2D::BOX ? m_box.halfW : 0.0f; }

        /**
         * @brief Gets the full box width.
         * @return Full width in pixels, or 0.0f if the shape is not a box.
         */
        float GetFullWidth()  const { return m_shape == Shape2D::BOX ? m_box.halfW * 2.0f : 0.0f; }

        /**
         * @brief Gets the stored box half-height.
         * @return Half-height in pixels, or 0.0f if the shape is not a box.
         */
        float GetHalfHeight() const { return m_shape == Shape2D::BOX ? m_box.halfH : 0.0f; }

        /**
         * @brief Gets the full box height.
         * @return Full height in pixels, or 0.0f if the shape is not a box.
         */
        float GetFullHeight() const { return m_shape == Shape2D::BOX ? m_box.halfH * 2.0f : 0.0f; }

        /**
         * @brief Updates the rectangle dimensions dynamically.
         * @param w New total width in pixels.
         * @param h New total height in pixels.
         * @param currentScale Optional per-axis scale multiplier.
         */
        void SetDimensions(float w, float h, const Vector2& currentScale = Vector2::ONE)
        {
            if (m_shape != Shape2D::BOX) return;
            m_box.halfW = std::max(0.001f, w * 0.5f);
            m_box.halfH = std::max(0.001f, h * 0.5f);

            if (B2_IS_NON_NULL(fixture))
            {
                // The body origin is the shape center, so the shape has no local offset
                float scaledHalfW = (m_box.halfW * currentScale.x) / PHYSICS_PPM;
                float scaledHalfH = (m_box.halfH * currentScale.y) / PHYSICS_PPM;
                b2Polygon polygon = b2MakeBox(scaledHalfW, scaledHalfH);

                b2Shape_SetPolygon(fixture, &polygon);
                synchronizeMassData();
            }
        }

        /**
         * @brief Gets the body's simulation type.
         * @return Current RigidBodyType2D mode.
         */
        RigidBodyType2D GetBodyType() const { return m_bodyType; }

        /**
         * @brief Changes the body's simulation type and updates the live Box2D body if present.
         * @param type New simulation mode (Static, Dynamic, or Kinematic).
         */
        void SetBodyType(RigidBodyType2D type)
        {
            m_bodyType = type;
            if (B2_IS_NON_NULL(body))
            {
                b2Body_SetType(body, toBox2DType(m_bodyType));
                synchronizeMassData();
            }
        }

        /**
         * @brief Checks whether the body type is Static.
         * @return True if Static, false otherwise.
         */
        bool IsStatic()    const { return m_bodyType == RigidBodyType2D::Static; }

        /**
         * @brief Checks whether the body type is Dynamic.
         * @return True if Dynamic, false otherwise.
         */
        bool IsDynamic()   const { return m_bodyType == RigidBodyType2D::Dynamic; }

        /**
         * @brief Checks whether the body type is Kinematic.
         * @return True if Kinematic, false otherwise.
         */
        bool IsKinematic() const { return m_bodyType == RigidBodyType2D::Kinematic; }

        /**
         * @brief Gets the complete collision layer bitset.
         * @return Raw 8-bit collision layer bitmask.
         */
        uint8_t GetCollisionLayerRaw() const { return static_cast<uint8_t>(m_layer.to_ulong()); }

        /**
         * @brief Gets the complete collision mask bitset.
         * @return Raw 8-bit collision filter bitmask.
         */
        uint8_t GetCollisionMaskRaw()  const { return static_cast<uint8_t>(m_mask.to_ulong()); }

        /**
         * @brief Overwrites the entire collision layer bitset.
         * @param rawLayer Byte value representing the new layer flags.
         */
        void SetCollisionLayerRaw(uint8_t rawLayer) { m_layer = std::bitset<8>(rawLayer); synchronizeFilterData(); }

        /**
         * @brief Overwrites the entire collision mask bitset.
         * @param rawMask Byte value representing the new mask flags.
         */
        void SetCollisionMaskRaw(uint8_t rawMask) { m_mask = std::bitset<8>(rawMask);  synchronizeFilterData(); }

        /**
         * @brief Sets or clears a single bit in the collision layer.
         * @param index Bit index to modify (0 to 7).
         * @param value True to enable the layer bit, false to clear it.
         */
        void SetCollisionLayer(uint8_t index, bool value) { if (index < 8) { m_layer.set(index, value); synchronizeFilterData(); } }

        /**
         * @brief Sets or clears a single bit in the collision mask.
         * @param index Bit index to modify (0 to 7).
         * @param value True to enable the mask bit, false to clear it.
         */
        void SetCollisionMask(uint8_t index, bool value) { if (index < 8) { m_mask.set(index, value);  synchronizeFilterData(); } }

        /**
         * @brief Reads the state of a specific bit from the collision layer.
         * @param index Bit index to query (0 to 7).
         * @return True if the bit is set and within bounds, false otherwise.
         */
        bool GetCollisionLayer(uint8_t index) const { return index < 8 && m_layer.test(index); }

        /**
         * @brief Reads the state of a specific bit from the collision mask.
         * @param index Bit index to query (0 to 7).
         * @return True if the bit is set and within bounds, false otherwise.
         */
        bool GetCollisionMask(uint8_t index) const { return index < 8 && m_mask.test(index); }

        /**
         * @brief Checks whether this body acts as a trigger sensor without collision resolution.
         * @return True if the body is a sensor, false otherwise.
         */
        bool IsSensor() const { return m_isSensor; }

        /**
         * @brief Toggles whether the body resolves physical collisions or acts as a sensor.
         * @param isSensor True to make it a sensor, false to enable physical collision resolution.
         */
        void SetSensor(bool isSensor)
        {
            m_isSensor = isSensor;
        }

        /**
         * @brief Checks whether world gravity affects this body.
         * @return True if gravity is applied, false otherwise.
         */
        bool ApplyGravity() const { return m_applyGravity; }

        /**
         * @brief Toggles whether world gravity affects this body.
         * @param apply True to enable gravity on the body, false to ignore gravity.
         */
        void SetApplyGravity(bool apply)
        {
            m_applyGravity = apply;
            if (B2_IS_NON_NULL(body))
            {
                b2Body_SetGravityScale(body, m_applyGravity ? 1.0f : 0.0f);
                if (m_applyGravity) b2Body_SetAwake(body, true);
            }
        }

        /**
         * @brief Checks whether rotation is locked for this body.
         * @return True if rotation is fixed, false otherwise.
         */
        bool LockRotation() const { return m_lockRotation; }

        /**
         * @brief Toggles whether this body is prevented from rotating.
         * @param lock True to lock rotation, false to allow rotation.
         */
        void SetLockRotation(bool lock)
        {
            m_lockRotation = lock;
            if (B2_IS_NON_NULL(body)) b2Body_SetFixedRotation(body, m_lockRotation);
        }

        /**
         * @brief Gets the body's mass per unit area.
         * @return Density value in kilograms per meter squared.
         */
        float GetDensity() const { return m_density; }

        /**
         * @brief Sets the body's density and updates mass data.
         * @param density Non-negative density value.
         */
        void SetDensity(float density)
        {
            m_density = std::max(0.0f, density);
            if (B2_IS_NON_NULL(fixture))
                b2Shape_SetDensity(fixture, m_density, true);
        }

        /**
         * @brief Gets the body's bounciness coefficient.
         * @return Restitution value between 0.0f and 1.0f.
         */
        float GetRestitution() const { return m_restitution; }

        /**
         * @brief Sets the body's bounciness coefficient.
         * @param restitution Restitution coefficient clamped between 0.0f and 1.0f.
         */
        void SetRestitution(float restitution)
        {
            m_restitution = std::clamp(restitution, 0.0f, 1.0f);
            if (B2_IS_NON_NULL(fixture)) b2Shape_SetRestitution(fixture, m_restitution);
        }

        /**
         * @brief Gets the surface friction coefficient.
         * @return Friction value between 0.0f and 1.0f.
         */
        float GetFriction() const { return m_friction; }

        /**
         * @brief Sets the surface friction coefficient.
         * @param friction Friction coefficient clamped between 0.0f and 1.0f.
         */
        void SetFriction(float friction)
        {
            m_friction = std::clamp(friction, 0.0f, 1.0f);
            if (B2_IS_NON_NULL(fixture)) b2Shape_SetFriction(fixture, m_friction);
        }

        /**
         * @brief Gets the linear damping coefficient.
         * @return Linear damping value.
         */
        float GetLinearDamping() const { return m_linearDamping; }

        /**
         * @brief Sets the linear damping coefficient.
         * @param damping Non-negative damping value that reduces linear velocity over time.
         */
        void SetLinearDamping(float damping)
        {
            m_linearDamping = std::max(0.0f, damping);
            if (B2_IS_NON_NULL(body)) b2Body_SetLinearDamping(body, m_linearDamping);
        }

        /**
         * @brief Gets the angular damping coefficient.
         * @return Angular damping value.
         */
        float GetAngularDamping() const { return m_angularDamping; }

        /**
         * @brief Sets the angular damping coefficient.
         * @param damping Non-negative damping value that reduces angular velocity over time.
         */
        void SetAngularDamping(float damping)
        {
            m_angularDamping = std::max(0.0f, damping);
            if (B2_IS_NON_NULL(body)) b2Body_SetAngularDamping(body, m_angularDamping);
        }

        /**
         * @brief Requests a kinematic move for the next physics step (Kinematic bodies only).
         * @param velocity Desired velocity in pixels per second.
         */
        void MoveAndSlide(const Vector2& velocity)
        {
            moveVelocity = velocity;
            moveRequested = true;
        }

        /**
         * @brief Gets the resulting velocity from the last MoveAndSlide after collision clipping.
         * @return Clipped slide velocity in pixels per second.
         */
        Vector2 GetSlideVelocity() const { return slideVelocity; }

        /**
         * @brief Checks whether the body is in contact with a floor surface.
         * @return True if the collision normal points upward (normal.y < -0.5f), false otherwise.
         */
        bool IsOnFloor()     const { return normal.y < -0.5f; }

        /**
         * @brief Checks whether the body is in contact with a ceiling surface.
         * @return True if the collision normal points downward (normal.y > 0.5f), false otherwise.
         */
        bool IsOnCeiling()   const { return normal.y > 0.5f; }

        /**
         * @brief Checks whether the body is in contact with a wall on its left.
         * @return True if the collision normal points right (normal.x > 0.5f), false otherwise.
         */
        bool IsOnLeftWall()  const { return normal.x > 0.5f; }

        /**
         * @brief Checks whether the body is in contact with a wall on its right.
         * @return True if the collision normal points left (normal.x < -0.5f), false otherwise.
         */
        bool IsOnRightWall() const { return normal.x < -0.5f; }

        /**
         * @brief Checks whether the underlying Box2D body handle is valid.
         * @return True if the Box2D body ID is non-null, false otherwise.
         */
        bool IsValid() const { return B2_IS_NON_NULL(body); }

        /**
         * @brief Applies a continuous linear force to the center of mass.
         * @param f Force vector in pixel units.
         */
        void ApplyForce(const Vector2& f) const
        {
            if (B2_IS_NON_NULL(body))
                b2Body_ApplyForceToCenter(body, { f.x / PHYSICS_PPM, f.y / PHYSICS_PPM }, true);
        }

        /**
         * @brief Applies a continuous angular torque to the body.
         * @param torque Torque scalar value.
         */
        void ApplyTorque(float torque) const
        {
            if (B2_IS_NON_NULL(body))
                b2Body_ApplyTorque(body, torque, true);
        }

        /**
         * @brief Applies an instantaneous linear impulse to the center of mass.
         * @param impulse Impulse vector in pixel units.
         */
        void ApplyImpulse(const Vector2& impulse) const
        {
            if (B2_IS_NON_NULL(body))
                b2Body_ApplyLinearImpulseToCenter(body, { impulse.x / PHYSICS_PPM, impulse.y / PHYSICS_PPM }, true);
        }

        /**
         * @brief Gets the body's current linear velocity.
         * @return Linear velocity in pixels per second, or Vector2::ZERO if invalid.
         */
        Vector2 GetLinearVelocity() const
        {
            if (B2_IS_NULL(body)) return Vector2::ZERO;
            b2Vec2 v = b2Body_GetLinearVelocity(body);
            return { v.x * PHYSICS_PPM, v.y * PHYSICS_PPM };
        }

        /**
         * @brief Sets the body's linear velocity.
         * @param v Target linear velocity in pixels per second.
         */
        void SetLinearVelocity(const Vector2& v) const
        {
            if (B2_IS_NON_NULL(body))
                b2Body_SetLinearVelocity(body, { v.x / PHYSICS_PPM, v.y / PHYSICS_PPM });
        }

        /**
         * @brief Gets the body's current angular velocity.
         * @return Angular velocity in radians per second, or 0.0f if invalid.
         */
        float GetAngularVelocity() const
        {
            return B2_IS_NON_NULL(body) ? b2Body_GetAngularVelocity(body) : 0.0f;
        }

        /**
         * @brief Sets the body's angular velocity.
         * @param radPerSec Target angular velocity in radians per second.
         */
        void SetAngularVelocity(float radPerSec) const
        {
            if (B2_IS_NON_NULL(body)) b2Body_SetAngularVelocity(body, radPerSec);
        }

        void ReflectFields(Inspectables& visitor)
        {
            visitor.Vec2("Center Offset", &centerOffset);

            if (m_shape == Shape2D::CIRCLE)
            {
                visitor.Float("Radius",
                    [this] { return GetRadius(); },
                    [this](float v) { SetRadius(v); },
                    0.5f);
            }
            else
            {
                visitor.Float("Width",
                    [this] { return GetFullWidth(); },
                    [this](float v) { SetDimensions(v, GetFullHeight()); },
                    0.5f);

                visitor.Float("Height",
                    [this] { return GetFullHeight(); },
                    [this](float v) { SetDimensions(GetFullWidth(), v); },
                    0.5f);
            }

            static const char* bodyTypeNames[] = { "Static", "Dynamic", "Kinematic" };
            visitor.Enum("Body Type",
                [this] { return static_cast<int>(m_bodyType); },
                [this](int v) { SetBodyType(static_cast<RigidBodyType2D>(std::clamp(v, 0, 2))); },
                bodyTypeNames, 3);

            visitor.Bool("Sensor",
                [this] { return IsSensor(); },
                [this](bool v) { SetSensor(v); });

            visitor.Float("Restitution",
                [this] { return GetRestitution(); },
                [this](float v) { SetRestitution(v); },
                0.01f, 0.0f, 1.0f);

            visitor.Float("Friction",
                [this] { return GetFriction(); },
                [this](float v) { SetFriction(v); },
                0.01f, 0.0f, 1.0f);

            visitor.Disabled(!IsDynamic(), [&]()
                {
                    visitor.Bool("Apply Gravity",
                        [this] { return ApplyGravity(); },
                        [this](bool v) { SetApplyGravity(v); });

                    visitor.Float("Density",
                        [this] { return GetDensity(); },
                        [this](float v) { SetDensity(v); });

                    visitor.Bool("Lock Rotation",
                        [this] { return LockRotation(); },
                        [this](bool v) { SetLockRotation(v); });

                    visitor.Float("Linear Damping",
                        [this] { return GetLinearDamping(); },
                        [this](float v) { SetLinearDamping(v); });

                    visitor.Float("Angular Damping",
                        [this] { return GetAngularDamping(); },
                        [this](float v) { SetAngularDamping(v); });
                });
        }

    private:
        static b2BodyType toBox2DType(RigidBodyType2D type)
        {
            switch (type)
            {
            case RigidBodyType2D::Static:    return b2_staticBody;
            case RigidBodyType2D::Kinematic: return b2_kinematicBody;
            default:                         return b2_dynamicBody;
            }
        }

        void synchronizeMassData()
        {
            if (B2_IS_NON_NULL(body)) b2Body_ApplyMassFromShapes(body);
        }

        void synchronizeFilterData()
        {
            if (B2_IS_NON_NULL(fixture))
            {
                b2Filter filter = b2DefaultFilter();
                filter.categoryBits = static_cast<uint64_t>(m_layer.to_ulong());
                filter.maskBits = static_cast<uint64_t>(m_mask.to_ulong());
                b2Shape_SetFilter(fixture, filter);
            }
        }

        Shape2D m_shape;
        union
        {
            struct { float radius; } m_circle;
            struct { float halfW; float halfH; } m_box;
        };

        RigidBodyType2D m_bodyType;

        float m_density;
        float m_restitution;
        float m_friction;
        float m_linearDamping;
        float m_angularDamping;

        bool m_isSensor;
        bool m_lockRotation;
        bool m_applyGravity = true;

        std::bitset<8> m_layer;
        std::bitset<8> m_mask;
    };
}