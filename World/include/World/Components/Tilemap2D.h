#pragma once
#include <Core/Utilities/Vector2.h>
#include <Core/ECS/ECS.h>
#include <Core/Services.h>
#include <Core/Debug.h>
#include <Core/Utilities/Json.h>
#include <Graphics/Texture.h>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <climits>

namespace Nova
{
    /**
     * @brief Single tile entry mapping a tileset texture and normalized UV coordinates.
     */
    struct Tile2D
    {
        const Texture* tileset = nullptr; // Source tileset texture
        float tx = 0.0f;                  // Normalized texture U coordinate
        float ty = 0.0f;                  // Normalized texture V coordinate
        float tw = 0.0f;                  // Normalized tile width in UV space
        float th = 0.0f;                  // Normalized tile height in UV space
    };

    /**
     * @brief Represents a single tilemap layer with a name and 2D grid of tile indices.
     */
    struct TilemapLayer2D
    {
        std::string name;                      // Layer name from map data
        std::vector<std::vector<int>> grid;    // 2D grid of zero-based tile indices (-1 = empty)
    };

    /**
     * @brief Rectangular grid region defined by row and column bounds.
     */
    struct TilemapRegion2D
    {
        size_t startRow, startCol; // Inclusive starting row and column
        size_t endRow, endCol;     // Exclusive ending row and column
    };

    /**
     * @brief Metadata associating a tileset texture path with its starting global tile ID.
     */
    struct TilesetSource2D
    {
        std::string texturePath; // File path to the tileset texture
        int firstgid = -1;       // Starting global tile ID (1-based Tiled GID)
    };

    /**
     * @brief Type of child entity spawned and managed by a Tilemap2D.
     */
    enum class TilemapChildType2D
    {
        LayerSprite,
        RectCollider
    };

    /**
     * @brief A child entity owned by a Tilemap2D.
     */
    struct TilemapChildEntity2D
    {
        EntityID            id = 0;                                  // Child entity identifier
        TilemapChildType2D  type = TilemapChildType2D::LayerSprite;  // Role of the child entity

        // Only meaningful when type == RectCollider
        float dxLocal = 0.0f;   // Local collider width
        float dyLocal = 0.0f;   // Local collider height
        float offLocalX = 0.0f; // Local X offset from tilemap origin
        float offLocalY = 0.0f; // Local Y offset from tilemap origin
    };

    /**
     * @brief Tilemap component for loading, rendering, and generating collision data for 2D tilemaps.
     */
    struct Tilemap2D
    {
        int collisionLayer = 0;         // Target layer index for collision generation
        std::string collisionGids;      // Comma-separated GIDs, e.g. "1,2,5"
        std::string pendingTexturePath; // Path for tileset to be added
        int pendingFirstgid = -1;       // Starting GID for pending tileset

        /**
         * @brief Check if the tilemap requires a rebuild.
         * @return True if marked dirty, false otherwise.
         */
        bool NeedsRebuild() const { return m_dirty; }

        /**
         * @brief Flag the tilemap to be rebuilt.
         */
        void MarkRebuildNeeded() { m_dirty = true; }

        /**
         * @brief Clear the dirty rebuild flag.
         */
        void ClearRebuildFlag() { m_dirty = false; }

        /**
         * @brief Consumes any pending request to open a file picker and add a new tileset.
         * @return True if a picker-assisted tileset addition was requested.
         */
        bool ConsumePickNewTilesetRequest()
        {
            bool requested = m_pickNewTileset;
            m_pickNewTileset = false;
            return requested;
        }

        /**
         * @brief Construct a tilemap component.
         * @param tileW Width of a single tile in pixels.
         * @param tileH Height of a single tile in pixels.
         */
        Tilemap2D(int tileW = 16, int tileH = 16)
        {
            m_tileW = std::max(1, tileW);
            m_tileH = std::max(1, tileH);
        }

      /**
       * @brief Executes the Tilemap2D operation.
       * @param Tilemap2D Parameter value.
       * @return Result value.
       */
        Tilemap2D(const Tilemap2D&) = delete;
        Tilemap2D& operator=(const Tilemap2D&) = delete;

