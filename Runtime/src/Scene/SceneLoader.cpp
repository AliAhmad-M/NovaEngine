#include <Runtime/Scene/SceneLoader.h>
#include <Core/ECS/ECS.h>
#include <Core/Services.h>
#include <Core/Components.h>
#include <Graphics/Components.h>
#include <Physics/Components.h>
#include <World/Components.h>
#include <Runtime/ContentLoader.h>

#include <sstream>
#include <cstdio>
#include <cmath>
#include <array>
#include <unordered_map>

using namespace Nova;

namespace
{
    ContentLoader* s_loader = nullptr;

    float BoundaryValueFromJson(const Json& j)
    {
        if (j.IsString())
        {
            const std::string& s = j.AsString();
            if (s == "inf")  return  INFINITY;
            if (s == "-inf") return -INFINITY;
            return 0.0f;
        }
        return j.Get<float>();
    }

    // Reads "bodyType" ("Static" / "Dynamic" / "Kinematic").
    // Scenes saved before body types existed only have "isStatic", so fall back to that
    RigidBodyType2D BodyTypeFromJson(const Json& j)
    {
        if (j.Contains("bodyType") && j["bodyType"].IsString())
        {
            const std::string& s = j["bodyType"].AsString();
            if (s == "Static")    return RigidBodyType2D::Static;
            if (s == "Kinematic") return RigidBodyType2D::Kinematic;
            if (s == "Dynamic")   return RigidBodyType2D::Dynamic;

            Debug::LogWarn("Unknown bodyType '%s', defaulting to Dynamic", s.c_str());
            return RigidBodyType2D::Dynamic;
        }

        return j.Value("isStatic", false) ? RigidBodyType2D::Static : RigidBodyType2D::Dynamic;
    }

    BehaviorScript DeserializeBehaviorScript(const Json& j)
    {
        BehaviorScript bs;
        bs.scriptPath = j.Value("scriptPath", "");
        bs.behaviorName = j.Value("behaviorName", "");
        if (j.Contains("fields") && j["fields"].IsObject())
            bs.serializedFields = j["fields"];
        return bs;
    }

    Transform2D DeserializeTransform2D(const Json& j)
    {
        Transform2D t;
        t.position = { j["position"]["x"].Get<float>(), j["position"]["y"].Get<float>() };
        t.rotation = j["rotation"].Get<float>();
        t.scale = { j["scale"]["x"].Get<float>(),    j["scale"]["y"].Get<float>() };
        return t;
    }

    Camera2D DeserializeCamera2D(const Json& j)
    {
        Camera2D c;
        c.isMain = j["isMainCamera"].Get<bool>();
        c.SetZoom(j["zoom"].Get<float>());

        std::array<float, 4> boundaries =
        {
            BoundaryValueFromJson(j["boundaries"]["left"]),
            BoundaryValueFromJson(j["boundaries"]["right"]),
            BoundaryValueFromJson(j["boundaries"]["up"]),
            BoundaryValueFromJson(j["boundaries"]["down"])
        };
        c.SetBoundaries(boundaries);
        c.SetOffset({ j["offset"]["x"].Get<float>(), j["offset"]["y"].Get<float>() });
        return c;
    }

    Sprite2D DeserializeSprite2D(const Json& j)
    {
        Sprite2D s;

        std::string texPath = j["texturePath"].Get<std::string>();
        if (!texPath.empty())
            s.texture = s_loader->LoadTexture(texPath);

        s.hframes = j["hframes"].Get<int>();
        s.vframes = j["vframes"].Get<int>();
        s.frame = j["frame"].Get<int>();
        s.fliph = j["fliph"].Get<bool>();
        s.flipv = j["flipv"].Get<bool>();
        s.ySortOrigin = j["ySortOrigin"].Get<float>();
        s.applyYSort = j["applyYSort"].Get<bool>();
        s.zIndex = j["zIndex"].Get<int>();

        for (const auto& [name, data] : j["animations"].AsObject())
        {
            Sprite2DAnimationData anim;
            anim.frames = data["frames"].Get<std::vector<int>>();
            anim.speed = data["speed"].Get<float>();
            s.animations[name] = anim;
        }

        std::string currentAnim = j.Value("currentAnimation", "");
        if (!currentAnim.empty() && s.animations.count(currentAnim))
            s.SetAnimation(currentAnim);

        return s;
    }

    RigidBody2D DeserializeRigidBody2D(const Json& j)
    {
        Vector2 offset = { j["centerOffset"]["x"].Get<float>(),
                           j["centerOffset"]["y"].Get<float>() };

        const std::string shapeStr = j.Value("shape", std::string("None"));
        RigidBody2D rb;
        if (shapeStr == "Circle")
        {
            rb = RigidBody2D(offset, j.Value("radius", PHYSICS_PPM * 0.5f));
        }
        else if (shapeStr == "Box")
        {
            rb = RigidBody2D(offset,
                j.Value("width", PHYSICS_PPM),
                j.Value("height", PHYSICS_PPM));
        }
        else if (shapeStr == "Capsule")
        {
            rb = RigidBody2D::CreateCapsule(offset,
                j.Value("radius", PHYSICS_PPM * 0.25f),
                j.Value("height", PHYSICS_PPM));
        }
        else
        {
            rb.centerOffset = offset;
        }

        rb.SetBodyType(BodyTypeFromJson(j));
        rb.SetSensor(j.Value("isSensor", false));
        rb.SetApplyGravity(j.Value("applyGravity", true));
        rb.SetDensity(j.Value("density", 1.0f));
        rb.SetRestitution(j.Value("restitution", 0.2f));
        rb.SetFriction(j.Value("friction", 0.5f));
        rb.SetLockRotation(j.Value("lockRotation", false));
        rb.SetLinearDamping(j.Value("linearDamping", 0.0f));
        rb.SetAngularDamping(j.Value("angularDamping", 0.0f));

        // The serializer writes these, so read them back (defaults match the constructor)
        rb.SetCollisionLayerRaw(static_cast<uint8_t>(j.Value("layer", (unsigned)rb.GetCollisionLayerRaw())));
        rb.SetCollisionMaskRaw(static_cast<uint8_t>(j.Value("mask", (unsigned)rb.GetCollisionMaskRaw())));

        return rb;
    }

