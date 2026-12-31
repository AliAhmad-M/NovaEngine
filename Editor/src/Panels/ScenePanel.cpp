#include <Editor/Panels/ScenePanel.h>
#include <imgui_internal.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <Editor/Scene/SceneSerializer.h>
#include <Editor/Project/ProjectManager.h>
#include <Editor/Project/ProjectSettings.h>
#include <Core/Services.h>
#include <Core/Components.h>
#include <Core/Systems/ScriptSystem.h>
#include <Runtime/Systems/TransformSystem2D.h>
#include <Platform/Window.h>
#include <Graphics/Components.h>
#include <Physics/Components.h>
#include <World/Components.h>
#include <cstdio>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <algorithm>
#include <filesystem>
#include <glad/glad.h>
#if defined(APIENTRY)
#undef APIENTRY
#endif
#include <Windows.h>
#include <shellapi.h>
#include <memory>

using namespace Nova;
using namespace Nova::Editor;

static void removeTemp(SceneTab& tab)
{
    if (tab.tempPath.empty()) return;
    std::error_code ec;
    std::filesystem::remove(tab.tempPath, ec);
    tab.tempPath.clear();
}

struct GizmoState
{
    Transform2D local;
    WorldTransform2D world;
};

struct GizmoRootSnapshot
{
    EntityID id = INVALID_ENTITY;
    Transform2D beforeLocal;
    WorldTransform2D beforeWorld;
    Vector2 beforeCenter = Vector2::ZERO;
    Vector2 beforeHalfSize = Vector2::ZERO; // center - world.position at drag start
};

struct GizmoUndoEntry
{
    EntityID id = INVALID_ENTITY;
    GizmoState before;
    GizmoState after;
};

static bool                            s_gizmoDragging = false;
static bool                            s_gizmoIsMulti = false;
static Scene*                          s_gizmoScene = nullptr;
static Vector2                         s_gizmoDragPivot = Vector2::ZERO;
static float                           s_gizmoGroupMatrix[16] = {};
static std::vector<GizmoRootSnapshot>  s_gizmoSnapshots;

static void applyGizmoState(ECS* ecs, EntityID id, const GizmoState& s)
{
    if (!ecs || !ecs->EntityExists(id)) return;
    if (auto* t = ecs->GetComponent<Transform2D>(id)) *t = s.local;
    if (auto* w = ecs->GetComponent<WorldTransform2D>(id))
    {
        w->position = s.world.position;
        w->rotation = s.world.rotation;
        w->scale = s.world.scale;
        w->version++;
    }
}

static void applyGizmoBatch(ECS* ecs, const std::vector<GizmoUndoEntry>& entries, bool useAfter)
{
    if (!ecs) return;
    for (const auto& entry : entries)
        applyGizmoState(ecs, entry.id, useAfter ? entry.after : entry.before);
    if (auto ts = ecs->GetSystem<TransformSystem2D>())
        ts->Update();
}

namespace
{
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;
    constexpr float kIconHalfPx = 12.0f;
    constexpr float kBoxDragThresholdPx = 5.0f;
    constexpr float kOverlapCycleTolerancePx = 4.0f;

    struct EntityOBB
    {
        EntityID entity = INVALID_ENTITY;
        Vector2  center = Vector2::ZERO;
        Vector2  halfExtents = Vector2::ZERO;
        float    rotationDeg = 0.0f;
        Vector2  corners[4]{};
        float    depth = 0.0f;
        size_t   sceneOrder = 0;
        bool     isIconOnly = false;
        bool     isTilemap = false;
        bool     isCircle = false;
        float    circleRadius = 0.0f;
    };

    bool ComputeEntityBounds(ECS* ecs, EntityID id, size_t sceneOrder, float zoom, EntityOBB& out)
    {
        if (!ecs || !ecs->EntityExists(id))
            return false;

        WorldTransform2D world;
        if (const WorldTransform2D* wt = ecs->GetComponent<WorldTransform2D>(id))
            world = *wt;
        else if (const Transform2D* lt = ecs->GetComponent<Transform2D>(id))
        {
            world.position = lt->position;
            world.rotation = lt->rotation;
            world.scale = lt->scale;
        }
        else
        {
            return false;
        }

        out = {};
        out.entity = id;
        out.sceneOrder = sceneOrder;

        const Sprite2D* sprite = ecs->GetComponent<Sprite2D>(id);
        const Tilemap2D* tilemap = ecs->GetComponent<Tilemap2D>(id);
        const RigidBody2D* rb = ecs->GetComponent<RigidBody2D>(id);

        bool hasVisual = false;

        if (sprite && sprite->texture &&
            sprite->texture->GetWidth() > 0 && sprite->texture->GetHeight() > 0)
        {
            const int texW = sprite->texture->GetWidth();
            const int texH = sprite->texture->GetHeight();
            const int hframes = (sprite->hframes > 1) ? sprite->hframes : 1;
            const int vframes = (sprite->vframes > 1) ? sprite->vframes : 1;
            const int frameW = (hframes == 1 && vframes == 1) ? texW : (texW / hframes);
            const int frameH = (hframes == 1 && vframes == 1) ? texH : (texH / vframes);

            const float worldW = static_cast<float>(frameW) * world.scale.x;
            const float worldH = static_cast<float>(frameH) * world.scale.y;

            out.center = Vector2(world.position.x + worldW * 0.5f, world.position.y + worldH * 0.5f);
            out.halfExtents = Vector2(std::abs(worldW) * 0.5f, std::abs(worldH) * 0.5f);
            out.rotationDeg = world.rotation;
            out.depth = static_cast<float>(sprite->zIndex);
            if (sprite->applyYSort)
            {
                const float ySortOrigin = world.position.y + (worldH * 0.5f) + sprite->ySortOrigin;
                out.depth += (ySortOrigin * (1.0f / 100000.0f));
            }
            hasVisual = (out.halfExtents.x > 1e-4f && out.halfExtents.y > 1e-4f);
        }
        else if (tilemap && tilemap->GetMapWidth() > 0 && tilemap->GetMapHeight() > 0 &&
            tilemap->GetTileWidth() > 0 && tilemap->GetTileHeight() > 0)
        {
            const float pixelW = static_cast<float>(tilemap->GetMapWidth() * tilemap->GetTileWidth());
            const float pixelH = static_cast<float>(tilemap->GetMapHeight() * tilemap->GetTileHeight());
            const float worldW = pixelW * world.scale.x;
            const float worldH = pixelH * world.scale.y;

            out.center = Vector2(world.position.x + worldW * 0.5f, world.position.y + worldH * 0.5f);
            out.halfExtents = Vector2(std::abs(worldW) * 0.5f, std::abs(worldH) * 0.5f);
            out.rotationDeg = world.rotation;
            out.depth = static_cast<float>(std::max(0, static_cast<int>(tilemap->GetLayers().size()) - 1));
            out.isTilemap = true;
            hasVisual = (out.halfExtents.x > 1e-4f && out.halfExtents.y > 1e-4f);
        }
        else if (rb && rb->HasShape())
        {
            out.center = Vector2(
                world.position.x + rb->centerOffset.x * world.scale.x,
                world.position.y + rb->centerOffset.y * world.scale.y);
            out.rotationDeg = world.rotation;
            out.depth = 0.0f;

            if (rb->GetShape() == Shape2D::CIRCLE)
            {
                const float r = std::abs(rb->GetRadius()) *
                    std::max(std::abs(world.scale.x), std::abs(world.scale.y));
                out.isCircle = true;
                out.circleRadius = r;
                out.halfExtents = Vector2(r, r);
                hasVisual = (r > 1e-4f);
            }
            else if (rb->GetShape() == Shape2D::CAPSULE)
            {
                const float r = std::abs(rb->GetCapsuleRadius() * world.scale.x);
                const float halfH = std::max(r, std::abs(rb->GetCapsuleHeight() * 0.5f * world.scale.y));
                out.halfExtents = Vector2(r, halfH);
                hasVisual = (r > 1e-4f && halfH > 1e-4f);
            }
            else
            {
                out.halfExtents = Vector2(
                    std::abs(rb->GetHalfWidth() * world.scale.x),
                    std::abs(rb->GetHalfHeight() * world.scale.y));
                hasVisual = (out.halfExtents.x > 1e-4f && out.halfExtents.y > 1e-4f);
            }
        }

        if (!hasVisual)
        {
            const float safeZoom = (zoom > 1e-4f && std::isfinite(zoom)) ? zoom : 1.0f;
            const float halfWorld = kIconHalfPx / safeZoom;
            out.isIconOnly = true;
            out.center = world.position;
            out.halfExtents = Vector2(halfWorld, halfWorld);
            out.rotationDeg = 0.0f;
            out.depth = 0.0f;
        }

        const float rad = out.rotationDeg * kDegToRad;
        const float c = std::cos(rad);
        const float s = std::sin(rad);
        const float hx = out.halfExtents.x;
        const float hy = out.halfExtents.y;

        auto makeCorner = [&](float lx, float ly)
        {
            return Vector2(
                out.center.x + lx * c - ly * s,
                out.center.y + lx * s + ly * c);
        };

        out.corners[0] = makeCorner(-hx, -hy);
        out.corners[1] = makeCorner( hx, -hy);
        out.corners[2] = makeCorner( hx,  hy);
        out.corners[3] = makeCorner(-hx,  hy);
        return true;
    }

    bool PointHitsOBB(const EntityOBB& obb, const Vector2& worldPt, const ImVec2& screenPt,
        const ImVec2& imgMin, const Vector2& camOffset, float zoom)
    {
        if (obb.isIconOnly)
        {
            const float sx = imgMin.x + (obb.center.x - camOffset.x) * zoom;
            const float sy = imgMin.y + (obb.center.y - camOffset.y) * zoom;
            return std::abs(screenPt.x - sx) <= kIconHalfPx &&
                   std::abs(screenPt.y - sy) <= kIconHalfPx;
        }

        const float dx = worldPt.x - obb.center.x;
        const float dy = worldPt.y - obb.center.y;

        if (obb.isCircle)
            return (dx * dx + dy * dy) <= (obb.circleRadius * obb.circleRadius);

        const float rad = obb.rotationDeg * kDegToRad;
        const float c = std::cos(rad);
        const float s = std::sin(rad);
        const float lx =  dx * c + dy * s;
        const float ly = -dx * s + dy * c;
        return std::abs(lx) <= obb.halfExtents.x && std::abs(ly) <= obb.halfExtents.y;
    }

    bool WorldRectTouchesOBB(const EntityOBB& obb, float rMinX, float rMinY, float rMaxX, float rMaxY,
        const ImVec2& sMin, const ImVec2& sMax, const ImVec2& imgMin, const Vector2& camOffset, float zoom)
    {
        if (obb.isIconOnly)
        {
            const float sx = imgMin.x + (obb.center.x - camOffset.x) * zoom;
            const float sy = imgMin.y + (obb.center.y - camOffset.y) * zoom;
            return (sx + kIconHalfPx >= sMin.x && sx - kIconHalfPx <= sMax.x &&
                    sy + kIconHalfPx >= sMin.y && sy - kIconHalfPx <= sMax.y);
        }

        if (obb.isCircle)
        {
            const float cx = std::clamp(obb.center.x, rMinX, rMaxX);
            const float cy = std::clamp(obb.center.y, rMinY, rMaxY);
            const float dx = obb.center.x - cx;
            const float dy = obb.center.y - cy;
            return (dx * dx + dy * dy) <= (obb.circleRadius * obb.circleRadius);
        }

        // Axis 1 & 2: World X and World Y (OBB AABB vs selection AABB)
        float oMinX = obb.corners[0].x, oMaxX = obb.corners[0].x;
        float oMinY = obb.corners[0].y, oMaxY = obb.corners[0].y;
        for (int i = 1; i < 4; ++i)
        {
            oMinX = std::min(oMinX, obb.corners[i].x);
            oMaxX = std::max(oMaxX, obb.corners[i].x);
            oMinY = std::min(oMinY, obb.corners[i].y);
            oMaxY = std::max(oMaxY, obb.corners[i].y);
        }
        if (oMaxX < rMinX || oMinX > rMaxX || oMaxY < rMinY || oMinY > rMaxY)
            return false;

        // Axis 3 & 4: OBB local X and local Y (exact 2D SAT)
        const float rad = obb.rotationDeg * kDegToRad;
        const float c = std::cos(rad);
        const float s = std::sin(rad);

        const Vector2 rectCorners[4] = {
            { rMinX, rMinY }, { rMaxX, rMinY }, { rMaxX, rMaxY }, { rMinX, rMaxY }
        };

        float minLX =  std::numeric_limits<float>::infinity();
        float maxLX = -std::numeric_limits<float>::infinity();
        float minLY =  std::numeric_limits<float>::infinity();
        float maxLY = -std::numeric_limits<float>::infinity();
        for (const auto& rc : rectCorners)
        {
            const float dx = rc.x - obb.center.x;
            const float dy = rc.y - obb.center.y;
            const float lx =  dx * c + dy * s;
            const float ly = -dx * s + dy * c;
            minLX = std::min(minLX, lx);
            maxLX = std::max(maxLX, lx);
            minLY = std::min(minLY, ly);
            maxLY = std::max(maxLY, ly);
        }

        if (maxLX < -obb.halfExtents.x || minLX > obb.halfExtents.x)
            return false;
        if (maxLY < -obb.halfExtents.y || minLY > obb.halfExtents.y)
            return false;

        return true;
    }