      /**
       * @brief Executes the Tilemap2D operation.
       * @param Tilemap2D Parameter value.
       * @return Result value.
       */
        Tilemap2D(Tilemap2D&&) noexcept = default;

        Tilemap2D& operator=(Tilemap2D&& o) noexcept
        {
            if (this != &o)
            {
                // Release what we own
                DestroyChildren(Services::Fetch<ECS>());

                collisionLayer = o.collisionLayer;
                collisionGids = std::move(o.collisionGids);
                pendingTexturePath = std::move(o.pendingTexturePath);
                pendingFirstgid = o.pendingFirstgid;

                m_dirty = o.m_dirty;
                m_pickNewTileset = o.m_pickNewTileset;
                m_mapW = o.m_mapW;
                m_mapH = o.m_mapH;
                m_tileW = o.m_tileW;
                m_tileH = o.m_tileH;
                m_offset = o.m_offset;

                m_tileset = std::move(o.m_tileset);
                m_layers = std::move(o.m_layers);
                m_collisionRegions = std::move(o.m_collisionRegions);
                m_childEntities = std::move(o.m_childEntities);
                m_sourceMapPath = std::move(o.m_sourceMapPath);
                m_tilesetSources = std::move(o.m_tilesetSources);

                o.m_childEntities.clear();
            }
            return *this;
        }

        /**
         * @brief Destroy the tilemap component and clean up owned child entities.
         */
        ~Tilemap2D()
        {

            DestroyChildren(Services::Fetch<ECS>());
        }

        /**
         * @brief Register a tileset texture and slice it into tile UV entries.
         * @param tileset Pointer to the tileset texture.
         * @param firstgid Starting global tile ID (-1 to auto-assign after existing tiles).
         */
        void AddTileset(const Texture* tileset, int firstgid = -1)
        {
            addTilesetInternal(tileset, firstgid);
        }

        /**
         * @brief Register a tileset texture along with its asset path.
         * @param tileset Pointer to the tileset texture.
         * @param texturePath File path to the tileset texture.
         * @param firstgid Starting global tile ID (-1 to auto-assign after existing tiles).
         */
        void AddTileset(const Texture* tileset, const std::string& texturePath, int firstgid = -1)
        {
            int resolvedFirstgid = addTilesetInternal(tileset, firstgid);
            m_tilesetSources.push_back({ texturePath, resolvedFirstgid });
        }

        /**
         * @brief Load finite or infinite tilemap layer data from a JSON file.
         * @param mapPath File path to the JSON tilemap.
         */
        void LoadTilemap(const std::string& mapPath)
        {
            Debug::LogInfo("Loading tilemap file: %s", mapPath.c_str());

            Json mapfilejson;
            if (!mapfilejson.LoadFromFile(mapPath))
            {
                Debug::LogError("Failed to open tilemap: %s", mapPath.c_str());
                return;
            }

            LoadTilemap(mapfilejson, mapPath);
        }

        /**
         * @brief Load finite or infinite tilemap layer data from a parsed Json object.
         * @param mapfilejson Parsed JSON object representing the tilemap.
         * @param mapPath Optional source file path to record for serialization.
         */
        void LoadTilemap(const Json& mapfilejson, const std::string& mapPath = "")
        {
            if (!mapfilejson.IsObject())
            {
                Debug::LogWarn("Unable to load tilemap: invalid JSON data");
                return;
            }

            bool isInfinite = mapfilejson.Value("infinite", false);

            if (isInfinite)
            {
                Debug::LogInfo("Processing infinite tilemap");
                loadInfiniteTilemap(mapfilejson);
            }
            else
            {
                Debug::LogInfo("Processing finite tilemap");
                loadFiniteTilemap(mapfilejson);
            }

            if (!mapPath.empty())
                m_sourceMapPath = mapPath;

            Debug::LogInfo("Tilemap '%s' loaded successfully", mapPath.c_str());
        }

