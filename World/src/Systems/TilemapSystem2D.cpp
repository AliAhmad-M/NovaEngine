#include <World/Systems/TilemapSystem2D.h>
#include <Core/Services.h>
#include <Core/Debug.h>
#include <Core/Utilities/Matrix4x4.h>
#include <Core/Components/Transform2D.h>
#include <Core/Components/WorldTransform2D.h>
#include <Graphics/Renderer.h>
#include <Graphics/Components/Sprite2D.h>
#include <Physics/Components/RigidBody2D.h>
#include <World/Components/Tilemap2D.h>

#include <cmath>

using namespace Nova;

TilemapSystem2D::TilemapSystem2D()
{
    m_ecsRef = Services::Fetch<ECS>();
}

void TilemapSystem2D::Update(float)
{
    if (entities.empty()) return;

    auto* transformSet = m_ecsRef->GetComponentSparseSet<Transform2D>();
    auto* worldTransformSet = m_ecsRef->GetComponentSparseSet<WorldTransform2D>();
    auto* tilemapSet = m_ecsRef->GetComponentSparseSet<Tilemap2D>();

    for (EntityID e : entities)
    {
        auto* t = worldTransformSet->GetData(e);
        auto* tm = tilemapSet->GetData(e);
        if (!t || !tm) continue;

        auto it = m_cachedVersions.find(e);
        if (it != m_cachedVersions.end() && t->version == it->second)
            continue;

        const int tileW = tm->GetTileWidth();
        const int tileH = tm->GetTileHeight();
        const int mapW = tm->GetMapWidth();
        const int mapH = tm->GetMapHeight();

        const float mapHalfW = 0.5f * (float)(mapW * tileW);
        const float mapHalfH = 0.5f * (float)(mapH * tileH);

        const float sx = t->scale.x;
        const float sy = t->scale.y;
        const float rad = t->rotation * (3.14159265358979323846f / 180.0f);
        const float c = std::cos(rad);
        const float s = std::sin(rad);

        const float baseX = t->position.x + mapHalfW * sx;
        const float baseY = t->position.y + mapHalfH * sy;

        for (const TilemapChildEntity2D& child : tm->GetChildEntities())
        {
            auto* tChild = transformSet->GetData(child.id);
            if (!tChild) continue;

            if (child.type == TilemapChildType2D::LayerSprite)
            {
                tChild->position = t->position;
                tChild->rotation = t->rotation;
                tChild->scale = t->scale;
            }
            else // RectCollider — precomputed constants, no per-region trig
            {
                const float dx = child.dxLocal * sx;
                const float dy = child.dyLocal * sy;

                tChild->position.x = baseX + dx * c - dy * s - child.offLocalX * sx;
                tChild->position.y = baseY + dx * s + dy * c - child.offLocalY * sy;
                tChild->rotation = t->rotation;
                tChild->scale = t->scale;
            }

            // Write through to WorldTransform2D so no second TransformSystem2D pass is needed.
            if (auto* wChild = worldTransformSet->GetData(child.id))
            {
                wChild->position = tChild->position;
                wChild->rotation = tChild->rotation;
                wChild->scale = tChild->scale;
                wChild->version++;
            }
        }

        m_cachedVersions[e] = t->version;
    }
}