    // Sort top-most drawn entity first for overlap picking
    bool HitTopMostFirst(const EntityOBB& a, const EntityOBB& b)
    {
        if (a.isIconOnly != b.isIconOnly)
            return a.isIconOnly;
        if (std::abs(a.depth - b.depth) > 1e-6f)
            return a.depth > b.depth;
        if (a.isTilemap != b.isTilemap)
            return !a.isTilemap;
        return a.sceneOrder > b.sceneOrder;
    }

    const WorldTransform2D* GetEffectiveParentWorld(ECS* ecs, EntityID id)
    {
        if (!ecs || ecs->HasComponent<RigidBody2D>(id))
            return nullptr;
        if (const Parent* parent = ecs->GetComponent<Parent>(id))
        {
            if (ecs->EntityExists(parent->id) && ecs->HasComponent<Transform2D>(parent->id))
                return ecs->GetComponent<WorldTransform2D>(parent->id);
        }
        return nullptr;
    }

    bool HasSelectedTransformAncestor(ECS* ecs, EntityID id, const std::unordered_set<EntityID>& selectedSet)
    {
        if (!ecs || ecs->HasComponent<RigidBody2D>(id))
            return false;

        EntityID cur = id;
        for (int depth = 0; depth < 64; ++depth)
        {
            if (ecs->HasComponent<RigidBody2D>(cur))
                return false;
            const Parent* parent = ecs->GetComponent<Parent>(cur);
            if (!parent || !ecs->EntityExists(parent->id) || !ecs->HasComponent<Transform2D>(parent->id))
                return false;
            if (selectedSet.count(parent->id))
                return true;
            cur = parent->id;
        }
        return false;
    }

    void WriteWorldToLocal(ECS* ecs, EntityID id, const WorldTransform2D& newWorld)
    {
        Transform2D* local = ecs->GetComponent<Transform2D>(id);
        WorldTransform2D* world = ecs->GetComponent<WorldTransform2D>(id);
        if (!local || !world) return;

        const WorldTransform2D* parentWorld = GetEffectiveParentWorld(ecs, id);
        if (parentWorld)
        {
            const float dx = newWorld.position.x - parentWorld->position.x;
            const float dy = newWorld.position.y - parentWorld->position.y;
            const float rad = parentWorld->rotation * kDegToRad;
            const float c = std::cos(rad);
            const float s = std::sin(rad);
            const float unrotX = dx * c + dy * s;
            const float unrotY = -dx * s + dy * c;
            local->position.x = (std::abs(parentWorld->scale.x) > 1e-6f) ? (unrotX / parentWorld->scale.x) : 0.0f;
            local->position.y = (std::abs(parentWorld->scale.y) > 1e-6f) ? (unrotY / parentWorld->scale.y) : 0.0f;
            local->rotation = newWorld.rotation - parentWorld->rotation;
            local->scale.x = (std::abs(parentWorld->scale.x) > 1e-6f) ? (newWorld.scale.x / parentWorld->scale.x) : newWorld.scale.x;
            local->scale.y = (std::abs(parentWorld->scale.y) > 1e-6f) ? (newWorld.scale.y / parentWorld->scale.y) : newWorld.scale.y;
        }
        else
        {
            local->position = newWorld.position;
            local->rotation = newWorld.rotation;
            local->scale = newWorld.scale;
        }

        world->position = newWorld.position;
        world->rotation = newWorld.rotation;
        world->scale = newWorld.scale;
        world->version++;
    }
}
void ScenePanel::createFBO(int w, int h)
{
    m_vpWidth = w;
    m_vpHeight = h;

    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);

    glGenTextures(1, &m_colorTex);
    glBindTexture(GL_TEXTURE_2D, m_colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colorTex, 0);

    glGenRenderbuffers(1, &m_depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_depthRbo);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ScenePanel::resizeFBO(int w, int h)
{
    destroyFBO();
    createFBO(w, h);
}

void ScenePanel::destroyFBO()
{
    if (m_depthRbo) { glDeleteRenderbuffers(1, &m_depthRbo); m_depthRbo = 0; }
    if (m_colorTex) { glDeleteTextures(1, &m_colorTex);      m_colorTex = 0; }
    if (m_fbo) { glDeleteFramebuffers(1, &m_fbo);        m_fbo = 0; }
    m_vpWidth = m_vpHeight = 0;
}

void ScenePanel::buildAndRunGame()
{
    BuildStandaloneGame(true);
}

void ScenePanel::BuildStandaloneGame(bool launchAfter)
{
    if (m_building)
        return;

    // Save scene before building (only in Edit mode so Play-mode changes aren't saved!)
    if (!m_ctxRef->IsPlaying() && m_ctxRef->onSaveScene)
        m_ctxRef->onSaveScene();

    m_focusBuildOutputOnce = true;
    if (!BuildOnly([this, launchAfter](bool succeeded)
        {
            if (succeeded)
            {
                Debug::LogInfo("[Build] Standalone Game.exe built successfully.");
                if (launchAfter)
                    launchBuiltGame();
            }
        }))
    {
        appendBuildLog("[ERROR] A build is already running or no project is open.\n");
    }
}

bool ScenePanel::BuildOnly(std::function<void(bool)> onComplete)
{
    return startBuild(false, true, std::move(onComplete));
}

void ScenePanel::BuildScriptsNow(std::function<void(bool)> onComplete, bool forceConfigure)
{
    if (m_building || m_scriptBuildPending)
    {
        m_scriptBuildPending = true;
        m_scriptBuildForceConfigure = m_scriptBuildForceConfigure || forceConfigure;
        m_scriptBuildDue = std::chrono::steady_clock::now();
        if (onComplete)
            m_scriptBuildCompletions.push_back(std::move(onComplete));
        return;
    }

    startBuild(true, forceConfigure, std::move(onComplete));
}

void ScenePanel::RequestScriptBuild(bool forceConfigure)
{
    m_scriptBuildPending = true;
    m_scriptBuildForceConfigure = m_scriptBuildForceConfigure || forceConfigure;
    m_scriptBuildDue = std::chrono::steady_clock::now() + std::chrono::milliseconds(350);
}

void ScenePanel::PollBuild()
{
    bool ready = false;
    bool succeeded = false;
    {
        std::lock_guard<std::mutex> lock(m_buildResultMutex);
        ready = m_buildResultReady;
        succeeded = m_buildResultSucceeded;
        m_buildResultReady = false;
    }

    if (ready)
    {
        if (m_buildThread.joinable())
            m_buildThread.join();
        m_building = false;

        std::string fullLog;
        {
            std::lock_guard<std::mutex> lock(m_buildLogMutex);
            fullLog = m_buildLog;
        }

        // Parse compiler/linker diagnostics for Console & Code Editor
        auto diagnostics = ScriptHost::ParseBuildDiagnostics(fullLog);
        if (m_ctxRef)
            m_ctxRef->diagnostics = diagnostics;

        if (!succeeded)
        {
            int errorCount = 0;
            for (const auto& d : diagnostics)
            {
                if (!d.isError) continue;
                ++errorCount;
                if (!d.file.empty() && d.line > 0)
                    Debug::LogError("%s(%d): %s", d.file.c_str(), d.line, d.message.c_str());
                else
                    Debug::LogError("%s", d.message.c_str());
            }
            if (errorCount == 0)
                Debug::LogError("[Build] Compilation failed. See Build Output for details.");
        }

        const bool wasScriptsOnly = m_lastBuildWasScriptsOnly;
        auto completion = std::move(m_buildCompletion);
        if (completion)
            completion(succeeded);
        if (wasScriptsOnly && onScriptsBuildFinished)
            onScriptsBuildFinished(succeeded);
    }

    if (!m_building && m_scriptBuildPending &&
        std::chrono::steady_clock::now() >= m_scriptBuildDue)
    {
        m_scriptBuildPending = false;
        const bool forceCfg = m_scriptBuildForceConfigure;
        m_scriptBuildForceConfigure = false;
        auto callbacks = std::move(m_scriptBuildCompletions);
        m_scriptBuildCompletions.clear();
        startBuild(true, forceCfg, [callbacks = std::move(callbacks)](bool buildSucceeded)
            {
                for (const auto& callback : callbacks)
                    if (callback) callback(buildSucceeded);
            });
    }
}

void ScenePanel::appendBuildLog(const std::string& text)
{
    std::lock_guard<std::mutex> lock(m_buildLogMutex);
    m_buildLog += text;
    m_buildLogScrollToBottom = true;
}

std::string ScenePanel::GetLastBuildLogLine()
{
    std::lock_guard<std::mutex> lock(m_buildLogMutex);

    const size_t end = m_buildLog.find_last_not_of(" \r\n");
    if (end == std::string::npos)
        return {};

    size_t start = m_buildLog.find_last_of('\n', end);
    start = (start == std::string::npos) ? 0 : start + 1;
    return m_buildLog.substr(start, end - start + 1);
}

void ScenePanel::DrawBuildOutput()
{
    drawBuildLog();
}

void ScenePanel::launchBuiltGame()
{
    ProjectManager* pm = Services::Fetch<ProjectManager>();
    if (!pm || !pm->HasProject()) return;

    const ProjectInfo project = pm->Current();
    const std::filesystem::path root = std::filesystem::absolute(project.root);
    const std::filesystem::path exePath =
        std::filesystem::absolute(project.build) / "bin" / "Release" / "Game.exe";

    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::string command = "\"" + exePath.string() + "\"";

    if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE,
        CREATE_NEW_CONSOLE, nullptr, root.string().c_str(), &startup, &process))
    {
        appendBuildLog("[ERROR] Failed to launch Game.exe. Error code: " +
            std::to_string(GetLastError()) + "\n");
        return;
    }

    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    appendBuildLog("Launching: " + exePath.string() + "\n");
}