        /**
         * @brief Merge contiguous collidable tiles on a layer into rectangular collision regions.
         * @param layer Index of the tilemap layer to inspect.
         * @param tiles List of zero-based tile indices treated as collidable.
         */
        void GenerateCollisionData(int layer, const std::vector<int>& tiles)
        {
            layer = std::max(0, layer);

            if (layer >= (int)m_layers.size() || m_mapH == 0 || m_mapW == 0)
            {
                Debug::LogError("Failed to generate tilemap collision data");
                return;
            }

            std::vector<std::vector<bool>> collision(m_mapH, std::vector<bool>(m_mapW, false));

            for (int row = 0; row < m_mapH; row++)
            {
                for (int col = 0; col < m_mapW; col++)
                {
                    int tileIndex = m_layers[layer].grid[row][col];
                    collision[row][col] = std::find(tiles.begin(), tiles.end(), tileIndex) != tiles.end();
                }
            }

            for (size_t row = 0; row < (size_t)m_mapH; row++)
            {
                size_t col = 0;
                while (col < (size_t)m_mapW)
                {
                    if (collision[row][col])
                    {
                        size_t startCol = col;
                        while (col < (size_t)m_mapW && collision[row][col])
                            col++;
                        size_t endCol = col;

                        size_t endRow = row;
                        bool isCollidable = true;

                        while (isCollidable && endRow + 1 < (size_t)m_mapH)
                        {
                            for (size_t currentCol = startCol; currentCol < endCol; currentCol++)
                            {
                                if (!collision[endRow + 1][currentCol])
                                {
                                    isCollidable = false;
                                    break;
                                }
                            }
                            if (isCollidable) endRow++;
                        }

                        for (size_t r = row; r <= endRow; r++)
                            for (size_t c = startCol; c < endCol; c++)
                                collision[r][c] = false;

                        m_collisionRegions.push_back({ row, startCol, endRow + 1, endCol });
                    }
                    else
                    {
                        col++;
                    }
                }
            }
        }

        /**
         * @brief Get map width in tiles.
         * @return Map width in tiles.
         */
        int GetMapWidth()   const { return m_mapW; }

        /**
         * @brief Get map height in tiles.
         * @return Map height in tiles.
         */
        int GetMapHeight()  const { return m_mapH; }

        /**
         * @brief Get single tile width in pixels.
         * @return Tile width in pixels.
         */
        int GetTileWidth()  const { return m_tileW; }

        /**
         * @brief Get single tile height in pixels.
         * @return Tile height in pixels.
         */
        int GetTileHeight() const { return m_tileH; }

        /**
         * @brief Get total map width in pixels.
         * @return Total width in pixels.
         */
        int GetPixelWidth() const { return m_mapW * m_tileW; }

        /**
         * @brief Get total map height in pixels.
         * @return Total height in pixels.
         */
        int GetPixelHeight()const { return m_mapH * m_tileH; }

        /**
         * @brief Get map origin offset in tile coordinates.
         * @return Origin offset vector (non-zero for infinite maps).
         */
        const Vector2& GetOffset() const { return m_offset; }

        /**
         * @brief Get the lookup table of parsed tile entries.
         * @return Const reference to the tile vector.
         */
        const std::vector<Tile2D>& GetTileset() const { return m_tileset; }

        /**
         * @brief Get all loaded tilemap layers.
         * @return Const reference to the layers vector.
         */
        const std::vector<TilemapLayer2D>& GetLayers() const { return m_layers; }

        /**
         * @brief Get generated rectangular collision regions.
         * @return Const reference to the collision regions vector.
         */
        const std::vector<TilemapRegion2D>& GetCollisionRegions() const { return m_collisionRegions; }

        /**
         * @brief Register a child entity owned by this tilemap.
         * @param entity EntityID of the child entity.
         * @param type Role of the child entity.
         * @param dxLocal Local collider width (applicable to RectCollider).
         * @param dyLocal Local collider height (applicable to RectCollider).
         * @param offLocalX Local X offset from tilemap origin.
         * @param offLocalY Local Y offset from tilemap origin.
         */
        void AddChildEntity(EntityID entity, TilemapChildType2D type,
            float dxLocal = 0.0f, float dyLocal = 0.0f,
            float offLocalX = 0.0f, float offLocalY = 0.0f)
        {
            m_childEntities.push_back({ entity, type, dxLocal, dyLocal, offLocalX, offLocalY });
        }