void TilemapSystem2D::OnEntityAdded(EntityID e)
{
    auto* t = m_ecsRef->GetComponent<Transform2D>(e);
    auto* world = m_ecsRef->GetComponent<WorldTransform2D>(e);
    auto* tm = m_ecsRef->GetComponent<Tilemap2D>(e);

    if (!t || !tm) return;
    if (!tm->GetChildEntities().empty()) return;

    const WorldTransform2D initialWorld = world
        ? *world
        : WorldTransform2D{ t->position, t->rotation, t->scale };

    const std::vector<Tile2D>& tileset = tm->GetTileset();
    const std::vector<TilemapLayer2D>& layers = tm->GetLayers();

    const int mapW = tm->GetMapWidth();
    const int mapH = tm->GetMapHeight();
    const int tileW = tm->GetTileWidth();
    const int tileH = tm->GetTileHeight();

    const int pixelW = mapW * tileW;
    const int pixelH = mapH * tileH;

    const float orthoOffsetX = -(pixelW / 2.0f);
    const float orthoOffsetY = -(pixelH / 2.0f);

    Renderer* renderer = Services::Fetch<Renderer>();

    // Layer sprites
    for (size_t layerIdx = 0; layerIdx < layers.size(); layerIdx++)
    {
        const TilemapLayer2D& layer = layers[layerIdx];

        Texture* layerTexture = new Texture();
        if (!layerTexture->CreateRenderTexture(pixelW, pixelH))
        {
            Debug::LogError("Failed to create render texture for layer %zu", layerIdx);
            delete layerTexture;
            continue;
        }

        layerTexture->BindFBO();
        layerTexture->ClearFBO();

        renderer->Begin(Matrix4x4::CreateOrthographic((float)pixelW, (float)pixelH, -1, 1));

        for (size_t row = 0; row < layer.grid.size(); row++)
        {
            for (size_t col = 0; col < layer.grid[row].size(); col++)
            {
                const int tileIndex = layer.grid[row][col];
                if (tileIndex < 0 || tileIndex >= (int)tileset.size()) continue;

                const Tile2D& tile = tileset[tileIndex];
                if (!tile.tileset) continue;

                const float x = orthoOffsetX + ((float)col * tileW);
                const float y = orthoOffsetY + ((float)row * tileH);

                renderer->DrawQuad(
                    tile.tileset->GetHandle(),
                    { x, y }, { (float)tileW, (float)tileH },
                    0.0f,
                    tile.tx, tile.ty, tile.tw, tile.th,
                    Color::WHITE, 0.0f
                );
            }
        }

        renderer->Flush();
        layerTexture->UnbindFBO();

        const EntityID layerEntity = m_ecsRef->CreateEntity();
        m_ecsRef->AddComponent(layerEntity,
            Transform2D(initialWorld.position, initialWorld.rotation, initialWorld.scale));
        m_ecsRef->AddComponent(layerEntity,
            WorldTransform2D{ initialWorld.position, initialWorld.rotation, initialWorld.scale });
        m_ecsRef->AddComponent(layerEntity,
            Sprite2D(layerTexture, 1, 1, (int)layerIdx));

        tm->AddChildEntity(layerEntity, TilemapChildType2D::LayerSprite);
    }

    // Colliders
    const WorldTransform2D colliderWorld{ t->position, t->rotation, t->scale };

    const std::vector<TilemapRegion2D>& regions = tm->GetCollisionRegions();

    const float mapHalfW = 0.5f * (float)(mapW * tileW);
    const float mapHalfH = 0.5f * (float)(mapH * tileH);
    const float rad = colliderWorld.rotation * (3.14159265358979323846f / 180.0f);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    const float sx = colliderWorld.scale.x;
    const float sy = colliderWorld.scale.y;
    const float baseX = colliderWorld.position.x + mapHalfW * sx;
    const float baseY = colliderWorld.position.y + mapHalfH * sy;

    for (const TilemapRegion2D& region : regions)
    {
        const int sc = (int)region.startCol;
        const int ec = (int)region.endCol;
        const int sr = (int)region.startRow;
        const int er = (int)region.endRow;

        const float w = (float)(ec - sc) * (float)tileW;
        const float h = (float)(er - sr) * (float)tileH;

        const float dxLocal = 0.5f * (float)tileW * (float)(sc + ec - mapW);
        const float dyLocal = 0.5f * (float)tileH * (float)(sr + er - mapH);
        const float offLocalX = 0.5f * (float)(ec - sc) * (float)tileW;
        const float offLocalY = 0.5f * (float)(er - sr) * (float)tileH;

        const float dx = dxLocal * sx;
        const float dy = dyLocal * sy;

        const Vector2 origin(
            baseX + dx * c - dy * s - offLocalX * sx,
            baseY + dx * s + dy * c - offLocalY * sy);

        const EntityID colliderEntity = m_ecsRef->CreateEntity();
        m_ecsRef->AddComponent(colliderEntity,
            Transform2D(origin, colliderWorld.rotation, colliderWorld.scale));
        m_ecsRef->AddComponent(colliderEntity,
            WorldTransform2D{ origin, colliderWorld.rotation, colliderWorld.scale });
        m_ecsRef->AddComponent(colliderEntity,
            RigidBody2D(Vector2(w / 2.0f, h / 2.0f), w, h, RigidBodyType2D::Static, false));

        tm->AddChildEntity(colliderEntity, TilemapChildType2D::RectCollider,
            dxLocal, dyLocal, offLocalX, offLocalY);
    }

    m_cachedVersions[e] = initialWorld.version;
}

void TilemapSystem2D::OnEntityRemoved(EntityID e)
{
    m_cachedVersions.erase(e);
}

void TilemapSystem2D::OnAllEntitiesRemoved()
{
    m_cachedVersions.clear();
}