bool ScenePanel::startBuild(bool scriptsOnly, bool forceConfigure, std::function<void(bool)> onComplete)
{
    if (m_building)
        return false;

    ProjectManager* pm = Services::Fetch<ProjectManager>();
    if (!pm || !pm->HasProject())
        return false;

    if (m_buildThread.joinable())
        m_buildThread.join();

    const ProjectInfo project = pm->Current();
    const std::filesystem::path root = std::filesystem::absolute(project.root);
    const std::filesystem::path buildDir = std::filesystem::absolute(project.build);
    const std::filesystem::path sdkDir = std::filesystem::absolute(ProjectManager::SdkDir());
    const std::filesystem::path exePath = buildDir / "bin" / "Release" / "Game.exe";
    const std::string configuration = "Release";
    const std::string pdbSuffix = scriptsOnly ? ScriptHost::NextPdbSuffix() : std::string();

    std::error_code cacheEc;
    const bool needsConfigure = forceConfigure || !std::filesystem::exists(buildDir / "CMakeCache.txt", cacheEc);

    m_building = true;
    m_lastBuildWasScriptsOnly = scriptsOnly;
    m_buildCompletion = std::move(onComplete);
    {
        std::lock_guard<std::mutex> lock(m_buildLogMutex);
        m_buildLog = scriptsOnly ? "Nova GameScripts Build Started\n" : "Nova Game Build Started\n";
        m_buildLog += "Project: " + root.string() + "\n";
        m_buildLog += "Output: " + buildDir.string() + "\n\n";
        m_buildLogScrollToBottom = true;
    }
    {
        std::lock_guard<std::mutex> lock(m_buildResultMutex);
        m_buildResultReady = false;
        m_buildResultSucceeded = false;
    }

    m_buildThread = std::thread(
        [this,
        project,
        scriptsOnly,
        needsConfigure,
        pdbSuffix,
        root,
        buildDir,
        sdkDir,
        exePath,
        configuration]()
        {
            auto finishBuild = [this](bool succeeded)
                {
                    {
                        std::lock_guard<std::mutex> lock(m_buildResultMutex);
                        m_buildResultSucceeded = succeeded;
                        m_buildResultReady = true;
                    }
                };

            auto appendLog =
                [this](const std::string& text)
                {
                    std::lock_guard<std::mutex> lock(
                        m_buildLogMutex);

                    m_buildLog += text;
                    m_buildLogScrollToBottom = true;
                };

            if (scriptsOnly)
                ScriptHost::CleanupStaleArtifacts(project);

            // Configure the project only when needed (first build or explicit reconfigure)
            if (needsConfigure)
            {
                std::string configureCmd =
                    "cmake"
                    " -S \"" + root.string() + "\""
                    " -B \"" + buildDir.string() + "\""
                    " -DNOVA_SDK_DIR=\"" + sdkDir.string() + "\"";

                appendLog(
                    "\n[Configure]\n" +
                    configureCmd +
                    "\n\n");

                SECURITY_ATTRIBUTES sa{};
                sa.nLength = sizeof(sa);
                sa.bInheritHandle = TRUE;

                HANDLE hRead = nullptr;
                HANDLE hWrite = nullptr;

                if (!CreatePipe(&hRead, &hWrite, &sa, 0))
                {
                    appendLog("[ERROR] Failed to create pipe.\n");
                    finishBuild(false);
                    return;
                }

                SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

                STARTUPINFOA si{};
                si.cb = sizeof(si);
                si.hStdOutput = hWrite;
                si.hStdError = hWrite;
                si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_HIDE;

                PROCESS_INFORMATION pi{};
                std::string cmdLine = configureCmd;

                bool launched = CreateProcessA(
                    nullptr, cmdLine.data(), nullptr, nullptr, TRUE,
                    CREATE_NO_WINDOW, nullptr, root.string().c_str(), &si, &pi);

                CloseHandle(hWrite);

                if (!launched)
                {
                    appendLog("[ERROR] Failed to run CMake configure.\n");
                    CloseHandle(hRead);
                    finishBuild(false);
                    return;
                }

                char buffer[512];
                DWORD bytesRead = 0;
                while (ReadFile(hRead, buffer, sizeof(buffer) - 1, &bytesRead, nullptr) && bytesRead > 0)
                {
                    buffer[bytesRead] = '\0';
                    appendLog(buffer);
                }

                CloseHandle(hRead);
                WaitForSingleObject(pi.hProcess, INFINITE);

                DWORD exitCode = 0;
                GetExitCodeProcess(pi.hProcess, &exitCode);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);

                if (exitCode != 0)
                {
                    appendLog("\n[ERROR] CMake configure failed.\n");
                    finishBuild(false);
                    return;
                }
            }

            // Build the requested target. CMake keeps this incremental.
            std::string buildCmd =
                "cmake"
                " --build \"" + buildDir.string() + "\""
                " --config " + configuration;
            if (scriptsOnly)
            {
                buildCmd += " --target GameScripts";
                if (!pdbSuffix.empty())
                    buildCmd += " -- /p:NOVA_PDB_SUFFIX=" + pdbSuffix;
            }
            else
            {
                buildCmd += " --target Game";
            }

            appendLog("\n[Build]\n" + buildCmd + "\n\n");

            {
                SECURITY_ATTRIBUTES sa{};
                sa.nLength =
                    sizeof(sa);
                sa.bInheritHandle = TRUE;

                HANDLE hRead = nullptr;
                HANDLE hWrite = nullptr;

                if (!CreatePipe(
                    &hRead,
                    &hWrite,
                    &sa,
                    0))
                {
                    appendLog(
                        "[ERROR] Failed to create pipe.\n");

                    finishBuild(false);
                    return;
                }

                SetHandleInformation(
                    hRead,
                    HANDLE_FLAG_INHERIT,
                    0);

                STARTUPINFOA si{};
                si.cb = sizeof(si);
                si.hStdOutput = hWrite;
                si.hStdError = hWrite;
                si.dwFlags =
                    STARTF_USESTDHANDLES |
                    STARTF_USESHOWWINDOW;
                si.wShowWindow = SW_HIDE;

                PROCESS_INFORMATION pi{};

                std::string cmdLine =
                    buildCmd;

                bool launched =
                    CreateProcessA(
                        nullptr,
                        cmdLine.data(),
                        nullptr,
                        nullptr,
                        TRUE,
                        CREATE_NO_WINDOW,
                        nullptr,
                        root.string().c_str(),
                        &si,
                        &pi);

                CloseHandle(hWrite);

                if (!launched)
                {
                    appendLog(
                        "[ERROR] Failed to run CMake build.\n");

                    CloseHandle(hRead);
                    finishBuild(false);
                    return;
                }

                char buffer[512];
                DWORD bytesRead = 0;

                while (ReadFile(
                    hRead,
                    buffer,
                    sizeof(buffer) - 1,
                    &bytesRead,
                    nullptr) &&
                    bytesRead > 0)
                {
                    buffer[bytesRead] = '\0';
                    appendLog(buffer);
                }

                CloseHandle(hRead);

                WaitForSingleObject(
                    pi.hProcess,
                    INFINITE);

                DWORD exitCode = 0;

                GetExitCodeProcess(
                    pi.hProcess,
                    &exitCode);

                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);

                if (exitCode != 0)
                {
                    appendLog(
                        "\nBuild FAILED.\n");

                    finishBuild(false);
                    return;
                }
            }

            if (!scriptsOnly && !std::filesystem::exists(exePath))
            {
                appendLog(
                    "\n[ERROR] Build succeeded but "
                    "Game.exe was not found at:\n" +
                    exePath.string() +
                    "\n");

                finishBuild(false);
                return;
            }

            if (!scriptsOnly)
            {
                appendLog("\nBuild Succeeded.\n");

                // Copy vcpkg DLLs next to Game.exe
                std::error_code cec;
                for (const auto& triplet :
                    std::filesystem::directory_iterator(sdkDir / "vcpkg_installed", cec))
                {
                    const auto binDir = triplet.path() / "bin";
                    if (!std::filesystem::is_directory(binDir, cec))
                        continue;

                    for (const auto& f : std::filesystem::directory_iterator(binDir, cec))
                    {
                        if (f.path().extension() == ".dll")
                            std::filesystem::copy_file(
                                f.path(),
                                exePath.parent_path() / f.path().filename(),
                                std::filesystem::copy_options::skip_existing,
                                cec);
                    }
                }
            }
            else
                appendLog("\nGameScripts Build Succeeded.\n");

            finishBuild(true);
        });
    return true;
}