        /**
         * @brief Get all child entities owned by this tilemap.
         * @return Const reference to the child entities vector.
         */
        const std::vector<TilemapChildEntity2D>& GetChildEntities() const { return m_childEntities; }

        /**
         * @brief Get the file path of the loaded source map.
         * @return Source map file path.
         */
        const std::string& GetSourceMapPath() const { return m_sourceMapPath; }

        /**
         * @brief Set the source map file path.
         * @param path File path to the map JSON.
         */
        void SetSourceMapPath(const std::string& path) { m_sourceMapPath = path; }

        /**
         * @brief Get recorded tileset source paths and starting GIDs.
         * @return Const reference to the tileset sources vector.
         */
        const std::vector<TilesetSource2D>& GetTilesetSources() const { return m_tilesetSources; }

        /**
         * @brief Record a tileset source path and firstgid without loading a texture.
         * @param texturePath File path to the tileset texture.
         * @param firstgid Starting global tile ID.
         */
        void AddTilesetSourceRecord(const std::string& texturePath, int firstgid)
        {
            m_tilesetSources.push_back({ texturePath, firstgid });
        }

        /**
         * @brief Set the dimensions of a single tile in pixels.
         * @param tileW Tile width in pixels (clamped to at least 1).
         * @param tileH Tile height in pixels (clamped to at least 1).
         */
        void SetTileSize(int tileW, int tileH)
        {
            m_tileW = std::max(1, tileW);
            m_tileH = std::max(1, tileH);
        }

        /**
         * @brief Delete all child entities owned by this tilemap from the ECS.
         * @param ecs Pointer to the ECS instance.
         */
        void DestroyChildren(ECS* ecs)
        {
            if (!ecs) { m_childEntities.clear(); return; }
            for (const auto& child : m_childEntities)
                if (ecs->EntityExists(child.id))
                    ecs->DeleteEntity(child.id);
            m_childEntities.clear();
        }

        void ReflectFields(Inspectables& visitor)
        {
            char buf[64];

            std::snprintf(buf, sizeof(buf), "%d x %d", m_mapW, m_mapH);
            visitor.ReadOnly("Map size", buf);

            std::snprintf(buf, sizeof(buf), "%zu regions", m_collisionRegions.size());
            visitor.ReadOnly("Collision", buf);

            std::snprintf(buf, sizeof(buf), "%zu entities", m_childEntities.size());
            visitor.ReadOnly("Children", buf);

            for (size_t i = 0; i < m_layers.size(); i++)
            {
                std::snprintf(buf, sizeof(buf), "Layer %zu", i);
                visitor.ReadOnly(buf, m_layers[i].name.empty() ? "(unnamed)" : m_layers[i].name.c_str());
            }

            visitor.Button("Rebuild Tilemap", [this] { m_dirty = true; });

            visitor.Header("Map");
            {
                std::string oldMapPath = m_sourceMapPath;
                visitor.Path("Path", &m_sourceMapPath, ".json");
                if (m_sourceMapPath != oldMapPath)
                    m_dirty = true;
            }

            {
                int oldW = m_tileW;
                int oldH = m_tileH;
                visitor.Int("Tile W", &m_tileW);
                visitor.Int("Tile H", &m_tileH);
                m_tileW = std::max(1, m_tileW);
                m_tileH = std::max(1, m_tileH);
                if (m_tileW != oldW || m_tileH != oldH)
                    m_dirty = true;
            }

            visitor.Group("Tilesets", [&]
                {
                    int removeIdx = -1;

                    for (int i = 0; i < (int)m_tilesetSources.size(); i++)
                    {
                        std::string n = std::to_string(i);
                        TilesetSource2D& src = m_tilesetSources[i];
                        std::string oldTex = src.texturePath;
                        int oldGid = src.firstgid;

                        visitor.Path(("Texture " + n).c_str(), &src.texturePath, ".png");
                        visitor.Int(("First GID " + n).c_str(), &src.firstgid);
                        visitor.Button(("Remove##" + n).c_str(), [&removeIdx, i] { removeIdx = i; });

                        if (src.texturePath != oldTex || src.firstgid != oldGid)
                            m_dirty = true;
                    }

                    if (removeIdx >= 0)
                    {
                        m_tilesetSources.erase(m_tilesetSources.begin() + removeIdx);
                        m_dirty = true;
                    }

                    visitor.Path("New Texture", &pendingTexturePath, ".png");
                    visitor.Int("New First GID", &pendingFirstgid);
                    visitor.ReadOnly("", "First GID: -1 = auto");
                    visitor.Button("Add Tileset", [this]
                        {
                            if (pendingTexturePath.empty())
                            {
                                m_pickNewTileset = true;
                                return;
                            }
                            m_tilesetSources.push_back({ pendingTexturePath, pendingFirstgid });
                            pendingTexturePath.clear();
                            pendingFirstgid = -1;
                            m_dirty = true;
                        });
                });

            visitor.Header("Collision");
            {
                int oldLayer = collisionLayer;
                std::string oldGids = collisionGids;
                visitor.Int("Layer", &collisionLayer);
                visitor.String("GIDs", &collisionGids);
                visitor.ReadOnly("", "Comma-separated e.g. 1,2,5");
                collisionLayer = std::max(0, collisionLayer);
                if (collisionLayer != oldLayer || collisionGids != oldGids)
                    m_dirty = true;
            }
        }

