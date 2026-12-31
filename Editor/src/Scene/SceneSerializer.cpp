#include <Editor/Scene/SceneSerializer.h>

#include <Core/ECS/ECS.h>
#include <Core/Services.h>
#include <Core/Components.h>
#include <Core/Utilities/Json.h>
#include <Graphics/Texture.h>
#include <Graphics/Components.h>
#include <Physics/Components.h>
#include <World/Components.h>
#include <Runtime/ContentLoader.h>

#include <cstdio>
#include <cmath>
#include <array>

using namespace Nova;
using namespace Nova::Editor;

static ECS* s_ecs;
static ContentLoader* s_contentLoader;

namespace
{
    Json Vec2ToJson(const Vector2& v)
    {
        return Json::Object({ {"x", v.x}, {"y", v.y} });
    }

    Json SerializeBehaviorScript(const BehaviorScript& bs)
    {
        Json j = Json::Object();
        j["scriptPath"] = bs.scriptPath;
        j["behaviorName"] = bs.behaviorName;

        Json fields = bs.serializedFields.IsObject() ? bs.serializedFields : Json::Object();
        if (bs.instance)
        {
            JsonFieldWriter writer;
            bs.instance->ReflectFields(writer);
            fields = std::move(writer.data);
        }

        if (fields.IsObject() && !fields.Empty())
            j["fields"] = std::move(fields);

        return j;
    }

    Json SerializeTransform2D(const Transform2D& t)
    {
        Json j = Json::Object();
        j["position"] = Vec2ToJson(t.position);
        j["rotation"] = t.rotation;
        j["scale"] = Vec2ToJson(t.scale);
        return j;
    }

    Json SerializeSprite2D(const Sprite2D& s)
    {
        Json j = Json::Object();

        // Get texture path
        j["texturePath"] = s_contentLoader->GetTexturePath(s.texture);

        j["hframes"] = s.hframes;
        j["vframes"] = s.vframes;
        j["frame"] = s.frame;
        j["fliph"] = s.fliph;
        j["flipv"] = s.flipv;
        j["zIndex"] = s.zIndex;
        j["ySortOrigin"] = s.ySortOrigin;
        j["applyYSort"] = s.applyYSort;
        j["currentAnimation"] = s.GetAnimation();

        Json anims = Json::Object();
        for (const auto& [name, data] : s.animations)
        {
            anims[name] = Json::Object({
                {"frames", data.frames},
                {"speed",  data.speed}
            });
        }
        j["animations"] = anims;

        return j;
    }

    const char* ShapeToString(Shape2D shape)
    {
        switch (shape)
        {
        case Shape2D::CIRCLE:  return "Circle";
        case Shape2D::BOX:     return "Box";
        case Shape2D::CAPSULE: return "Capsule";
        default:               return "None";
        }
    }

    const char* BodyTypeToString(RigidBodyType2D type)
    {
        switch (type)
        {
        case RigidBodyType2D::Static:    return "Static";
        case RigidBodyType2D::Kinematic: return "Kinematic";
        default:                         return "Dynamic";
        }
    }

    Json SerializeRigidBody2D(const RigidBody2D& rb)
    {
        Json j = Json::Object();
        j["shape"] = ShapeToString(rb.GetShape());
        j["centerOffset"] = Vec2ToJson(rb.centerOffset);

        if (rb.GetShape() == Shape2D::CIRCLE)
        {
            j["radius"] = rb.GetRadius();
        }
        else if (rb.GetShape() == Shape2D::CAPSULE)
        {
            j["radius"] = rb.GetCapsuleRadius();
            j["height"] = rb.GetCapsuleHeight();
        }
        else if (rb.GetShape() == Shape2D::BOX)
        {
            j["width"] = rb.GetFullWidth();
            j["height"] = rb.GetFullHeight();
        }

        j["bodyType"] = BodyTypeToString(rb.GetBodyType());
        j["isSensor"] = rb.IsSensor();
        j["applyGravity"] = rb.ApplyGravity();
        j["density"] = rb.GetDensity();
        j["restitution"] = rb.GetRestitution();
        j["friction"] = rb.GetFriction();
        j["lockRotation"] = rb.LockRotation();
        j["linearDamping"] = rb.GetLinearDamping();
        j["angularDamping"] = rb.GetAngularDamping();
        j["layer"] = static_cast<unsigned>(rb.GetCollisionLayerRaw());
        j["mask"] = static_cast<unsigned>(rb.GetCollisionMaskRaw());

        return j;
    }