void ScenePanel::drawBuildLog()
{
    ImGui::SetNextWindowSize(ImVec2(700, 400), ImGuiCond_FirstUseEver);
    if (m_focusBuildOutputOnce)
    {
        ImGui::SetNextWindowFocus();
        m_focusBuildOutputOnce = false;
    }

    if (!ImGui::Begin(NOVA_WIN_BUILD_OUTPUT))
    {
        ImGui::End();
        return;
    }

    if (m_building)
    {
        ImGui::TextColored(Theme::WarnColor(), ICON_FA_SPINNER "  Building...");
        ImGui::SameLine();
    }
    else
    {
        ImGui::TextDisabled(ICON_FA_CIRCLE_CHECK "  Idle");
        ImGui::SameLine();
    }

    if (ImGui::SmallButton(ICON_FA_TRASH_CAN "  Clear"))
    {
        std::lock_guard<std::mutex> lock(m_buildLogMutex);
        m_buildLog.clear();
    }

    ImGui::Separator();

    ImGui::BeginChild("##buildlog_scroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

    bool scrollToBottom = false;
    {
        std::lock_guard<std::mutex> lock(m_buildLogMutex);
        ImGui::TextUnformatted(m_buildLog.c_str());
        scrollToBottom = m_buildLogScrollToBottom;
        m_buildLogScrollToBottom = false;
    }

    if (scrollToBottom)
    {
        ImGui::SetScrollHereY(1.0f);
    }

    ImGui::EndChild();
    ImGui::End();
}

// Icon-only button. ImGui centers text by the font's line box, so icons of
// different shapes land a pixel or two off. This centers the glyph's own bounds.
static bool iconButton(const char* icon, const ImVec2& size)
{
    ImGui::PushID(icon);
    const bool clicked = ImGui::Button("##icon", size);
    ImGui::PopID();

    // Decode the first UTF-8 codepoint of the icon string
    const unsigned char* c = reinterpret_cast<const unsigned char*>(icon);
    unsigned int cp = c[0];
    if      ((cp & 0xE0) == 0xC0) cp = ((cp & 0x1F) << 6)  |  (c[1] & 0x3F);
    else if ((cp & 0xF0) == 0xE0) cp = ((cp & 0x0F) << 12) | ((c[1] & 0x3F) << 6) | (c[2] & 0x3F);
    else if ((cp & 0xF8) == 0xF0) cp = ((cp & 0x07) << 18) | ((c[1] & 0x3F) << 12) | ((c[2] & 0x3F) << 6) | (c[3] & 0x3F);

    ImFont* font = ImGui::GetFont();
    const float fontSize = ImGui::GetFontSize();
    const ImVec2 rMin = ImGui::GetItemRectMin();
    const ImVec2 rMax = ImGui::GetItemRectMax();
    if (const ImFontGlyph* g = font->FindGlyphNoFallback(static_cast<ImWchar>(cp)))
    {
        const float scale = fontSize / font->FontSize;
        const float gw = (g->X1 - g->X0) * scale;
        const float gh = (g->Y1 - g->Y0) * scale;
        const ImVec2 pos(std::floor((rMin.x + rMax.x - gw) * 0.5f - g->X0 * scale),
                         std::floor((rMin.y + rMax.y - gh) * 0.5f - g->Y0 * scale));
        ImGui::GetWindowDrawList()->AddText(font, fontSize, pos, ImGui::GetColorU32(ImGuiCol_Text), icon);
    }
    return clicked;
}

void ScenePanel::Play()
{
    if (!m_ctxRef || m_ctxRef->IsPlaying())
        return;

    if (m_activeTab < 0 || m_activeTab >= static_cast<int>(m_sceneTabs.size()) || !m_ctxRef->activeSceneRef)
        return;

    resetViewportSelectionState();
    s_gizmoDragging = false;
    s_gizmoSnapshots.clear();

    SceneTab& tab = m_sceneTabs[m_activeTab];

    // Capture exact pre-Play scene snapshot in memory (without modifying the .nvsn file on disk)
    SceneSerializer serializer;
    m_playSnapshot = serializer.SerializeToJson(*tab.scene);
    m_prePlayDirty = tab.isDirty;
    m_prePlaySelectedEntity = m_ctxRef->selectedEntity;
    m_prePlaySelection = m_ctxRef->selection;
    m_prePlayCamOffset = m_editorCamera.GetOffset();
    m_prePlayCamZoom = m_editorCamera.GetZoom();

    // Find selected entity index so we can remap selection cleanly if IDs re-index
    int selectedIdx = -1;
    if (m_prePlaySelectedEntity >= 0)
    {
        const auto& ents = tab.scene->GetEntities();
        for (size_t i = 0; i < ents.size(); ++i)
        {
            if (static_cast<int>(ents[i].id) == m_prePlaySelectedEntity)
            {
                selectedIdx = static_cast<int>(i);
                break;
            }
        }
    }

    // Apply project input bindings & physics settings before loading the Play world
    if (onBeforeEnterPlay)
        onBeforeEnterPlay();

    // Destroy any Edit-mode behavior instances before rebuilding world
    if (auto scriptSys = m_ecsRef->GetSystem<ScriptSystem>())
        scriptSys->DestroyAllInstances();

    std::vector<LoadedEntity> loaded;
    if (!m_sceneManagerRef->GetLoader()->LoadFromJson(m_playSnapshot, &loaded))
    {
        Debug::LogError("[Play] Failed to initialize Play scene from snapshot.");
        m_playSnapshot.Clear();
        return;
    }

    tab.scene->GetEntities().clear();
    for (const auto& e : loaded)
        tab.scene->AddEntity(e.id, e.name, e.parentId);

    if (m_sceneManagerRef)
    {
        m_sceneManagerRef->RequestSceneChange("");
        m_sceneManagerRef->SetCurrentScenePath(tab.filePath);
    }

    // Re-apply physics settings (Box2D world was recreated by DeleteAllEntities)
    if (onBeforeEnterPlay)
        onBeforeEnterPlay();

    m_ctxRef->selection.clear();
    if (selectedIdx >= 0 && selectedIdx < static_cast<int>(loaded.size()))
    {
        m_ctxRef->selectedEntity = static_cast<int>(loaded[selectedIdx].id);
        m_ctxRef->selection.push_back(loaded[selectedIdx].id);
    }
    else
    {
        m_ctxRef->selectedEntity = -1;
    }

    m_stepRequested = false;
    m_ctxRef->playMode = PlayMode::Playing;
    ImGui::ClearActiveID();
    ImGui::SetWindowFocus(NOVA_WIN_SCENE);
    Debug::LogInfo("[Play] Play mode started.");
}

void ScenePanel::TogglePause()
{
    if (!m_ctxRef || !m_ctxRef->IsPlaying())
        return;

    if (m_ctxRef->playMode == PlayMode::Playing)
    {
        m_ctxRef->playMode = PlayMode::Paused;
        Debug::LogInfo("[Play] Paused.");
    }
    else
    {
        m_ctxRef->playMode = PlayMode::Playing;
        Debug::LogInfo("[Play] Resumed.");
    }
}

void ScenePanel::StepFrame()
{
    if (!m_ctxRef || !m_ctxRef->IsPlaying())
        return;

    m_ctxRef->playMode = PlayMode::Paused;
    m_stepRequested = true;
}

bool ScenePanel::ConsumeStepRequest()
{
    const bool req = m_stepRequested;
    m_stepRequested = false;
    return req;
}

void ScenePanel::Stop()
{
    if (!m_ctxRef || !m_ctxRef->IsPlaying())
        return;

    // 1. Call OnDestroy() on all active runtime behaviors
    if (m_sceneManagerRef)
        m_sceneManagerRef->RequestSceneChange("");
    if (auto scriptSys = m_ecsRef->GetSystem<ScriptSystem>())
        scriptSys->DestroyAllInstances();

    m_stepRequested = false;
    m_ctxRef->playMode = PlayMode::Edit;

    // 2. Restore exact pre-Play scene snapshot
    if (m_activeTab >= 0 && m_activeTab < static_cast<int>(m_sceneTabs.size()) &&
        m_ctxRef->activeSceneRef && m_playSnapshot.IsObject())
    {
        SceneTab& tab = m_sceneTabs[m_activeTab];
        std::vector<LoadedEntity> loaded;
        if (m_sceneManagerRef->GetLoader()->LoadFromJson(m_playSnapshot, &loaded))
        {
            tab.scene->GetEntities().clear();
            for (const auto& e : loaded)
                tab.scene->AddEntity(e.id, e.name, e.parentId);
            m_ecsOwner = tab.scene.get();
        }
        else
        {
            Debug::LogError("[Play] Failed to restore scene snapshot on Stop.");
        }

        tab.isDirty = m_prePlayDirty;

        // Restore selection safely
        m_ctxRef->selectedEntity = -1;
        m_ctxRef->selection.clear();
        if (m_prePlaySelectedEntity >= 0 && m_ecsRef->EntityExists(static_cast<EntityID>(m_prePlaySelectedEntity)))
            m_ctxRef->selectedEntity = m_prePlaySelectedEntity;
        for (EntityID id : m_prePlaySelection)
            if (m_ecsRef->EntityExists(id))
                m_ctxRef->selection.push_back(id);
    }

    m_editorCamera.SetOffset(m_prePlayCamOffset);
    m_editorCamera.SetZoom(m_prePlayCamZoom);
    m_playSnapshot.Clear();

    Debug::LogInfo("[Play] Play mode stopped; scene restored.");
}

void ScenePanel::drawTabBar()
{
    if (m_sceneTabs.empty()) return;

    const bool playing = m_ctxRef && m_ctxRef->IsPlaying();
    if (playing)
        ImGui::BeginDisabled();

    ImGuiTabBarFlags tabFlags = ImGuiTabBarFlags_Reorderable |
        ImGuiTabBarFlags_AutoSelectNewTabs |
        ImGuiTabBarFlags_FittingPolicyScroll;

    if (!ImGui::BeginTabBar("##SceneTabs", tabFlags))
    {
        if (playing) ImGui::EndDisabled();
        return;
    }

    for (int i = 0; i < (int)m_sceneTabs.size(); i++)
    {
        SceneTab& tab = m_sceneTabs[i];

        char label[256];
        std::snprintf(label, sizeof(label), "%s###tab%d", tab.name.c_str(), i);

        ImGuiTabItemFlags itemFlags = ImGuiTabItemFlags_None;
        if (tab.isDirty)
            itemFlags |= ImGuiTabItemFlags_UnsavedDocument;
        if (m_tabToSelect == i)
        {
            itemFlags |= ImGuiTabItemFlags_SetSelected;
            m_tabToSelect = -1;
        }

        const bool isActiveTab = (m_activeTab == i);
        ImGui::PushStyleColor(ImGuiCol_Text, isActiveTab ? Theme::OnAccent() : Theme::Rgb(165, 168, 175));
        bool open = true;
        if (ImGui::BeginTabItem(label, &open, itemFlags))
        {
            if (m_activeTab != i && !playing)
            {
                m_activeTab = i;
                onTabChanged(i);
            }

            if (!tab.filePath.empty())
            {
                m_ctxRef->activeScenePath = tab.filePath;
            }
            else
            {
                m_ctxRef->activeScenePath.clear();
            }
            m_ctxRef->activeSceneRef = tab.scene.get();
            ImGui::EndTabItem();
        }
        ImGui::PopStyleColor();

        if (!open && !playing)
        {
            if (tab.isDirty)
            {
                m_pendingClose = i;
                m_openClosePopup = true;
            }
            else
            {
                closeScene(i);
                break;
            }
        }
    }

    ImGui::EndTabBar();
    if (playing)
        ImGui::EndDisabled();
    drawClosePrompt();
}

void ScenePanel::drawSceneToolBar()
{
    constexpr float kBtnH = 28.0f;   // CHANGED: one height for every item
    constexpr float kIconW = 32.0f;

    // CHANGED: vertical padding 0 so the explicit height controls the size
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 0.0f));

    auto toolBtn = [&](const char* label, bool active, const char* tooltip)
        {
            if (active)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentFill());
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentFillHover());
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentFillActive());
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
            }

            const bool clicked = iconButton(label, ImVec2(kIconW, kBtnH));

            if (active)
                ImGui::PopStyleColor(4);

            if (tooltip && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tooltip);

            return clicked;
        };

    auto toggleBtn = [&](const char* label, bool& value, const char* tooltip)
        {
            if (value)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentSoft());
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::Rgb(66, 133, 244, 0.16f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::Rgb(66, 133, 244, 0.16f));
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentText());
            }
            else
            {
                // Hover stays dark so the dim icon keeps 7:1 contrast
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::Rgb(255, 255, 255, 0.06f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::Rgb(255, 255, 255, 0.06f));
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextDim());
            }

            if (iconButton(label, ImVec2(kIconW, kBtnH)))
                value = !value;
            ImGui::PopStyleColor(4);

            if (tooltip && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s (%s)", tooltip, value ? "on" : "off");
        };

    auto groupSeparator = [&]()
        {
            ImGui::SameLine(0.0f, 10.0f);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + 4.0f), ImVec2(p.x, p.y + kBtnH - 4.0f),
                Theme::U32(Theme::Border()), 1.0f);
            ImGui::Dummy(ImVec2(1.0f, kBtnH));                 // CHANGED: same height
            ImGui::SameLine(0.0f, 10.0f);
        };

    const bool isPlaying = m_ctxRef && m_ctxRef->IsPlaying();
    const bool isPaused  = m_ctxRef && m_ctxRef->playMode == PlayMode::Paused;
    const bool hasScene  = HasOpenScenes() && m_activeTab >= 0;

    ImGui::BeginDisabled(isPlaying);
    if (toolBtn(ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, m_gizmoOp == ImGuizmo::TRANSLATE, "Translate (W)"))
        m_gizmoOp = ImGuizmo::TRANSLATE;
    ImGui::SameLine(0.0f, 2.0f);
    if (toolBtn(ICON_FA_ROTATE, m_gizmoOp == ImGuizmo::ROTATE, "Rotate (E)"))
        m_gizmoOp = ImGuizmo::ROTATE;
    ImGui::SameLine(0.0f, 2.0f);
    if (toolBtn(ICON_FA_UP_RIGHT_AND_DOWN_LEFT_FROM_CENTER, m_gizmoOp == ImGuizmo::SCALE, "Scale (R)"))
        m_gizmoOp = ImGuizmo::SCALE;

    ImGui::SameLine(0.0f, 6.0f);

    bool isLocal = (m_gizmoMode == ImGuizmo::LOCAL);
    if (ImGui::Button(isLocal ? ICON_FA_CUBE "  Local" : ICON_FA_GLOBE "  World", ImVec2(88.0f, kBtnH)))
        m_gizmoMode = isLocal ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Toggle Local/World space coordinate system");

    groupSeparator();
    toggleBtn(ICON_FA_BORDER_ALL, m_showGrid, "Show grid");
    ImGui::SameLine(0.0f, 2.0f);
    toggleBtn(ICON_FA_MAGNET, m_showPhysicsDebug, "Show rigid body colliders");
    ImGui::SameLine(0.0f, 2.0f);
    toggleBtn(ICON_FA_VIDEO, m_showCameraBounds, "Show camera viewport and bounds");

    groupSeparator();
    if (ImGui::Button(ICON_FA_FILE_CIRCLE_PLUS "  New Scene", ImVec2(0.0f, kBtnH)))
        NewScene();
    ImGui::EndDisabled();

    // Play-in-Editor transport controls: Play/Stop, Pause, Step
    groupSeparator();
    {
        ImGui::BeginDisabled(!hasScene);
        if (!isPlaying)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::Success());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::SuccessHover());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::SuccessActive());
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
            if (ImGui::Button(ICON_FA_PLAY "  Play", ImVec2(0.0f, kBtnH)))
                Play();
            ImGui::PopStyleColor(4);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Play in Editor (F5)");
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::DangerFill());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::DangerFillHover());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::DangerFillActive());
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
            if (ImGui::Button(ICON_FA_STOP "  Stop", ImVec2(0.0f, kBtnH)))
                Stop();
            ImGui::PopStyleColor(4);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Stop Play Mode and restore scene (Shift+F5)");
        }
        ImGui::EndDisabled();

        ImGui::SameLine(0.0f, 3.0f);
        ImGui::BeginDisabled(!isPlaying);
        if (isPaused)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::WarnColor());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::WarnColor());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::WarnColor());
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
        }
        if (iconButton(ICON_FA_PAUSE, ImVec2(kIconW, kBtnH)))
            TogglePause();
        if (isPaused)
            ImGui::PopStyleColor(4);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(isPaused ? "Resume (F6)" : "Pause (F6)");

        ImGui::SameLine(0.0f, 2.0f);
        if (iconButton(ICON_FA_FORWARD_STEP, ImVec2(kIconW, kBtnH)))
            StepFrame();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Step 1 Frame (F10)");
        ImGui::EndDisabled();
    }

    const char* compileLabel = m_building ? ICON_FA_SPINNER "  Compiling..." : ICON_FA_CODE "  Compile";
    const char* buildLabel   = m_building ? ICON_FA_SPINNER "  Building..."  : ICON_FA_HAMMER "  Build";
    const ImGuiStyle& st = ImGui::GetStyle();
    const float compileW = ImGui::CalcTextSize(compileLabel).x + st.FramePadding.x * 2.0f;
    const float buildW   = ImGui::CalcTextSize(buildLabel).x + st.FramePadding.x * 2.0f;
    const float rightX   = ImGui::GetWindowContentRegionMax().x - buildW - compileW - st.ItemSpacing.x;
    ImGui::SameLine(0.0f, 16.0f);
    ImGui::SetCursorPosX(std::max(rightX, ImGui::GetCursorPosX()));

    ImGui::BeginDisabled(m_building);
    if (ImGui::Button(compileLabel, ImVec2(compileW, kBtnH)))
        BuildScriptsNow();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Recompile GameScripts DLL (Ctrl+B)");
    ImGui::SameLine();
    if (ImGui::Button(buildLabel, ImVec2(buildW, kBtnH)))
        BuildStandaloneGame(false);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Build standalone Game.exe (right-click for Build & Run)");
    if (ImGui::BeginPopupContextItem("##BuildMenu"))
    {
        if (ImGui::MenuItem(ICON_FA_HAMMER "  Build Standalone Game.exe"))
            BuildStandaloneGame(false);
        if (ImGui::MenuItem(ICON_FA_ROCKET "  Build & Run Standalone Game.exe"))
            BuildStandaloneGame(true);
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();

    ImGui::PopStyleVar();

    if (!isPlaying && !ImGui::GetIO().WantTextInput)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_W)) m_gizmoOp = ImGuizmo::TRANSLATE;
        if (ImGui::IsKeyPressed(ImGuiKey_E)) m_gizmoOp = ImGuizmo::ROTATE;
        if (ImGui::IsKeyPressed(ImGuiKey_R)) m_gizmoOp = ImGuizmo::SCALE;
    }
}

void ScenePanel::drawGrid()
{
    ImDrawList* dl      = ImGui::GetWindowDrawList();
    ImVec2      origin  = ImGui::GetItemRectMin();
    ImVec2      size    = ImGui::GetItemRectSize();

    float   zoom = m_editorCamera.GetZoom();
    Vector2 off = m_editorCamera.GetOffset();

    float step = (float)m_gridSize * zoom;
    if (step < 4.0f) return;

    float phaseX = std::fmod(off.x * zoom, step);
    float phaseY = std::fmod(off.y * zoom, step);
    if (phaseX < 0.0f) phaseX += step;
    if (phaseY < 0.0f) phaseY += step;

    ImU32 lineColor = IM_COL32(255, 255, 255, 30);

    for (float x = origin.x - phaseX; x <= origin.x + size.x; x += step)
    {
        if (x < origin.x) continue;
        float worldX = off.x + (x - origin.x) / zoom;
        bool  isYAxis = (std::abs(worldX) < 0.5f / zoom);
        ImU32 col = isYAxis ? IM_COL32(140, 196, 120, 200) : lineColor;
        float thick = isYAxis ? 2.0f : 1.0f;
        dl->AddLine(ImVec2(x, origin.y), ImVec2(x, origin.y + size.y), col, thick);
    }

    for (float y = origin.y - phaseY; y <= origin.y + size.y; y += step)
    {
        if (y < origin.y) continue;
        float worldY = off.y + (y - origin.y) / zoom;
        bool  isXAxis = (std::abs(worldY) < 0.5f / zoom);
        ImU32 col = isXAxis ? IM_COL32(255, 100, 100, 200) : lineColor;
        float thick = isXAxis ? 2.0f : 1.0f;
        dl->AddLine(ImVec2(origin.x, y), ImVec2(origin.x + size.x, y), col, thick);
    }
}