    private:
        /**
         * @brief Slice a tileset texture into grid entries and store them in m_tileset.
         * @param tileset Pointer to the tileset texture.
         * @param firstgid Starting global tile ID (-1 to append after existing tiles).
         * @return Resolved starting global tile ID used for this tileset.
         */
        int addTilesetInternal(const Texture* tileset, int firstgid)
        {
            Debug::LogInfo("Loading tileset");
            if (!tileset)
            {
                Debug::LogError("Tileset texture cannot be NULL");
                return firstgid;
            }

            int width = tileset->GetWidth();
            int height = tileset->GetHeight();

            int rows = height / m_tileH;
            int cols = width / m_tileW;

            if (firstgid < 0)
                firstgid = (int)m_tileset.size() + 1;

            int totalTiles = rows * cols;
            int requiredSize = firstgid + totalTiles - 1;

            if ((int)m_tileset.size() < requiredSize)
                m_tileset.resize(requiredSize, Tile2D());

            for (int i = 0; i < rows; i++)
            {
                for (int j = 0; j < cols; j++)
                {
                    size_t tileIndex = firstgid - 1 + (i * cols + j);
                    m_tileset[tileIndex] = {
                        tileset,
                        (float)(j * m_tileW) / width,
                        (float)(i * m_tileH) / height,
                        (float)m_tileW / width,
                        (float)m_tileH / height
                    };
                }
            }

            Debug::LogInfo("Tileset loaded");
            return firstgid;
        }

        /**
         * @brief Allocate and zero-initialize layer grids with empty tile indices (-1).
         * @param layers Number of layers to allocate.
         * @param rows Number of rows per layer.
         * @param cols Number of columns per layer.
         */
        void initTextureMap(int layers, int rows, int cols)
        {
            layers = std::max(1, layers);
            rows = std::max(1, rows);
            cols = std::max(1, cols);

            m_layers.resize(layers);
            for (size_t layer = 0; layer < (size_t)layers; layer++)
            {
                m_layers[layer].grid.resize(rows);
                for (size_t row = 0; row < (size_t)rows; row++)
                    m_layers[layer].grid[row].resize(cols, -1);
            }
        }