    // Helper to encode possibly-infinite boundary floats as JSON. Standard JSON
    // cannot represent INFINITY/-INFINITY (they're not valid JSON numbers), so
    // they're stored as sentinel strings and translated back on load.
    Json BoundaryValueToJson(float v)
    {
        if (std::isinf(v))
            return v > 0.0f ? Json("inf") : Json("-inf");
        return Json(v);
    }

    Json SerializeCamera2D(const Camera2D& c)
    {
        Json j = Json::Object();
        j["isMainCamera"] = c.isMain;
        j["zoom"] = c.GetZoom();

        std::array<float, 4> boundaries = c.GetBoundaries();
        j["boundaries"] = Json::Object({
            {"left",  BoundaryValueToJson(boundaries[0])},
            {"right", BoundaryValueToJson(boundaries[1])},
            {"up",    BoundaryValueToJson(boundaries[2])},
            {"down",  BoundaryValueToJson(boundaries[3])}
        });

        j["offset"] = Vec2ToJson(c.GetOffset());

        return j;
    }

    Json SerializeTilemap2D(const Tilemap2D& tm)
    {
        Json j = Json::Object();
        j["mapPath"] = tm.GetSourceMapPath();
        j["tileWidth"] = tm.GetTileWidth();
        j["tileHeight"] = tm.GetTileHeight();
        j["collisionLayer"] = tm.collisionLayer;
        j["collisionGids"] = tm.collisionGids;

        Json tilesets = Json::Array();
        for (const TilesetSource2D& src : tm.GetTilesetSources())
        {
            tilesets.PushBack(Json::Object({
                {"texturePath", src.texturePath},
                {"firstgid", src.firstgid}
            }));
        }

        j["tilesets"] = tilesets;
        return j;
    }
}

SceneSerializer::SceneSerializer()
{
    s_ecs = Services::Fetch<ECS>();
    s_contentLoader = Services::Fetch<ContentLoader>();
}

Json SceneSerializer::SerializeToJson(const Scene& scene) const
{
    Json root = Json::Object();
    root["version"] = 1;
    root["name"] = scene.GetName();

    Json entitiesArray = Json::Array();

    for (const SceneEntity& sceneEntity : scene.GetEntities())
    {
        if (!s_ecs->EntityExists(sceneEntity.id))
            continue;

        Json entityJson = Json::Object();
        entityJson["id"] = sceneEntity.id;
        entityJson["name"] = sceneEntity.name;
        entityJson["parentId"] = sceneEntity.parentId;

        Json components = Json::Object();

        // Add one block per known component type
        if (s_ecs->HasComponent<BehaviorScript>(sceneEntity.id))
        {
            components["BehaviorScript"] = SerializeBehaviorScript(
                *s_ecs->GetComponent<BehaviorScript>(sceneEntity.id));
        }

        if (s_ecs->HasComponent<Transform2D>(sceneEntity.id))
        {
            components["Transform2D"] = SerializeTransform2D(*s_ecs->GetComponent<Transform2D>(sceneEntity.id));
        }

        if (s_ecs->HasComponent<Camera2D>(sceneEntity.id))
        {
            components["Camera2D"] = SerializeCamera2D(*s_ecs->GetComponent<Camera2D>(sceneEntity.id));
        }

        if (s_ecs->HasComponent<Sprite2D>(sceneEntity.id))
        {
            components["Sprite2D"] = SerializeSprite2D(*s_ecs->GetComponent<Sprite2D>(sceneEntity.id));
        }

        if (s_ecs->HasComponent<RigidBody2D>(sceneEntity.id))
        {
            components["RigidBody2D"] = SerializeRigidBody2D(*s_ecs->GetComponent<RigidBody2D>(sceneEntity.id));
        }

        if (s_ecs->HasComponent<Tilemap2D>(sceneEntity.id))
        {
            components["Tilemap2D"] = SerializeTilemap2D(*s_ecs->GetComponent<Tilemap2D>(sceneEntity.id));
        }

        entityJson["components"] = std::move(components);
        entitiesArray.PushBack(std::move(entityJson));
    }

    root["entities"] = std::move(entitiesArray);
    return root;
}

bool SceneSerializer::Save(const Scene& scene, const std::filesystem::path& filePath)
{
    Json root = SerializeToJson(scene);

    // Ensure parent directories exist
    std::error_code ec;
    std::filesystem::create_directories(filePath.parent_path(), ec);
    if (ec)
    {
        Debug::LogError("Failed to create directories for '%s': %s\n",
            filePath.string().c_str(), ec.message().c_str());
        return false;
    }

    if (!root.SaveToFile(filePath.string(), 4))
    {
        Debug::LogError("Failed to open '%s' for writing\n", filePath.string().c_str());
        return false;
    }

    return true;
}