void ScenePanel::drawSceneViewport()
{
    ImVec2 viewSize = ImGui::GetContentRegionAvail();
    int w = (int)viewSize.x;
    int h = (int)viewSize.y;
    if (w < 1 || h < 1) return;

    m_editorCamera.SetViewportSize(w, h);

    if (w != m_vpWidth || h != m_vpHeight)
        resizeFBO(w, h);

    ImGui::Image(
        (ImTextureID)(intptr_t)m_colorTex,
        viewSize,
        ImVec2(0, 1),
        ImVec2(1, 0)
    );

    const ImVec2 imgMin = ImGui::GetItemRectMin();
    const ImVec2 imgSize = ImGui::GetItemRectSize();
    const ImVec2 imgMax(imgMin.x + imgSize.x, imgMin.y + imgSize.y);
    const bool viewportHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_None);

    m_viewportFocused = ImGui::IsWindowFocused() || viewportHovered;

    const bool isPlaying = m_ctxRef && m_ctxRef->IsPlaying();
    if (isPlaying)
    {
        resetViewportSelectionState();
        if (viewportHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            ImGui::ClearActiveID();
            ImGui::SetWindowFocus();
        }

        const bool isPaused = (m_ctxRef->playMode == PlayMode::Paused);
        const ImVec4 tint = isPaused ? Theme::WarnColor() : Theme::Success();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRect(imgMin, imgMax, Theme::U32(tint, 0.85f), 0.0f, 0, 2.5f);

        const char* badge = isPaused ? ICON_FA_PAUSE "  PAUSED" : ICON_FA_PLAY "  PLAYING";
        const ImVec2 ts = ImGui::CalcTextSize(badge);
        const ImVec2 pad(10.0f, 4.0f);
        const ImVec2 bMax(imgMax.x - 10.0f, imgMin.y + 10.0f + ts.y + pad.y * 2.0f);
        const ImVec2 bMin(bMax.x - ts.x - pad.x * 2.0f, imgMin.y + 10.0f);
        dl->AddRectFilled(bMin, bMax, Theme::U32(tint, 0.88f), 4.0f);
        dl->AddText(ImVec2(bMin.x + pad.x, bMin.y + pad.y), Theme::U32(Theme::OnAccent()), badge);
        return;
    }

    if (m_ctxRef)
        m_ctxRef->PruneSelection(m_ctxRef->activeSceneRef);

    if (m_showGrid && m_vpWidth > 0 && m_vpHeight > 0)
        drawGrid();

    if (m_showPhysicsDebug)
        DrawRigidBodyDebug(imgMin, imgSize);

    if (m_showCameraBounds)
        DrawViewOutlines(imgMin, imgSize);

    DrawSceneIconsAndOutlines(imgMin, imgSize);

    const bool gizmoConsumed = DrawGizmo(imgMin, imgSize);

    handleViewportSelection(imgMin, imgSize, viewportHovered, gizmoConsumed);

    if (viewportHovered)
    {
        ImVec2 delta = ImGui::GetIO().MouseDelta;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
            ImGui::IsMouseDown(ImGuiMouseButton_Middle))
        {
            panEditorCamera(-delta.x, -delta.y);
        }

        float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f)
        {
            float oldZoom = m_editorCamera.GetZoom();
            float newZoom = std::max(0.1f, std::min(oldZoom * (1.0f + wheel * 0.1f), 10.0f));
            m_editorCamera.SetZoom(newZoom);
        }
    }
}

void ScenePanel::resetViewportSelectionState()
{
    m_mouseDownInViewport = false;
    m_boxSelecting = false;
    m_boxAdditive = false;
    m_lastPickScreenPos = ImVec2(-1e9f, -1e9f);
    m_lastPickCandidates.clear();
    m_lastPickIndex = 0;
}

void ScenePanel::DrawSceneIconsAndOutlines(ImVec2 imgMin, ImVec2 imgSize)
{
    if (!m_ctxRef || !m_ctxRef->activeSceneRef || !m_ecsRef)
        return;

    const float zoom = m_editorCamera.GetZoom();
    if (zoom <= 0.0f || !std::isfinite(zoom))
        return;

    const Vector2 camOffset = m_editorCamera.GetOffset();
    const ImVec2 imgMax(imgMin.x + imgSize.x, imgMin.y + imgSize.y);

    auto toScreen = [&](const Vector2& w)
    {
        return ImVec2(
            imgMin.x + (w.x - camOffset.x) * zoom,
            imgMin.y + (w.y - camOffset.y) * zoom);
    };

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(imgMin, imgMax, true);

    const ImVec2 mousePos = ImGui::GetMousePos();
    const bool popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    const bool vpHovered = !popupOpen &&
        mousePos.x >= imgMin.x && mousePos.x <= imgMax.x &&
        mousePos.y >= imgMin.y && mousePos.y <= imgMax.y &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

    const auto& sceneEntities = m_ctxRef->activeSceneRef->GetEntities();

    // 1. Draw small clickable editor icons for entities with no visible size (cameras, empties, script-only)
    for (size_t i = 0; i < sceneEntities.size(); ++i)
    {
        const EntityID id = sceneEntities[i].id;
        EntityOBB obb;
        if (!ComputeEntityBounds(m_ecsRef, id, i, zoom, obb) || !obb.isIconOnly)
            continue;

        const ImVec2 sc = toScreen(obb.center);
        if (sc.x < imgMin.x - 24.0f || sc.x > imgMax.x + 24.0f ||
            sc.y < imgMin.y - 24.0f || sc.y > imgMax.y + 24.0f)
            continue;

        const ImVec2 bMin(sc.x - kIconHalfPx, sc.y - kIconHalfPx);
        const ImVec2 bMax(sc.x + kIconHalfPx, sc.y + kIconHalfPx);
        const bool selected = m_ctxRef->IsSelected(id);
        const bool hovered = vpHovered &&
            mousePos.x >= bMin.x && mousePos.x <= bMax.x &&
            mousePos.y >= bMin.y && mousePos.y <= bMax.y;

        const char* glyph = ICON_FA_CUBE;
        ImU32 glyphCol = IM_COL32(205, 210, 220, 235);
        if (m_ecsRef->HasComponent<Camera2D>(id))
        {
            glyph = ICON_FA_VIDEO;
            glyphCol = IM_COL32(242, 201, 109, 245);
        }
        else if (m_ecsRef->HasComponent<BehaviorScript>(id))
        {
            glyph = ICON_FA_FILE_CODE;
            glyphCol = IM_COL32(142, 198, 255, 245);
        }

        const ImU32 bgCol = selected
            ? IM_COL32(36, 62, 104, 215)
            : (hovered ? IM_COL32(46, 52, 62, 215) : IM_COL32(22, 24, 28, 185));
        const ImU32 borderCol = hovered
            ? IM_COL32(210, 228, 255, 220)
            : IM_COL32(120, 128, 142, 165);

        dl->AddRectFilled(bMin, bMax, bgCol, 5.0f);
        if (!selected)
            dl->AddRect(bMin, bMax, borderCol, 5.0f, 0, 1.0f);

        const ImVec2 gs = ImGui::CalcTextSize(glyph);
        dl->AddText(ImVec2(std::floor(sc.x - gs.x * 0.5f), std::floor(sc.y - gs.y * 0.5f)), glyphCol, glyph);
    }

    // 2. Draw constant-pixel-thickness selection outlines (secondary first, primary on top)
    const EntityID primary = m_ctxRef->PrimarySelected();

    auto drawOutlineFor = [&](EntityID id, bool isPrimary)
    {
        EntityOBB obb;
        if (!ComputeEntityBounds(m_ecsRef, id, 0, zoom, obb))
            return;

        const float thickness = isPrimary ? 2.4f : 1.5f;
        const float shadowThickness = thickness + 1.8f;
        const ImU32 shadowCol = IM_COL32(0, 0, 0, isPrimary ? 155 : 115);
        const ImU32 lineCol = isPrimary
            ? IM_COL32(140, 222, 255, 255)   // Brighter highlight for most recently selected
            : IM_COL32(66, 133, 244, 220);   // Crisp accent blue for other selected entities
        const ImU32 fillCol = isPrimary
            ? IM_COL32(140, 222, 255, 20)
            : IM_COL32(66, 133, 244, 14);

        if (obb.isIconOnly)
        {
            const ImVec2 sc = toScreen(obb.center);
            const ImVec2 rMin(sc.x - kIconHalfPx - 1.0f, sc.y - kIconHalfPx - 1.0f);
            const ImVec2 rMax(sc.x + kIconHalfPx + 1.0f, sc.y + kIconHalfPx + 1.0f);
            dl->AddRect(rMin, rMax, shadowCol, 5.0f, 0, shadowThickness);
            dl->AddRect(rMin, rMax, lineCol, 5.0f, 0, thickness);
            return;
        }

        if (obb.isCircle)
        {
            const ImVec2 sc = toScreen(obb.center);
            const float sr = obb.circleRadius * zoom;
            dl->AddCircleFilled(sc, sr, fillCol, 0);
            dl->AddCircle(sc, sr, shadowCol, 0, shadowThickness);
            dl->AddCircle(sc, sr, lineCol, 0, thickness);
            return;
        }

        const ImVec2 s0 = toScreen(obb.corners[0]);
        const ImVec2 s1 = toScreen(obb.corners[1]);
        const ImVec2 s2 = toScreen(obb.corners[2]);
        const ImVec2 s3 = toScreen(obb.corners[3]);

        dl->AddQuadFilled(s0, s1, s2, s3, fillCol);
        dl->AddQuad(s0, s1, s2, s3, shadowCol, shadowThickness);
        dl->AddQuad(s0, s1, s2, s3, lineCol, thickness);

        if (isPrimary)
        {
            constexpr float kCornerHalf = 2.5f;
            const ImVec2 pts[4] = { s0, s1, s2, s3 };
            for (const ImVec2& p : pts)
            {
                dl->AddRectFilled(
                    ImVec2(p.x - kCornerHalf - 0.5f, p.y - kCornerHalf - 0.5f),
                    ImVec2(p.x + kCornerHalf + 0.5f, p.y + kCornerHalf + 0.5f),
                    shadowCol);
                dl->AddRectFilled(
                    ImVec2(p.x - kCornerHalf, p.y - kCornerHalf),
                    ImVec2(p.x + kCornerHalf, p.y + kCornerHalf),
                    lineCol);
            }
        }
    };

    for (EntityID id : m_ctxRef->selection)
    {
        if (id != primary)
            drawOutlineFor(id, false);
    }
    if (primary != INVALID_ENTITY && m_ctxRef->IsSelected(primary))
        drawOutlineFor(primary, true);

    dl->PopClipRect();
}