        /**
         * @brief Parse a fixed-dimension tilemap from JSON data.
         * @param mapfilejson Parsed JSON object representing the tilemap.
         */
        void loadFiniteTilemap(const Json& mapfilejson)
        {
            m_mapW = mapfilejson["width"].AsInt();
            m_mapH = mapfilejson["height"].AsInt();

            const Json& layers = mapfilejson["layers"];
            initTextureMap((int)layers.Size(), m_mapH, m_mapW);

            for (size_t i = 0; i < layers.Size(); i++)
            {
                const Json& layer = layers[i];
                const Json& layout = layer["data"];
                if (layer.Contains("name"))
                    m_layers[i].name = layer["name"].AsString();

                for (size_t j = 0; j < layout.Size(); j++)
                {
                    size_t row = j / m_mapW;
                    size_t col = j % m_mapW;
                    int rawGid = layout[j].AsInt();
                    m_layers[i].grid[row][col] = rawGid - 1;
                }
            }
        }

        /**
         * @brief Parse a chunk-based infinite tilemap from JSON data and normalize coordinates.
         * @param mapfilejson Parsed JSON object representing the tilemap.
         */
        void loadInfiniteTilemap(const Json& mapfilejson)
        {
            int minX = INT_MAX, minY = INT_MAX, maxX = INT_MIN, maxY = INT_MIN;
            const Json& layers = mapfilejson["layers"];

            for (size_t layerIdx = 0; layerIdx < layers.Size(); layerIdx++)
            {
                const Json& layer = layers[layerIdx];
                if (layer.Contains("chunks") && !layer["chunks"].Empty())
                {
                    for (const auto& chunk : layer["chunks"])
                    {
                        int chunkX = chunk["x"].AsInt();
                        int chunkY = chunk["y"].AsInt();
                        int chunkWidth = chunk["width"].AsInt();
                        int chunkHeight = chunk["height"].AsInt();

                        minX = std::min(minX, chunkX);
                        minY = std::min(minY, chunkY);
                        maxX = std::max(maxX, chunkX + chunkWidth);
                        maxY = std::max(maxY, chunkY + chunkHeight);
                    }
                }
            }

            if (minX == INT_MAX)
            {
                minX = minY = 0;
                maxX = maxY = 16;
            }

            m_mapW = maxX - minX;
            m_mapH = maxY - minY;
            m_offset.x = (float)minX;
            m_offset.y = (float)minY;

            initTextureMap((int)layers.Size(), m_mapH, m_mapW);

            for (size_t layerIdx = 0; layerIdx < layers.Size(); layerIdx++)
            {
                const Json& layer = layers[layerIdx];
                if (layer.Contains("name"))
                    m_layers[layerIdx].name = layer["name"].AsString();

                if (!layer.Contains("chunks") || layer["chunks"].Empty()) continue;

                for (const auto& chunk : layer["chunks"])
                {
                    int chunkX = chunk["x"].AsInt();
                    int chunkY = chunk["y"].AsInt();
                    int chunkWidth = chunk["width"].AsInt();
                    const Json& chunkData = chunk["data"];

                    for (int chunkTileIdx = 0; chunkTileIdx < (int)chunkData.Size(); chunkTileIdx++)
                    {
                        int localCol = chunkTileIdx % chunkWidth;
                        int localRow = chunkTileIdx / chunkWidth;

                        int globalCol = chunkX + localCol - (int)m_offset.x;
                        int globalRow = chunkY + localRow - (int)m_offset.y;

                        if (globalCol < 0 || globalRow < 0 ||
                            globalCol >= m_mapW || globalRow >= m_mapH)
                            continue;

                        int tileId = chunkData[chunkTileIdx].AsInt();
                        m_layers[layerIdx].grid[globalRow][globalCol] = tileId - 1;
                    }
                }
            }
        }

        bool m_dirty = false;
        bool m_pickNewTileset = false;

        int m_mapW = 0;
        int m_mapH = 0;

        int m_tileW;
        int m_tileH;

        Vector2 m_offset = Vector2::ZERO;

        std::vector<Tile2D> m_tileset;
        std::vector<TilemapLayer2D> m_layers;
        std::vector<TilemapRegion2D> m_collisionRegions;

        std::vector<TilemapChildEntity2D> m_childEntities;

        std::string m_sourceMapPath;
        std::vector<TilesetSource2D> m_tilesetSources;
    };
}