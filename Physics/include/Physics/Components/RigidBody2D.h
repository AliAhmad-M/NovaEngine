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
         * @brief Creates an empty, uninitialized 2D rigid body (Shape2D::NONE) until a shape is chosen.
         */
        RigidBody2D()
            : centerOffset(Vector2::ZERO)
            , m_shape(Shape2D::NONE)
            , m_bodyType(RigidBodyType2D::Dynamic)
            , m_density(1.0f)
            , m_restitution(0.2f)
            , m_friction(0.5f)
            , m_linearDamping(0.0f)
            , m_angularDamping(0.0f)
            , m_isSensor(false)
            , m_lockRotation(false)
            , m_applyGravity(true)
        {
            m_layer.set(0);
            m_mask.set(0);
        }

        /**
         * @brief Creates a circular 2D physics body.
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
            , m_density(std::max(0.0f, density))
            , m_restitution(std::clamp(restitution, 0.0f, 1.0f))
            , m_friction(std::clamp(friction, 0.0f, 1.0f))
            , m_linearDamping(std::max(0.0f, linearDamping))
            , m_angularDamping(std::max(0.0f, angularDamping))
            , m_isSensor(isSensor)
            , m_lockRotation(lockRotation)
            , m_applyGravity(true)
        {
            m_circleRadius = std::max(0.001f, r);
            m_layer.set(0);
            m_mask.set(0);
        }

        /**
         * @brief Creates a box-shaped 2D physics body.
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
            , m_density(std::max(0.0f, density))
            , m_restitution(std::clamp(restitution, 0.0f, 1.0f))
            , m_friction(std::clamp(friction, 0.0f, 1.0f))
            , m_linearDamping(std::max(0.0f, linearDamping))
            , m_angularDamping(std::max(0.0f, angularDamping))
            , m_isSensor(isSensor)
            , m_lockRotation(lockRotation)
            , m_applyGravity(true)
        {
            m_boxHalfW = std::max(0.001f, w * 0.5f);
            m_boxHalfH = std::max(0.001f, h * 0.5f);
            m_layer.set(0);
            m_mask.set(0);
        }

        /**
         * @brief Creates a vertical capsule-shaped 2D physics body.
         * @param centerOffset Shifting offset from the entity's position in pixels.
         * @param radius Radius of the capsule caps in pixels.
         * @param totalHeight Total height of the capsule from top cap to bottom cap in pixels (>= 2 * radius).
         */
        static RigidBody2D CreateCapsule(
            const Vector2& centerOffset,
            float radius,
            float totalHeight,
            RigidBodyType2D type = RigidBodyType2D::Dynamic,
            bool  isSensor = false,
            float density = 1.0f,
            float restitution = 0.2f,
            float friction = 0.5f,
            bool  lockRotation = false,
            float linearDamping = 0.0f,
            float angularDamping = 0.0f)
        {
            RigidBody2D rb;
            rb.centerOffset = centerOffset;
            rb.m_shape = Shape2D::CAPSULE;
            rb.m_capsuleRadius = std::max(0.001f, radius);
            rb.m_capsuleHeight = std::max(rb.m_capsuleRadius * 2.0f, totalHeight);
            rb.m_bodyType = type;
            rb.m_isSensor = isSensor;
            rb.m_density = std::max(0.0f, density);
            rb.m_restitution = std::clamp(restitution, 0.0f, 1.0f);
            rb.m_friction = std::clamp(friction, 0.0f, 1.0f);
            rb.m_lockRotation = lockRotation;
            rb.m_linearDamping = std::max(0.0f, linearDamping);
            rb.m_angularDamping = std::max(0.0f, angularDamping);
            rb.m_applyGravity = true;
            return rb;
        }

        /**
         * @brief Gets the geometric shape type assigned to this body.
         */
        Shape2D GetShape() const { return m_shape; }

        /**
         * @brief Returns true once a concrete collision shape (Circle, Box, or Capsule) has been assigned.
         */
        bool HasShape() const { return m_shape != Shape2D::NONE; }

        /**
         * @brief Sets the collision shape type and marks the Box2D body for rebuild.
         */
        void SetShape(Shape2D shape)
        {
            if (m_shape == shape) return;
            m_shape = shape;
            m_shapeDirty = true;
        }

        bool NeedsShapeRebuild() const { return m_shapeDirty; }
        bool ConsumeShapeRebuild()
        {
            bool d = m_shapeDirty;
            m_shapeDirty = false;
            return d;
        }

        /**
         * @brief Gets the stored circle radius.
         */
        float GetRadius() const { return m_shape == Shape2D::CIRCLE ? m_circleRadius : 0.0f; }

        /**
         * @brief Updates the circle radius dynamically.
         */
        void SetRadius(float radius, float currentScale = 1.0f)
        {
            m_circleRadius = std::max(0.001f, radius);
            if (m_shape != Shape2D::CIRCLE) return;

            if (B2_IS_NON_NULL(fixture))
            {
                b2Circle circle;
                circle.center = { 0.0f, 0.0f };
                circle.radius = (m_circleRadius * currentScale) / PHYSICS_PPM;

                b2Shape_SetCircle(fixture, &circle);
                synchronizeMassData();
            }
        }

        /**
         * @brief Gets the stored box half-width.
         */
        float GetHalfWidth()  const { return m_shape == Shape2D::BOX ? m_boxHalfW : 0.0f; }

        /**
         * @brief Gets the full box width.
         */
        float GetFullWidth()  const { return m_shape == Shape2D::BOX ? m_boxHalfW * 2.0f : 0.0f; }

        /**
         * @brief Gets the stored box half-height.
         */
        float GetHalfHeight() const { return m_shape == Shape2D::BOX ? m_boxHalfH : 0.0f; }

        /**
         * @brief Gets the full box height.
         */
        float GetFullHeight() const { return m_shape == Shape2D::BOX ? m_boxHalfH * 2.0f : 0.0f; }

        /**
         * @brief Updates the rectangle dimensions dynamically.
         */
        void SetDimensions(float w, float h, const Vector2& currentScale = Vector2::ONE)
        {
            m_boxHalfW = std::max(0.001f, w * 0.5f);
            m_boxHalfH = std::max(0.001f, h * 0.5f);
            if (m_shape != Shape2D::BOX) return;

            if (B2_IS_NON_NULL(fixture))
            {
                float scaledHalfW = (m_boxHalfW * currentScale.x) / PHYSICS_PPM;
                float scaledHalfH = (m_boxHalfH * currentScale.y) / PHYSICS_PPM;
                b2Polygon polygon = b2MakeBox(scaledHalfW, scaledHalfH);

                b2Shape_SetPolygon(fixture, &polygon);
                synchronizeMassData();
            }
        }

        /**
         * @brief Gets the capsule end-cap radius in pixels (or 0 if not a capsule).
         */
        float GetCapsuleRadius() const { return m_shape == Shape2D::CAPSULE ? m_capsuleRadius : 0.0f; }

        /**
         * @brief Gets the capsule total height in pixels (or 0 if not a capsule).
         */
        float GetCapsuleHeight() const { return m_shape == Shape2D::CAPSULE ? m_capsuleHeight : 0.0f; }

        /**
         * @brief Gets half the distance between the two capsule cap centers in pixels.
         */
        float GetCapsuleHalfSegment() const
        {
            if (m_shape != Shape2D::CAPSULE) return 0.0f;
            return std::max(0.0f, m_capsuleHeight * 0.5f - m_capsuleRadius);
        }

        /**
         * @brief Updates the capsule dimensions dynamically.
         * @param radius Cap radius in pixels.
         * @param totalHeight Total height from top cap to bottom cap in pixels (clamped to >= 2 * radius).
         */
        void SetCapsuleDimensions(float radius, float totalHeight, const Vector2& currentScale = Vector2::ONE)
        {
            m_capsuleRadius = std::max(0.001f, radius);
            m_capsuleHeight = std::max(m_capsuleRadius * 2.0f, totalHeight);
            if (m_shape != Shape2D::CAPSULE) return;

            if (B2_IS_NON_NULL(fixture))
            {
                const float sx = std::abs(currentScale.x);
                const float sy = std::abs(currentScale.y);
                const float rMeters = std::max(0.001f, (m_capsuleRadius * sx) / PHYSICS_PPM);
                const float halfHMeters = (m_capsuleHeight * 0.5f * sy) / PHYSICS_PPM;
                const float halfSegMeters = std::max(0.0f, halfHMeters - rMeters);

                b2Capsule capsule;
                capsule.center1 = { 0.0f, -halfSegMeters };
                capsule.center2 = { 0.0f,  halfSegMeters };
                capsule.radius = rMeters;

                b2Shape_SetCapsule(fixture, &capsule);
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
            static const char* shapeNames[] = { "None", "Circle", "Box", "Capsule" };
            auto shapeToIndex = [](Shape2D s) -> int
            {
                switch (s)
                {
                case Shape2D::CIRCLE:  return 1;
                case Shape2D::BOX:     return 2;
                case Shape2D::CAPSULE: return 3;
                default:               return 0;
                }
            };
            auto indexToShape = [](int idx) -> Shape2D
            {
                switch (idx)
                {
                case 1:  return Shape2D::CIRCLE;
                case 2:  return Shape2D::BOX;
                case 3:  return Shape2D::CAPSULE;
                default: return Shape2D::NONE;
                }
            };

            visitor.Enum("Shape",
                [this, &shapeToIndex] { return shapeToIndex(m_shape); },
                [this, &indexToShape](int v) { SetShape(indexToShape(std::clamp(v, 0, 3))); },
                shapeNames, 4);

            const bool hasShape = HasShape();
            if (!hasShape)
                visitor.ReadOnly("Status", "Choose a shape to initialize");

            visitor.Disabled(!hasShape, [&]()
                {
                    visitor.Vec2("Center Offset", &centerOffset);

                    if (m_shape == Shape2D::CIRCLE)
                    {
                        visitor.Float("Radius",
                            [this] { return GetRadius(); },
                            [this](float v) { SetRadius(v); },
                            0.5f);
                    }
                    else if (m_shape == Shape2D::CAPSULE)
                    {
                        visitor.Float("Radius",
                            [this] { return GetCapsuleRadius(); },
                            [this](float v) { SetCapsuleDimensions(v, GetCapsuleHeight()); },
                            0.5f);

                        visitor.Float("Height",
                            [this] { return GetCapsuleHeight(); },
                            [this](float v) { SetCapsuleDimensions(GetCapsuleRadius(), v); },
                            0.5f);
                    }
                    else if (m_shape == Shape2D::BOX)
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

        Shape2D m_shape = Shape2D::NONE;
        float m_circleRadius  = PHYSICS_PPM * 0.5f;
        float m_boxHalfW      = PHYSICS_PPM * 0.5f;
        float m_boxHalfH      = PHYSICS_PPM * 0.5f;
        float m_capsuleRadius = PHYSICS_PPM * 0.25f;
        float m_capsuleHeight = PHYSICS_PPM;
        bool  m_shapeDirty    = false;

        RigidBodyType2D m_bodyType = RigidBodyType2D::Dynamic;

        float m_density = 1.0f;
        float m_restitution = 0.2f;
        float m_friction = 0.5f;
        float m_linearDamping = 0.0f;
        float m_angularDamping = 0.0f;

        bool m_isSensor = false;
        bool m_lockRotation = false;
        bool m_applyGravity = true;

        std::bitset<8> m_layer;
        std::bitset<8> m_mask;
    };
}