    Tilemap2D DeserializeTilemap2D(const Json& j)
    {
        Tilemap2D tm(j["tileWidth"].Get<int>(), j["tileHeight"].Get<int>());

        for (const auto& ts : j["tilesets"])
        {
            std::string texPath = ts["texturePath"].Get<std::string>();
            int firstgid = ts["firstgid"].Get<int>();
            const Texture* tex = s_loader->LoadTexture(texPath);
            if (tex) tm.AddTileset(tex, texPath, firstgid);
            else     Debug::LogError("Missing tileset texture: %s", texPath.c_str());
        }

        std::string mapPath = j["mapPath"].Get<std::string>();
        if (!mapPath.empty())
        {
            if (const Json* mapJson = s_loader->LoadJson(mapPath, true))
                tm.LoadTilemap(*mapJson, mapPath);
        }

        tm.collisionLayer = j.Value("collisionLayer", 0);
        tm.collisionGids = j.Value("collisionGids", std::string{});

        if (!tm.collisionGids.empty())
        {
            std::vector<int> ids;
            std::istringstream ss(tm.collisionGids);
            std::string tok;
            while (std::getline(ss, tok, ','))
                try { ids.push_back(std::stoi(tok)); }
            catch (...) {}
            if (!ids.empty())
                tm.GenerateCollisionData(tm.collisionLayer, ids);
        }

        return tm;
    }
}

bool SceneLoader::Load(const std::string& path, std::vector<LoadedEntity>* outEntities)
{
    s_loader = Services::Fetch<ContentLoader>();

    const Json* rootPtr = s_loader ? s_loader->LoadJson(path, true) : nullptr;
    if (!rootPtr || !rootPtr->IsObject())
    {
        Debug::LogError("Failed to load scene: %s", path.c_str());
        return false;
    }

    if (!LoadFromJson(*rootPtr, outEntities))
        return false;

    Debug::LogInfo("Loaded '%s' (%zu entities)",
        path.c_str(), (*rootPtr)["entities"].Size());
    return true;
}

bool SceneLoader::LoadFromJson(const Json& root, std::vector<LoadedEntity>* outEntities)
{
    ECS* ecs = Services::Fetch<ECS>();
    s_loader = Services::Fetch<ContentLoader>();

    if (!ecs || !root.IsObject() || !root.Contains("entities") || !root["entities"].IsArray())
    {
        Debug::LogError("Failed to load scene from JSON: invalid structure");
        return false;
    }

    const Json& entities = root["entities"];

    ecs->DeleteAllEntities();

    std::unordered_map<EntityID, EntityID> remappedIds;
    std::vector<EntityID> createdEntities;
    createdEntities.reserve(entities.Size());

    // Create all entities and their components
    for (const auto& entityJson : entities)
    {
        EntityID entity = ecs->CreateEntity();
        createdEntities.push_back(entity);
        const EntityID fileId = static_cast<EntityID>(entityJson.Value("id", static_cast<int>(entity)));
        remappedIds[fileId] = entity;
        const Json& comp = entityJson["components"];

        if (comp.Contains("BehaviorScript"))
            ecs->AddComponent<BehaviorScript>(entity, DeserializeBehaviorScript(comp["BehaviorScript"]));

        if (comp.Contains("Transform2D"))
        {
            ecs->AddComponent<Transform2D>(entity, DeserializeTransform2D(comp["Transform2D"]));
            ecs->AddComponent<WorldTransform2D>(entity, WorldTransform2D{});
        }

        if (comp.Contains("Camera2D"))
            ecs->AddComponent<Camera2D>(entity, DeserializeCamera2D(comp["Camera2D"]));

        if (comp.Contains("Sprite2D"))
            ecs->AddComponent<Sprite2D>(entity, DeserializeSprite2D(comp["Sprite2D"]));

        if (comp.Contains("RigidBody2D"))
            ecs->AddComponent<RigidBody2D>(entity, DeserializeRigidBody2D(comp["RigidBody2D"]));

        if (comp.Contains("Tilemap2D"))
            ecs->AddComponent<Tilemap2D>(entity, DeserializeTilemap2D(comp["Tilemap2D"]));
    }

    // Derived transforms and parent links
    for (size_t i = 0; i < entities.Size(); i++)
    {
        const Json& entityJson = entities[i];
        const EntityID entity = createdEntities[i];

        const int fileParentId = entityJson.Value("parentId", static_cast<int>(NO_PARENT));
        EntityID remappedParentId = NO_PARENT;
        if (fileParentId != static_cast<int>(NO_PARENT))
        {
            auto parent = remappedIds.find(static_cast<EntityID>(fileParentId));
            if (parent != remappedIds.end()) remappedParentId = parent->second;
            ecs->AddComponent<Parent>(entity, Parent{ remappedParentId });
        }

        if (outEntities)
            outEntities->push_back({ entity, entityJson.Value("name", "Entity"), remappedParentId });
    }

    return true;
}