void ScenePanel::handleViewportSelection(ImVec2 imgMin, ImVec2 imgSize, bool viewportHovered, bool gizmoConsumed)
{
    if (!m_ctxRef || !m_ctxRef->activeSceneRef || !m_ecsRef)
    {
        resetViewportSelectionState();
        return;
    }

    const float zoom = m_editorCamera.GetZoom();
    if (zoom <= 0.0f || !std::isfinite(zoom))
        return;

    const Vector2 camOffset = m_editorCamera.GetOffset();
    const ImVec2 imgMax(imgMin.x + imgSize.x, imgMin.y + imgSize.y);
    const ImVec2 mousePos = ImGui::GetMousePos();
    const ImGuiIO& io = ImGui::GetIO();
    const bool popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

    auto screenToWorld = [&](const ImVec2& sp)
    {
        return Vector2(
            camOffset.x + (sp.x - imgMin.x) / zoom,
            camOffset.y + (sp.y - imgMin.y) / zoom);
    };

    auto collectHitsAt = [&](const ImVec2& sp) -> std::vector<EntityID>
    {
        const Vector2 wp = screenToWorld(sp);
        std::vector<EntityOBB> hits;
        const auto& sceneEntities = m_ctxRef->activeSceneRef->GetEntities();
        for (size_t i = 0; i < sceneEntities.size(); ++i)
        {
            EntityOBB obb;
            if (!ComputeEntityBounds(m_ecsRef, sceneEntities[i].id, i, zoom, obb))
                continue;
            if (PointHitsOBB(obb, wp, sp, imgMin, camOffset, zoom))
                hits.push_back(obb);
        }
        std::sort(hits.begin(), hits.end(), HitTopMostFirst);

        std::vector<EntityID> ids;
        ids.reserve(hits.size());
        for (const auto& h : hits)
            ids.push_back(h.entity);
        return ids;
    };

    // Gizmo handles and open popups always take priority over viewport selection
    if (gizmoConsumed || popupOpen)
    {
        m_mouseDownInViewport = false;
        m_boxSelecting = false;
        return;
    }

    // Left mouse button pressed inside the Scene viewport
    if (viewportHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        ImGui::SetWindowFocus();

        const std::vector<EntityID> hits = collectHitsAt(mousePos);
        if (!hits.empty())
        {
            // Clicked on an entity (do not start a box drag)
            m_mouseDownInViewport = false;
            m_boxSelecting = false;

            if (io.KeyCtrl)
            {
                m_ctxRef->ToggleSelection(hits[0], true);
                m_lastPickScreenPos = ImVec2(-1e9f, -1e9f);
                m_lastPickCandidates.clear();
                m_lastPickIndex = 0;
            }
            else
            {
                const float dx = mousePos.x - m_lastPickScreenPos.x;
                const float dy = mousePos.y - m_lastPickScreenPos.y;
                const bool sameSpot = (dx * dx + dy * dy) <= (kOverlapCycleTolerancePx * kOverlapCycleTolerancePx);
                const bool canCycle = sameSpot &&
                    hits.size() > 1 &&
                    hits == m_lastPickCandidates &&
                    m_lastPickIndex < hits.size() &&
                    m_ctxRef->selection.size() == 1 &&
                    m_ctxRef->PrimarySelected() == hits[m_lastPickIndex];

                if (canCycle)
                {
                    m_lastPickIndex = (m_lastPickIndex + 1) % hits.size();
                    m_ctxRef->SelectOnly(hits[m_lastPickIndex], true);
                }
                else
                {
                    m_lastPickScreenPos = mousePos;
                    m_lastPickCandidates = hits;
                    m_lastPickIndex = 0;
                    m_ctxRef->SelectOnly(hits[0], true);
                }
            }
        }
        else
        {
            // Started on empty space: wait for drag threshold or release-to-clear
            m_mouseDownInViewport = true;
            m_boxSelecting = false;
            m_boxAdditive = io.KeyCtrl;
            m_dragStartScreen = mousePos;
        }
    }

    // Track ongoing empty-space press / box drag
    if (m_mouseDownInViewport)
    {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const float dx = mousePos.x - m_dragStartScreen.x;
            const float dy = mousePos.y - m_dragStartScreen.y;
            if (!m_boxSelecting && (dx * dx + dy * dy) >= (kBoxDragThresholdPx * kBoxDragThresholdPx))
                m_boxSelecting = true;

            if (m_boxSelecting)
            {
                const ImVec2 curClamped(
                    std::clamp(mousePos.x, imgMin.x, imgMax.x),
                    std::clamp(mousePos.y, imgMin.y, imgMax.y));
                const ImVec2 sMin(std::min(m_dragStartScreen.x, curClamped.x),
                                  std::min(m_dragStartScreen.y, curClamped.y));
                const ImVec2 sMax(std::max(m_dragStartScreen.x, curClamped.x),
                                  std::max(m_dragStartScreen.y, curClamped.y));

                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->PushClipRect(imgMin, imgMax, true);
                dl->AddRectFilled(sMin, sMax, Theme::U32(Theme::Accent(), 0.18f), 1.0f);
                dl->AddRect(sMin, sMax, Theme::U32(Theme::Accent(), 0.92f), 1.0f, 0, 1.5f);
                dl->PopClipRect();
            }
        }
        else
        {
            // Mouse released
            if (m_boxSelecting)
            {
                const ImVec2 curClamped(
                    std::clamp(mousePos.x, imgMin.x, imgMax.x),
                    std::clamp(mousePos.y, imgMin.y, imgMax.y));
                const ImVec2 sMin(std::min(m_dragStartScreen.x, curClamped.x),
                                  std::min(m_dragStartScreen.y, curClamped.y));
                const ImVec2 sMax(std::max(m_dragStartScreen.x, curClamped.x),
                                  std::max(m_dragStartScreen.y, curClamped.y));

                const Vector2 wMin = screenToWorld(sMin);
                const Vector2 wMax = screenToWorld(sMax);

                std::vector<EntityID> touched;
                const auto& sceneEntities = m_ctxRef->activeSceneRef->GetEntities();
                for (size_t i = 0; i < sceneEntities.size(); ++i)
                {
                    EntityOBB obb;
                    if (!ComputeEntityBounds(m_ecsRef, sceneEntities[i].id, i, zoom, obb))
                        continue;
                    if (WorldRectTouchesOBB(obb, wMin.x, wMin.y, wMax.x, wMax.y, sMin, sMax, imgMin, camOffset, zoom))
                        touched.push_back(obb.entity);
                }

                if (m_boxAdditive || io.KeyCtrl)
                {
                    if (!touched.empty())
                        m_ctxRef->AddToSelection(touched, true);
                }
                else
                {
                    if (!touched.empty())
                        m_ctxRef->SetSelection(touched, touched.back(), true);
                    else
                        m_ctxRef->ClearSelection();
                }

                m_lastPickScreenPos = ImVec2(-1e9f, -1e9f);
                m_lastPickCandidates.clear();
                m_lastPickIndex = 0;
            }
            else if (!m_boxAdditive && !io.KeyCtrl)
            {
                // Plain click on empty space clears selection
                m_ctxRef->ClearSelection();
                m_lastPickScreenPos = ImVec2(-1e9f, -1e9f);
                m_lastPickCandidates.clear();
                m_lastPickIndex = 0;
            }

            m_mouseDownInViewport = false;
            m_boxSelecting = false;
        }
    }
}

void ScenePanel::panEditorCamera(float dx, float dy)
{
    float   zoom = m_editorCamera.GetZoom();
    Vector2 current = m_editorCamera.GetOffset();
    m_editorCamera.SetOffset({ current.x + dx / zoom, current.y + dy / zoom });
}

void ScenePanel::onTabChanged(int index)
{
    if (index < 0 || index >= (int)m_sceneTabs.size()) return;

    m_ctxRef->history.Clear();
    m_ctxRef->ClearSelection();
    resetViewportSelectionState();
    s_gizmoDragging = false;
    s_gizmoSnapshots.clear();

    // Stash the tab whose entities are still in the ECS, if it has unsaved changes
    if (m_ecsOwner)
    {
        for (SceneTab& old : m_sceneTabs)
        {
            if (old.scene.get() != m_ecsOwner || !old.isDirty) continue;

            if (old.tempPath.empty())
            {
                static int s_counter = 0;
                std::error_code ec;
                auto dir = std::filesystem::temp_directory_path(ec) / "NovaEditorTabs";
                old.tempPath = (dir / ("tab_" + std::to_string(++s_counter) + ".nvsn")).string();
            }

            SceneSerializer serializer;
            if (!serializer.Save(*old.scene, old.tempPath))
            {
                Debug::LogWarn("Could not stash unsaved changes for '%s'", old.name.c_str());
                old.tempPath.clear();
            }
        }
    }

    SceneTab& tab = m_sceneTabs[index];

    // Prefer the unsaved copy, then the saved file
    std::error_code ec;
    std::string loadPath;
    bool fromTemp = false;
    if (!tab.tempPath.empty() && std::filesystem::exists(tab.tempPath, ec))
    {
        loadPath = tab.tempPath;
        fromTemp = true;
    }
    else if (!tab.filePath.empty() && std::filesystem::exists(tab.filePath, ec))
    {
        loadPath = tab.filePath;
    }

    if (!loadPath.empty())
    {
        std::vector<LoadedEntity> loaded;
        if (m_sceneManagerRef->GetLoader()->Load(loadPath, &loaded))
        {
            tab.scene->GetEntities().clear();
            for (const auto& e : loaded)
                tab.scene->AddEntity(e.id, e.name, e.parentId);

            if (!fromTemp) tab.isDirty = false;
            m_ecsOwner = tab.scene.get();
        }
        else
        {
            m_ecsOwner = nullptr;
        }
    }
    else
    {
        m_ecsRef->DeleteAllEntities();
        tab.scene->GetEntities().clear();
        m_ecsOwner = tab.scene.get();
    }
}

bool ScenePanel::resolveSceneCamera(Vector2& outPos, float& outZoom)
{
    if (!m_ctxRef->activeSceneRef || !m_ecsRef) return false;

    EntityID chosen   = INVALID_ENTITY;
    EntityID firstAny = INVALID_ENTITY;

    for (const auto& entity : m_ctxRef->activeSceneRef->GetEntities())
    {
        const EntityID id = static_cast<EntityID>(entity.id);
        const Camera2D* cam = m_ecsRef->GetComponent<Camera2D>(id);
        if (!cam) continue;

        if (firstAny == INVALID_ENTITY) firstAny = id;
        if (cam->isMain) { chosen = id; break; }
    }
    if (chosen == INVALID_ENTITY) chosen = firstAny;
    if (chosen == INVALID_ENTITY) return false;

    const Camera2D* cam         = m_ecsRef->GetComponent<Camera2D>(chosen);
    const WorldTransform2D* wt  = m_ecsRef->GetComponent<WorldTransform2D>(chosen);
    const Transform2D* t        = m_ecsRef->GetComponent<Transform2D>(chosen);

    outZoom = cam->GetZoom();
    outPos = wt ? wt->position : (t ? t->position : cam->GetOffset());
    return outZoom > 0.0f && std::isfinite(outZoom);
}

ScenePanel::ScenePanel(Context* ctx)
    : m_ctxRef(ctx)
{
    m_editorCamera.isMain = true;
    m_ecsRef = Services::Fetch<ECS>();
    m_sceneManagerRef = Services::Fetch<SceneManager>();

    if (m_sceneManagerRef)
    {
        m_sceneManagerRef->SetOnSceneChanged(
            [this](const std::string&, const std::vector<LoadedEntity>& loaded)
            {
                if (!m_ctxRef || !m_ctxRef->IsPlaying() || !m_ctxRef->activeSceneRef)
                    return;

                // Preserve selection by entity name across runtime scene transitions
                std::string prevSelectedName;
                if (m_ctxRef->HasSelection())
                {
                    if (const SceneEntity* prev = m_ctxRef->activeSceneRef->FindEntity(m_ctxRef->PrimarySelected()))
                        prevSelectedName = prev->name;
                }

                // Sync the Editor's Scene entity list to the newly loaded runtime ECS entities
                auto& entities = m_ctxRef->activeSceneRef->GetEntities();
                entities.clear();
                entities.reserve(loaded.size());
                EntityID matchedId = INVALID_ENTITY;
                for (const auto& e : loaded)
                {
                    entities.push_back({ e.id, e.name, e.parentId });
                    if (matchedId == INVALID_ENTITY && !prevSelectedName.empty() && e.name == prevSelectedName)
                        matchedId = e.id;
                }

                if (onBeforeEnterPlay)
                    onBeforeEnterPlay();

                if (matchedId != INVALID_ENTITY)
                    m_ctxRef->SelectOnly(matchedId, true);
                else
                    m_ctxRef->ClearSelection();
            });
    }
}

ScenePanel::~ScenePanel()
{
    if (m_sceneManagerRef)
        m_sceneManagerRef->SetOnSceneChanged(nullptr);
    if (m_buildThread.joinable())
        m_buildThread.join();
    destroyFBO();
}

void ScenePanel::Draw()
{
    ImGui::Begin(NOVA_WIN_SCENE);
    drawSceneToolBar();
    ImGui::Separator();

    if (m_sceneTabs.empty())
    {
        drawNoScenePlaceholder();
    }
    else
    {
        drawTabBar();
        ImGui::Separator();
        drawSceneViewport();
    }

    ImGui::End();

    drawBuildLog();
}

void ScenePanel::drawNoScenePlaceholder()
{
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float textHeight = ImGui::GetTextLineHeight() * 3.0f;
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (avail.y - textHeight) * 0.4f);

    const char* msg = "No scene is open";
    float textW = ImGui::CalcTextSize(msg).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - textW) * 0.5f);
    ImGui::TextDisabled("%s", msg);

    const char* hint = "Use File > Open Scene or Ctrl+O to open a scene";
    float hintW = ImGui::CalcTextSize(hint).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - hintW) * 0.5f);
    ImGui::TextDisabled("%s", hint);
}

void ScenePanel::NewScene()
{
    ProjectManager* pm = Services::Fetch<ProjectManager>();
    std::filesystem::path scenesDir;
    if (pm && pm->HasProject())
        scenesDir = pm->Current().scenes;

    // A name is taken if a tab uses it or a scene file already exists
    auto nameTaken = [&](const std::string& n)
        {
            std::string path = scenesDir.empty() ? std::string()
                : (scenesDir / (n + ".nvsn")).lexically_normal().string();
            for (const auto& t : m_sceneTabs)
                if (t.name == n || (!path.empty() && t.filePath == path))
                    return true;
            std::error_code ec;
            return !path.empty() && std::filesystem::exists(path, ec);
        };

    int idx = 0;
    char name[64];
    do { std::snprintf(name, sizeof(name), "Untitled_%d", idx++); } while (nameTaken(name));

    SceneTab tab;
    tab.name = name;
    tab.isNew = true;

    tab.isDirty = true;
    tab.scene = std::make_unique<Scene>(name);

    if (pm && pm->HasProject())
    {
        const ProjectInfo& project =
            pm->Current();

        tab.filePath =
            (project.scenes /
                (tab.name + ".nvsn"))
            .lexically_normal()
            .string();

        tab.scene->SetFilePath(
            tab.filePath);
    }

    m_sceneTabs.push_back(
        std::move(tab));
    m_tabToSelect = (int)m_sceneTabs.size() - 1;
}

void ScenePanel::closeScene(int index)
{
    if (index < 0 || index >= (int)m_sceneTabs.size()) return;

    m_ctxRef->history.Clear();
    const bool wasOwner = (m_ecsOwner == m_sceneTabs[index].scene.get());
    removeTemp(m_sceneTabs[index]);
    if (wasOwner) m_ecsOwner = nullptr;

    m_sceneTabs.erase(m_sceneTabs.begin() + index);

    if (m_sceneTabs.empty())
    {
        m_activeTab = -1;
        m_ctxRef->activeSceneRef = nullptr;
        m_ctxRef->activeScenePath.clear();
        m_ctxRef->selectedEntity = -1;
        m_ecsRef->DeleteAllEntities();
    }
    else if (wasOwner)
    {
        // Force the next shown tab to load its own entities
        m_activeTab = -1;
        m_ctxRef->selectedEntity = -1;
    }
    else if (m_activeTab >= (int)m_sceneTabs.size())
    {
        m_activeTab = (int)m_sceneTabs.size() - 1;
    }
}

bool ScenePanel::saveTab(SceneTab& tab)
{
    if (tab.filePath.empty()) return false;

    // This tab's entities are live in the ECS: save them directly
    if (tab.scene.get() == m_ecsOwner)
    {
        SceneSerializer serializer;
        return serializer.Save(*tab.scene, tab.filePath);
    }

    // Otherwise its unsaved state is in the temp copy
    std::error_code ec;
    if (!tab.tempPath.empty() && std::filesystem::exists(tab.tempPath, ec))
    {
        std::filesystem::create_directories(
            std::filesystem::path(tab.filePath).parent_path(), ec);
        std::filesystem::copy_file(tab.tempPath, tab.filePath,
            std::filesystem::copy_options::overwrite_existing, ec);
        return !ec;
    }
    return false;
}

void ScenePanel::drawClosePrompt()
{
    if (m_openClosePopup)
    {
        ImGui::OpenPopup("Unsaved Changes##close");
        m_openClosePopup = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
        ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (!ImGui::BeginPopupModal("Unsaved Changes##close", nullptr,
        ImGuiWindowFlags_AlwaysAutoResize))
        return;

    const int idx = m_pendingClose;
    if (idx < 0 || idx >= (int)m_sceneTabs.size())
    {
        m_pendingClose = -1;
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    SceneTab& tab = m_sceneTabs[idx];
    ImGui::Text("Save changes to '%s' before closing?", tab.name.c_str());
    ImGui::Spacing();

    if (ImGui::Button("Save", ImVec2(100, 0)))
    {
        if (saveTab(tab))
        {
            m_pendingClose = -1;
            ImGui::CloseCurrentPopup();
            closeScene(idx);
        }
        else
        {
            Debug::LogError("Could not save '%s'", tab.name.c_str());
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Don't Save", ImVec2(100, 0)))
    {
        m_pendingClose = -1;
        ImGui::CloseCurrentPopup();
        closeScene(idx);
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(100, 0)))
    {
        m_pendingClose = -1;
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

void ScenePanel::CloseAllScenes()
{
    m_ctxRef->history.Clear();

    for (auto& t : m_sceneTabs) removeTemp(t);
    m_ecsOwner = nullptr;

    m_sceneTabs.clear();
    m_activeTab = -1;
    m_lastActiveTab = -1;
    m_tabToSelect = -1;
    m_ctxRef->activeSceneRef = nullptr;
    m_ctxRef->activeScenePath.clear();
    m_ctxRef->ClearSelection();
    resetViewportSelectionState();
    s_gizmoDragging = false;
    s_gizmoSnapshots.clear();
    m_ecsRef->DeleteAllEntities();
}

void ScenePanel::SetActiveSceneFilePath(const std::string& filePath)
{
    if (m_activeTab < 0 || m_activeTab >= static_cast<int>(m_sceneTabs.size()))
        return;

    SceneTab& tab = m_sceneTabs[m_activeTab];
    tab.filePath = filePath;
    tab.name = std::filesystem::path(filePath).stem().string();
    tab.scene->SetFilePath(filePath);
    m_ctxRef->activeScenePath = filePath;
}

void ScenePanel::OpenSceneTab(const std::string& filePath)
{
    for (int i = 0; i < (int)m_sceneTabs.size(); i++)
    {
        if (m_sceneTabs[i].filePath == filePath)
        {
            m_tabToSelect = i;
            return;
        }
    }

    std::string name = std::filesystem::path(filePath).stem().string();

    SceneTab tab;
    tab.name = name;
    tab.filePath = filePath;
    tab.isDirty = false;
    tab.scene = std::make_unique<Scene>(name);
    tab.scene->SetFilePath(filePath);

    m_sceneTabs.push_back(std::move(tab));
    m_tabToSelect = (int)m_sceneTabs.size() - 1;
}

void ScenePanel::SetActiveTab(int index)
{
    if (index >= 0 && index < (int)m_sceneTabs.size())
        m_tabToSelect = index;
}

void ScenePanel::MarkSceneAsSaved()
{
    if (m_activeTab >= 0 && m_activeTab < (int)m_sceneTabs.size())
    {
        m_sceneTabs[m_activeTab].isNew = false;
        m_sceneTabs[m_activeTab].isDirty = false;
        removeTemp(m_sceneTabs[m_activeTab]);
    }
}

void ScenePanel::MarkSceneAsDirty()
{
    if (m_activeTab >= 0 && m_activeTab < (int)m_sceneTabs.size())
        m_sceneTabs[m_activeTab].isDirty = true;
}

std::vector<std::string> ScenePanel::GetOpenScenePaths() const
{
    std::vector<std::string> paths;
    for (const auto& tab : m_sceneTabs)
    {
        if (!tab.filePath.empty())
            paths.push_back(tab.filePath);
    }
    return paths;
}

bool ScenePanel::DrawGizmo(ImVec2 imgMin, ImVec2 imgSize)
{
    if (!m_ctxRef || !m_ctxRef->activeSceneRef || !m_ctxRef->HasSelection())
    {
        s_gizmoDragging = false;
        s_gizmoSnapshots.clear();
        return false;
    }

    ECS* ecs = Services::Fetch<ECS>();
    if (!ecs) return false;

    const float zoom = m_editorCamera.GetZoom();
    if (zoom <= 0.0f || !std::isfinite(zoom))
        return false;

    // Gather all selected entities with transforms, excluding descendants of selected transform parents
    std::unordered_set<EntityID> selectedTransformSet;
    for (EntityID id : m_ctxRef->selection)
    {
        if (ecs->EntityExists(id) &&
            ecs->HasComponent<Transform2D>(id) &&
            ecs->HasComponent<WorldTransform2D>(id))
        {
            selectedTransformSet.insert(id);
        }
    }

    std::vector<EntityID> roots;
    roots.reserve(selectedTransformSet.size());
    for (EntityID id : m_ctxRef->selection)
    {
        if (!selectedTransformSet.count(id))
            continue;
        if (!HasSelectedTransformAncestor(ecs, id, selectedTransformSet))
            roots.push_back(id);
    }

    if (roots.empty())
    {
        s_gizmoDragging = false;
        s_gizmoSnapshots.clear();
        return false;
    }

    const bool isMulti = (m_ctxRef->selection.size() > 1);

    // Compute combined bounds center for multi-selection
    Vector2 groupCenter = Vector2::ZERO;
    if (isMulti)
    {
        float minX =  std::numeric_limits<float>::infinity();
        float minY =  std::numeric_limits<float>::infinity();
        float maxX = -std::numeric_limits<float>::infinity();
        float maxY = -std::numeric_limits<float>::infinity();
        bool anyBounds = false;

        for (EntityID id : m_ctxRef->selection)
        {
            EntityOBB obb;
            if (!ComputeEntityBounds(ecs, id, 0, zoom, obb))
                continue;
            anyBounds = true;
            if (obb.isIconOnly)
            {
                minX = std::min(minX, obb.center.x);
                maxX = std::max(maxX, obb.center.x);
                minY = std::min(minY, obb.center.y);
                maxY = std::max(maxY, obb.center.y);
            }
            else if (obb.isCircle)
            {
                minX = std::min(minX, obb.center.x - obb.circleRadius);
                maxX = std::max(maxX, obb.center.x + obb.circleRadius);
                minY = std::min(minY, obb.center.y - obb.circleRadius);
                maxY = std::max(maxY, obb.center.y + obb.circleRadius);
            }
            else
            {
                for (int c = 0; c < 4; ++c)
                {
                    minX = std::min(minX, obb.corners[c].x);
                    maxX = std::max(maxX, obb.corners[c].x);
                    minY = std::min(minY, obb.corners[c].y);
                    maxY = std::max(maxY, obb.corners[c].y);
                }
            }
        }

        if (anyBounds)
            groupCenter = Vector2((minX + maxX) * 0.5f, (minY + maxY) * 0.5f);
        else if (const WorldTransform2D* wt = ecs->GetComponent<WorldTransform2D>(roots[0]))
            groupCenter = wt->position;
    }

    ImGuizmo::SetOrthographic(true);
    ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
    ImGuizmo::SetRect(imgMin.x, imgMin.y, imgSize.x, imgSize.y);

    const Vector2 camOffset = m_editorCamera.GetOffset();
    const float left = camOffset.x;
    const float right = camOffset.x + imgSize.x / zoom;
    const float top = camOffset.y;
    const float bottom = camOffset.y + imgSize.y / zoom;

    float proj[16] = {
        2.0f / (right - left),  0,                      0,  0,
        0,                      2.0f / (top - bottom),  0,  0,
        0,                      0,                     -1,  0,
        -(right + left) / (right - left), -(top + bottom) / (top - bottom), 0, 1
    };

    float view[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };

    float matrix[16];
    if (isMulti)
    {
        if (!s_gizmoDragging || !s_gizmoIsMulti)
        {
            float t[3] = { groupCenter.x, groupCenter.y, 0.0f };
            float r[3] = { 0.0f, 0.0f, 0.0f };
            float s[3] = { 1.0f, 1.0f, 1.0f };
            ImGuizmo::RecomposeMatrixFromComponents(t, r, s, s_gizmoGroupMatrix);
        }
        std::memcpy(matrix, s_gizmoGroupMatrix, sizeof(matrix));
    }
    else
    {
        const WorldTransform2D* world = ecs->GetComponent<WorldTransform2D>(roots[0]);
        float t[3] = { world->position.x, world->position.y, 0.0f };
        float r[3] = { 0.0f, 0.0f, world->rotation };
        float s[3] = { world->scale.x, world->scale.y, 1.0f };
        ImGuizmo::RecomposeMatrixFromComponents(t, r, s, matrix);
    }

    ImGuizmo::MODE effectiveMode = isMulti ? ImGuizmo::WORLD : m_gizmoMode;
    ImGuizmo::Manipulate(view, proj, m_gizmoOp, effectiveMode, matrix);

    const bool isUsing = ImGuizmo::IsUsing();
    const bool isOver = ImGuizmo::IsOver();

    if (isUsing && !s_gizmoDragging)
    {
        s_gizmoDragging = true;
        s_gizmoIsMulti = isMulti;
        s_gizmoScene = m_ctxRef->activeSceneRef;
        s_gizmoDragPivot = isMulti ? groupCenter : ecs->GetComponent<WorldTransform2D>(roots[0])->position;
        s_gizmoSnapshots.clear();
        s_gizmoSnapshots.reserve(roots.size());

        for (EntityID id : roots)
        {
            const Transform2D* lt = ecs->GetComponent<Transform2D>(id);
            const WorldTransform2D* wt = ecs->GetComponent<WorldTransform2D>(id);
            if (!lt || !wt) continue;

            EntityOBB obb;
            Vector2 center = wt->position;
            if (ComputeEntityBounds(ecs, id, 0, zoom, obb) && !obb.isIconOnly)
                center = obb.center;

            GizmoRootSnapshot snap;
            snap.id = id;
            snap.beforeLocal = *lt;
            snap.beforeWorld = *wt;
            snap.beforeCenter = center;
            snap.beforeHalfSize = Vector2(center.x - wt->position.x, center.y - wt->position.y);
            s_gizmoSnapshots.push_back(snap);
        }
    }
    else if (!isUsing && s_gizmoDragging)
    {
        s_gizmoDragging = false;
        if (s_gizmoScene == m_ctxRef->activeSceneRef && !s_gizmoSnapshots.empty())
        {
            std::vector<GizmoUndoEntry> entries;
            entries.reserve(s_gizmoSnapshots.size());
            bool anyMoved = false;

            for (const auto& snap : s_gizmoSnapshots)
            {
                if (!ecs->EntityExists(snap.id)) continue;
                const Transform2D* lt = ecs->GetComponent<Transform2D>(snap.id);
                const WorldTransform2D* wt = ecs->GetComponent<WorldTransform2D>(snap.id);
                if (!lt || !wt) continue;

                if (lt->position != snap.beforeLocal.position ||
                    lt->rotation != snap.beforeLocal.rotation ||
                    lt->scale != snap.beforeLocal.scale)
                {
                    anyMoved = true;
                }

                entries.push_back({ snap.id, { snap.beforeLocal, snap.beforeWorld }, { *lt, *wt } });
            }

            if (anyMoved && !entries.empty())
            {
                m_ctxRef->history.Execute(std::make_unique<LambdaCommand>(
                    [ecs, entries] { applyGizmoBatch(ecs, entries, true); },
                    [ecs, entries] { applyGizmoBatch(ecs, entries, false); }));
            }
        }
        s_gizmoSnapshots.clear();
    }

    if (isUsing && !s_gizmoSnapshots.empty())
    {
        if (isMulti)
        {
            std::memcpy(s_gizmoGroupMatrix, matrix, sizeof(s_gizmoGroupMatrix));

            const Vector2 P = s_gizmoDragPivot;

            if (m_gizmoOp == ImGuizmo::TRANSLATE)
            {
                const float dx = matrix[12] - P.x;
                const float dy = matrix[13] - P.y;
                for (const auto& snap : s_gizmoSnapshots)
                {
                    if (!ecs->EntityExists(snap.id)) continue;
                    WorldTransform2D nw = snap.beforeWorld;
                    nw.position.x = snap.beforeWorld.position.x + dx;
                    nw.position.y = snap.beforeWorld.position.y + dy;
                    WriteWorldToLocal(ecs, snap.id, nw);
                }
            }
            else if (m_gizmoOp == ImGuizmo::ROTATE)
            {
                const float deltaRad = std::atan2(matrix[1], matrix[0]);
                const float deltaDeg = deltaRad * kRadToDeg;
                const float c = std::cos(deltaRad);
                const float s = std::sin(deltaRad);

                for (const auto& snap : s_gizmoSnapshots)
                {
                    if (!ecs->EntityExists(snap.id)) continue;
                    const float rx = snap.beforeCenter.x - P.x;
                    const float ry = snap.beforeCenter.y - P.y;
                    const Vector2 newCenter(P.x + rx * c - ry * s, P.y + rx * s + ry * c);

                    WorldTransform2D nw = snap.beforeWorld;
                    nw.position.x = newCenter.x - snap.beforeHalfSize.x;
                    nw.position.y = newCenter.y - snap.beforeHalfSize.y;
                    nw.rotation = snap.beforeWorld.rotation + deltaDeg;
                    WriteWorldToLocal(ecs, snap.id, nw);
                }
            }
            else if (m_gizmoOp == ImGuizmo::SCALE)
            {
                float newT[3], newR[3], newS[3];
                ImGuizmo::DecomposeMatrixToComponents(matrix, newT, newR, newS);
                float sx = newS[0];
                float sy = newS[1];
                if (std::abs(sx) < 1e-4f) sx = (sx < 0.0f ? -1e-4f : 1e-4f);
                if (std::abs(sy) < 1e-4f) sy = (sy < 0.0f ? -1e-4f : 1e-4f);

                for (const auto& snap : s_gizmoSnapshots)
                {
                    if (!ecs->EntityExists(snap.id)) continue;
                    const Vector2 newCenter(
                        P.x + (snap.beforeCenter.x - P.x) * sx,
                        P.y + (snap.beforeCenter.y - P.y) * sy);
                    const Vector2 newHalf(snap.beforeHalfSize.x * sx, snap.beforeHalfSize.y * sy);

                    WorldTransform2D nw = snap.beforeWorld;
                    nw.position.x = newCenter.x - newHalf.x;
                    nw.position.y = newCenter.y - newHalf.y;
                    nw.scale.x = snap.beforeWorld.scale.x * sx;
                    nw.scale.y = snap.beforeWorld.scale.y * sy;
                    WriteWorldToLocal(ecs, snap.id, nw);
                }
            }
        }
        else
        {
            const EntityID id = s_gizmoSnapshots[0].id;
            float newT[3], newR[3], newS[3];
            ImGuizmo::DecomposeMatrixToComponents(matrix, newT, newR, newS);

            if (WorldTransform2D* world = ecs->GetComponent<WorldTransform2D>(id))
            {
                WorldTransform2D nw = *world;
                if (m_gizmoOp == ImGuizmo::TRANSLATE)
                {
                    nw.position.x = newT[0];
                    nw.position.y = newT[1];
                }
                else if (m_gizmoOp == ImGuizmo::ROTATE)
                {
                    nw.rotation = newR[2];
                }
                else if (m_gizmoOp == ImGuizmo::SCALE)
                {
                    nw.scale.x = newS[0];
                    nw.scale.y = newS[1];
                }
                WriteWorldToLocal(ecs, id, nw);
            }
        }

        if (auto ts = ecs->GetSystem<TransformSystem2D>())
            ts->Update();

        if (m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }

    return isUsing || isOver;
}

void ScenePanel::DrawRigidBodyDebug(ImVec2 imgMin, ImVec2 imgSize)
{
    if (!m_ctxRef->activeSceneRef || !m_ecsRef) return;

    const float zoom = m_editorCamera.GetZoom();
    if (zoom <= 0.0f || !std::isfinite(zoom)) return;

    const Vector2 offset = m_editorCamera.GetOffset();

    auto toScreen = [&](float wx, float wy)
        {
            return ImVec2(
                imgMin.x + (wx - offset.x) * zoom,
                imgMin.y + (wy - offset.y) * zoom
            );
        };

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(
        imgMin,
        ImVec2(imgMin.x + imgSize.x, imgMin.y + imgSize.y),
        true
    );

    // Dynamic = muted green, Static = neutral gray, Sensor = muted warm gray
    const ImU32 dynamicFill = IM_COL32(110, 180, 120, 50);
    const ImU32 dynamicLine = IM_COL32(120, 190, 130, 210);
    const ImU32 staticFill  = IM_COL32(160, 160, 155, 40);
    const ImU32 staticLine  = IM_COL32(185, 185, 180, 190);
    const ImU32 sensorFill  = IM_COL32(190, 180, 150, 40);
    const ImU32 sensorLine  = IM_COL32(210, 200, 170, 200);

    constexpr float DEG_TO_RAD = 3.14159265358979323846f / 180.0f;

    auto drawBody = [&](EntityID id)
    {
        const RigidBody2D* rb = m_ecsRef->GetComponent<RigidBody2D>(id);
        if (!rb || !rb->HasShape()) return;

        const Transform2D* transform = m_ecsRef->GetComponent<Transform2D>(id);
        if (!transform) return;

        ImU32 fill, line;
        if (rb->IsSensor()) { fill = sensorFill;  line = sensorLine; }
        else if (rb->IsStatic()) { fill = staticFill;  line = staticLine; }
        else { fill = dynamicFill; line = dynamicLine; }

        // Shape center
        const float cx = transform->position.x + rb->centerOffset.x * transform->scale.x;
        const float cy = transform->position.y + rb->centerOffset.y * transform->scale.y;

        // Rotation is in degrees
        const float rotRad = transform->rotation * DEG_TO_RAD;
        const float cosR = std::cos(rotRad);
        const float sinR = std::sin(rotRad);

        if (rb->GetShape() == Shape2D::CIRCLE)
        {
            const float r = rb->GetRadius()
                * std::max(std::abs(transform->scale.x), std::abs(transform->scale.y))
                * zoom;
            if (r <= 0.0f) return;

            const ImVec2 c = toScreen(cx, cy);
            dl->AddCircleFilled(c, r, fill, 0);
            dl->AddCircle(c, r, line, 0, 1.5f);

            // Radius marker so rotation is visible on a circle
            const ImVec2 edge(c.x + cosR * r, c.y + sinR * r);
            dl->AddLine(c, edge, line, 1.5f);
        }
        else if (rb->GetShape() == Shape2D::CAPSULE)
        {
            const float r = std::abs(rb->GetCapsuleRadius() * transform->scale.x);
            const float halfH = std::max(r, std::abs(rb->GetCapsuleHeight() * 0.5f * transform->scale.y));
            const float halfSeg = std::max(0.0f, halfH - r);
            if (r <= 0.0f) return;

            auto toWorldRot = [&](float lx, float ly)
            {
                return toScreen(cx + lx * cosR - ly * sinR,
                                cy + lx * sinR + ly * cosR);
            };

            constexpr int kArcSteps = 16;
            constexpr float kPi = 3.14159265358979323846f;
            ImVec2 pts[(kArcSteps + 1) * 2];
            int idx = 0;

            // Top semicircle: angle pi -> 2*pi (left -> top -> right) around (0, -halfSeg)
            for (int i = 0; i <= kArcSteps; ++i)
            {
                const float a = kPi + kPi * (static_cast<float>(i) / static_cast<float>(kArcSteps));
                pts[idx++] = toWorldRot(std::cos(a) * r, -halfSeg + std::sin(a) * r);
            }
            // Bottom semicircle: angle 0 -> pi (right -> bottom -> left) around (0, +halfSeg)
            for (int i = 0; i <= kArcSteps; ++i)
            {
                const float a = kPi * (static_cast<float>(i) / static_cast<float>(kArcSteps));
                pts[idx++] = toWorldRot(std::cos(a) * r, halfSeg + std::sin(a) * r);
            }

            dl->AddConvexPolyFilled(pts, idx, fill);
            dl->AddPolyline(pts, idx, line, ImDrawFlags_Closed, 1.5f);
        }
        else
        {
            const float hw = std::abs(rb->GetHalfWidth() * transform->scale.x);
            const float hh = std::abs(rb->GetHalfHeight() * transform->scale.y);
            if (hw <= 0.0f || hh <= 0.0f) return;

            auto corner = [&](float lx, float ly)
                {
                    return toScreen(cx + lx * cosR - ly * sinR,
                        cy + lx * sinR + ly * cosR);
                };

            const ImVec2 c0 = corner(-hw, -hh);
            const ImVec2 c1 = corner(hw, -hh);
            const ImVec2 c2 = corner(hw, hh);
            const ImVec2 c3 = corner(-hw, hh);

            dl->AddQuadFilled(c0, c1, c2, c3, fill);
            dl->AddQuad(c0, c1, c2, c3, line, 1.5f);
        }
    };

    for (const auto& entity : m_ctxRef->activeSceneRef->GetEntities())
    {
        const EntityID id = static_cast<EntityID>(entity.id);
        drawBody(id);

        if (Tilemap2D* tm = m_ecsRef->GetComponent<Tilemap2D>(id))
        {
            for (const auto& child : tm->GetChildEntities())
            {
                if (child.type == TilemapChildType2D::RectCollider)
                    drawBody(child.id);
            }
        }
    }

    dl->PopClipRect();
}

void ScenePanel::DrawViewOutlines(ImVec2 imgMin, ImVec2 imgSize)
{
    float gameWidth = 1280.0f;
    float gameHeight = 720.0f;
    if (ProjectSettings* ps = Services::Fetch<ProjectSettings>(); ps && ps->IsLoaded())
    {
        gameWidth = (float)std::max(1, ps->Window().width);
        gameHeight = (float)std::max(1, ps->Window().height);
    }

    // Editor camera
    const float   editorZoom = m_editorCamera.GetZoom();
    const Vector2 editorOffset = m_editorCamera.GetOffset();

    if (editorZoom <= 0.0f || !std::isfinite(editorZoom))
        return;

    auto toScreen = [&](float worldX, float worldY)
        {
            return ImVec2(
                imgMin.x + (worldX - editorOffset.x) * editorZoom,
                imgMin.y + (worldY - editorOffset.y) * editorZoom
            );
        };

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(
        imgMin,
        ImVec2(imgMin.x + imgSize.x, imgMin.y + imgSize.y),
        true
    );

    // Draw camera boundaries for the active scene camera (or any selected camera)
    if (m_ctxRef->activeSceneRef && m_ecsRef)
    {
        EntityID chosen = INVALID_ENTITY;
        EntityID firstAny = INVALID_ENTITY;
        for (const auto& entity : m_ctxRef->activeSceneRef->GetEntities())
        {
            const EntityID id = static_cast<EntityID>(entity.id);
            const Camera2D* cam = m_ecsRef->GetComponent<Camera2D>(id);
            if (!cam) continue;
            if (firstAny == INVALID_ENTITY) firstAny = id;
            if (cam->isMain) { chosen = id; break; }
        }
        if (chosen == INVALID_ENTITY) chosen = firstAny;

        if (chosen != INVALID_ENTITY)
        {
            if (const Camera2D* cam = m_ecsRef->GetComponent<Camera2D>(chosen))
            {
                const auto& b = cam->GetBoundaries();
                const float visLeft = editorOffset.x;
                const float visRight = editorOffset.x + imgSize.x / editorZoom;
                const float visTop = editorOffset.y;
                const float visBottom = editorOffset.y + imgSize.y / editorZoom;

                const float spanLeft = std::isfinite(b[0]) ? b[0] : visLeft;
                const float spanRight = std::isfinite(b[1]) ? b[1] : visRight;
                const float spanTop = std::isfinite(b[2]) ? b[2] : visTop;
                const float spanBottom = std::isfinite(b[3]) ? b[3] : visBottom;

                const ImU32 boundCol = IM_COL32(255, 175, 60, 210);
                if (std::isfinite(b[0]))
                    dl->AddLine(toScreen(b[0], spanTop), toScreen(b[0], spanBottom), boundCol, 2.0f);
                if (std::isfinite(b[1]))
                    dl->AddLine(toScreen(b[1], spanTop), toScreen(b[1], spanBottom), boundCol, 2.0f);
                if (std::isfinite(b[2]))
                    dl->AddLine(toScreen(spanLeft, b[2]), toScreen(spanRight, b[2]), boundCol, 2.0f);
                if (std::isfinite(b[3]))
                    dl->AddLine(toScreen(spanLeft, b[3]), toScreen(spanRight, b[3]), boundCol, 2.0f);
            }
        }
    }

    // The scene camera's view
    Vector2 camPos{};
    float   camZoom = 1.0f;
    const bool hasCamera = resolveSceneCamera(camPos, camZoom);

    if (hasCamera)
    {
        const float width = gameWidth / camZoom;
        const float height = gameHeight / camZoom;

        dl->AddRect(
            toScreen(camPos.x, camPos.y),
            toScreen(camPos.x + width, camPos.y + height),
            IM_COL32(200, 196, 188, 200),
            0.0f, 0, 2.0f
        );
    }
    else
    {
        // No camera in the scene
        dl->AddRect(
            toScreen(0.0f, 0.0f),
            toScreen(gameWidth, gameHeight),
            IM_COL32(200, 196, 188, 160),
            0.0f, 0, 2.0f
        );
    }

    dl->PopClipRect();
}