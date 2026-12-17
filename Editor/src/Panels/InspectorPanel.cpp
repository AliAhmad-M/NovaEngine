#define _CRT_SECURE_NO_WARNINGS
#include <Editor/Panels/InspectorPanel.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <Core/ECS/ECS.h>
#include <Core/Behavior/BehaviorRegistry.h>
#include <Core/Services.h>
#include <Graphics/Texture.h>
#include <Editor/Inspector/EditorFields.h>
#include <Editor/FilePicker.h>
#include <Editor/AssetPath.h>
#include <Editor/Panels/ScenePanel.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <cstring>
#include <cmath>
#include <array>
#include <sstream>
#include <fstream>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <functional>

using namespace Nova::Editor;

using namespace Nova;

static bool s_changed = false;
static EntityID s_entity{};
static Scene* s_scene = nullptr;
static std::function<void()> s_before;

InspectorPanel::InspectorPanel(Context* ctx) : m_ctxRef(ctx)
{
    m_ecsRef = Services::Fetch<ECS>();
    m_contentLoaderRef = Services::Fetch<ContentLoader>();

    m_iconTransform  = m_contentLoaderRef->LoadTexture("assets/icons/move.png");
    m_iconSprite     = m_contentLoaderRef->LoadTexture("assets/icons/image.png");
    m_iconCamera     = m_contentLoaderRef->LoadTexture("assets/icons/icon_camera.png");
    m_iconRigidbody  = m_contentLoaderRef->LoadTexture("assets/icons/atom.png");
    m_iconTilemap    = m_contentLoaderRef->LoadTexture("assets/icons/grid.png");
    m_iconScript     = m_contentLoaderRef->LoadTexture("assets/icons/script.png");
}

static void PropLabel(const char* label)
{
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextDim());
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    ImGui::TableSetColumnIndex(1);
}

static void FieldReadOnly(const char* label, const char* value)
{
    ImGui::PushID(label);
    PropLabel(label);
    ImGui::TextDisabled("%s", value);
    ImGui::PopID();
}

bool InspectorPanel::beginComponentHeader(const char* name, ComponentMenuState& menu, ImTextureID icon)
{
    ImGui::PushID(name);

    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_DefaultOpen |
        ImGuiTreeNodeFlags_Framed |
        ImGuiTreeNodeFlags_SpanAvailWidth |
        ImGuiTreeNodeFlags_AllowOverlap |
        ImGuiTreeNodeFlags_FramePadding;

    // Draw the arrow/frame only
    ImGui::PushStyleColor(ImGuiCol_Header, Theme::Raised());
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, Theme::RaisedHover());
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, Theme::RaisedHover());
    bool open = ImGui::TreeNodeEx("##header", flags);
    ImGui::PopStyleColor(3);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        ImGui::OpenPopup("##ComponentCtx");

    float lineHeight = ImGui::GetFrameHeight();
    float textHeight = ImGui::GetTextLineHeight();

    // Icon comes after the arrow
    ImGui::SameLine();
    if (icon)
    {
        float iconSize = 16.0f;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (lineHeight - iconSize) * 0.5f);
        ImGui::Image(icon, ImVec2(iconSize, iconSize), ImVec2(0, 0), ImVec2(1, 1));
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - (lineHeight - iconSize) * 0.5f);
    }

    // Label after the icon
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (lineHeight - textHeight) * 0.5f);
    ImGui::TextUnformatted(name);

    // Button with 3 dots
    float btnW = ImGui::GetFrameHeight() - 2.0f;
    float rightEdge = ImGui::GetWindowContentRegionMax().x;
    ImGui::SameLine(rightEdge - btnW);

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.15f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.25f));
    if (ImGui::Button("...##opts", ImVec2(btnW, btnW)))
        ImGui::OpenPopup("##ComponentCtx");
    ImGui::PopStyleColor(3);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        ImGui::OpenPopup("##ComponentCtx");

    if (ImGui::BeginPopup("##ComponentCtx"))
    {
        ImGui::TextDisabled("%s", name);
        ImGui::Separator();
        if (ImGui::MenuItem("Reset"))
            menu.resetRequested = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Move Up", nullptr, false, menu.canMoveUp))
            menu.moveUpRequested = true;
        if (ImGui::MenuItem("Move Down", nullptr, false, menu.canMoveDown))
            menu.moveDownRequested = true;
        ImGui::Separator();
        if (menu.canRemove && ImGui::MenuItem("Remove Component"))
            menu.removeRequested = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Copy Component"))
            menu.copyRequested = true;
        if (ImGui::MenuItem("Paste Component Values", nullptr, false, menu.canPaste))
            menu.pasteRequested = true;
        ImGui::EndPopup();
    }

    if (!open)
        ImGui::PopID();

    return open;
}

static void EndComponent()
{
    ImGui::TreePop();
    ImGui::PopID();
    ImGui::Spacing();
}

static void BeginPropertyTable()
{
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6, 4));
    ImGui::BeginTable("##props", 2, ImGuiTableFlags_SizingStretchProp);
    ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, 110.0f);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
}

static void EndPropertyTable()
{
    ImGui::EndTable();
    ImGui::PopStyleVar();
}

static void NextRow() { ImGui::TableNextRow(); }

template<typename T, typename MenuState>
static void drawComponent(
    const char* label,
    T& component,
    ImTextureID icon,
    MenuState& menu,
    bool (*beginHeader)(const char*, MenuState&, ImTextureID),
    EditorFields::PickerFn picker = nullptr)
{
    if (beginHeader(label, menu, icon))
    {
        BeginPropertyTable();
        EditorFields visitor;
        visitor.requestPicker = picker;
        component.ReflectFields(visitor);
        EndPropertyTable();
        EndComponent();
    }
}

bool InspectorPanel::hasComponent(EntityID entity, ComponentKind kind) const
{
    switch (kind)
    {
    case ComponentKind::Transform2D:    return m_ecsRef->HasComponent<Transform2D>(entity);
    case ComponentKind::Camera2D:       return m_ecsRef->HasComponent<Camera2D>(entity);
    case ComponentKind::Sprite2D:       return m_ecsRef->HasComponent<Sprite2D>(entity);
    case ComponentKind::RigidBody2D:    return m_ecsRef->HasComponent<RigidBody2D>(entity);
    case ComponentKind::Tilemap2D:      return m_ecsRef->HasComponent<Tilemap2D>(entity);
    case ComponentKind::BehaviorScript: return m_ecsRef->HasComponent<BehaviorScript>(entity);
    }
    return false;
}

std::vector<InspectorPanel::ComponentKind>& InspectorPanel::getComponentOrder(const Scene* scene, EntityID entity)
{
    auto& order = m_componentOrder[scene][entity];

    // Remove components no longer present on the entity
    order.erase(std::remove_if(order.begin(), order.end(),
        [this, entity](ComponentKind k) { return !hasComponent(entity, k); }),
        order.end());

    // Append any present components not yet tracked in default order
    static constexpr ComponentKind kDefaultOrder[] = {
        ComponentKind::Transform2D,
        ComponentKind::Camera2D,
        ComponentKind::Sprite2D,
        ComponentKind::RigidBody2D,
        ComponentKind::Tilemap2D,
        ComponentKind::BehaviorScript
    };

    for (ComponentKind k : kDefaultOrder)
    {
        if (hasComponent(entity, k) &&
            std::find(order.begin(), order.end(), k) == order.end())
        {
            order.push_back(k);
        }
    }

    return order;
}

void InspectorPanel::Draw()
{
    ImGui::Begin(NOVA_WIN_INSPECTOR);

    if (m_ctxRef->selectedEntity == -1 || !m_ctxRef->activeSceneRef)
    {
        // Centered empty state
        const char* msg = ICON_FA_ARROW_POINTER "  Select an entity to inspect";
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 textSize = ImGui::CalcTextSize(msg);
        const ImVec2 cursor = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(cursor.x + std::max(0.0f, (avail.x - textSize.x) * 0.5f),
            cursor.y + avail.y * 0.4f));
        ImGui::TextDisabled("%s", msg);
        ImGui::End();
        return;
    }

    ProjectManager* pm = Services::Fetch<ProjectManager>();
    const std::filesystem::path projectRoot = (pm && pm->HasProject()) ? pm->Current().root : std::filesystem::path();

    EntityID entity = static_cast<EntityID>(m_ctxRef->selectedEntity);

    if (entity != s_entity || m_ctxRef->activeSceneRef != s_scene)
    {
        s_entity = entity;
        s_scene = m_ctxRef->activeSceneRef;
        s_changed = false;
        s_before = m_ecsRef->SnapshotComponents(entity);
    }
    else if (!s_changed && !ImGui::IsAnyItemActive())
        s_before = m_ecsRef->SnapshotComponents(entity);

    std::string entityName = "Entity";
    if (m_ctxRef->activeSceneRef)
    {
        for (auto& e : m_ctxRef->activeSceneRef->GetEntities())
        {
            if (e.id == entity)
            {
                entityName = e.name;
                break;
            }
        }
    }

    char nameBuf[128];
    std::strncpy(nameBuf, entityName.c_str(), sizeof(nameBuf) - 1);
    nameBuf[sizeof(nameBuf) - 1] = '\0';

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6, 4));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 70.0f);
    ImGui::InputText("##entityName", nameBuf, sizeof(nameBuf));
    if (ImGui::IsItemDeactivatedAfterEdit() && entityName != nameBuf)
    {
        Scene* scene = m_ctxRef->activeSceneRef;
        std::string oldName = entityName, newName = nameBuf;
        auto setName = [scene, entity](const std::string& n)
            { if (auto* e = scene->FindEntity(entity)) e->name = n; };
        m_ctxRef->history.Execute(std::make_unique<LambdaCommand>(
            [setName, newName] { setName(newName); },
            [setName, oldName] { setName(oldName); }));
        if (m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("ID: %u", (unsigned int)entity);
    ImGui::PopStyleVar();

    ImGui::Separator();
    ImGui::Spacing();

    ImGuiContext& g = *ImGui::GetCurrentContext();
    const bool editedBefore = g.ActiveIdHasBeenEditedThisFrame;

    // Draw each component section in the entity's inspector order
    auto& componentOrder = getComponentOrder(m_ctxRef->activeSceneRef, entity);
    int moveIndex = -1;
    int moveDelta = 0;

    for (size_t i = 0; i < componentOrder.size(); ++i)
    {
        ComponentKind kind = componentOrder[i];
        ComponentMenuState menu;
        menu.canMoveUp = (i > 0);
        menu.canMoveDown = (i + 1 < componentOrder.size());

        switch (kind)
        {
        case ComponentKind::Transform2D:
            if (Transform2D* t = m_ecsRef->GetComponent<Transform2D>(entity))
            {
                menu.canPaste = std::holds_alternative<Transform2D>(m_clipboard);
                ImTextureID iconHandle = m_iconTransform ? (ImTextureID)(intptr_t)m_iconTransform->GetHandle() : 0;
                drawComponent("Transform2D", *t, iconHandle, menu, &InspectorPanel::beginComponentHeader);

                if (menu.copyRequested)
                    m_clipboard = *t;
                if (menu.resetRequested)
                {
                    *t = Transform2D();
                    s_changed = true;
                }
                if (menu.pasteRequested && menu.canPaste)
                {
                    *t = std::get<Transform2D>(m_clipboard);
                    s_changed = true;
                }
                if (menu.removeRequested)
                {
                    m_ecsRef->RemoveComponent<Transform2D>(entity);
                    if (m_ecsRef->HasComponent<WorldTransform2D>(entity))
                        m_ecsRef->RemoveComponent<WorldTransform2D>(entity);
                    s_changed = true;
                }
            }
            break;

        case ComponentKind::Camera2D:
            if (Camera2D* c = m_ecsRef->GetComponent<Camera2D>(entity))
            {
                menu.canPaste = std::holds_alternative<Camera2D>(m_clipboard);
                ImTextureID iconHandle = m_iconCamera ? (ImTextureID)(intptr_t)m_iconCamera->GetHandle() : 0;
                drawComponent("Camera2D", *c, iconHandle, menu, &InspectorPanel::beginComponentHeader);

                if (menu.copyRequested)
                    m_clipboard = *c;
                if (menu.resetRequested)
                {
                    int w = 1280, h = 720;
                    c->GetViewPortSize(w, h);
                    *c = Camera2D();
                    c->SetViewportSize(w, h);
                    s_changed = true;
                }
                if (menu.pasteRequested && menu.canPaste)
                {
                    int w = 1280, h = 720;
                    c->GetViewPortSize(w, h);
                    *c = std::get<Camera2D>(m_clipboard);
                    c->SetViewportSize(w, h);
                    s_changed = true;
                }
                if (menu.removeRequested)
                {
                    m_ecsRef->RemoveComponent<Camera2D>(entity);
                    s_changed = true;
                }
            }
            break;

        case ComponentKind::Sprite2D:
            if (Sprite2D* s = m_ecsRef->GetComponent<Sprite2D>(entity))
            {
                menu.canPaste = std::holds_alternative<Sprite2D>(m_clipboard);
                ImTextureID iconHandle = m_iconSprite ? (ImTextureID)(intptr_t)m_iconSprite->GetHandle() : 0;

                std::string before = s->texture
                    ? ToProjectRelative(m_contentLoaderRef->GetTexturePath(s->texture), projectRoot) : "";
                s->texturePath = before;

                auto picker = [this, entity, projectRoot](const char*, const char*,
                    std::function<void(const std::string&)>)
                    {
                        std::string assetsDir = projectRoot.empty() ? "" : (projectRoot / "assets").string();
                        std::string picked = OpenNativeFileDialog("Select Texture", "Image Files (*.png;*.jpg;*.jpeg;*.bmp;*.tga)", "*.png;*.jpg;*.jpeg;*.bmp;*.tga", assetsDir);
                        if (picked.empty()) return;

                        Sprite2D* sp = m_ecsRef->GetComponent<Sprite2D>(entity);
                        if (!sp) return;
                        if (Texture* loaded = m_contentLoaderRef->LoadTexture(picked))
                        {
                            sp->texture = loaded;
                            s_changed = true;
                            sp->texturePath = ToProjectRelative(picked, projectRoot);
                            if (m_ctxRef->scenePanelRef) m_ctxRef->scenePanelRef->MarkSceneAsDirty();
                        }
                    };

                drawComponent("Sprite2D", *s, iconHandle, menu, &InspectorPanel::beginComponentHeader, picker);

                s = m_ecsRef->GetComponent<Sprite2D>(entity);
                if (s)
                {
                    if (menu.copyRequested)
                        m_clipboard = *s;
                    if (menu.resetRequested)
                    {
                        *s = Sprite2D();
                        before.clear();
                        s_changed = true;
                    }
                    if (menu.pasteRequested && menu.canPaste)
                    {
                        *s = std::get<Sprite2D>(m_clipboard);
                        if (!s->texturePath.empty())
                        {
                            if (Texture* loaded = m_contentLoaderRef->LoadTexture(
                                    ResolveProjectPath(s->texturePath, projectRoot).string()))
                                s->texture = loaded;
                        }
                        before = s->texturePath;
                        s_changed = true;
                    }
                }

                if (menu.removeRequested)
                {
                    m_ecsRef->RemoveComponent<Sprite2D>(entity);
                    s = nullptr;
                    s_changed = true;
                }

                if (s)
                {
                    if (s->texturePath != before)
                    {
                        if (s->texturePath.empty())
                        {
                            s->texture = nullptr;
                        }
                        else
                        {
                            Texture* loaded = m_contentLoaderRef->LoadTexture(
                                ResolveProjectPath(s->texturePath, projectRoot).string());
                            if (loaded) s->texture = loaded;
                            else        s->texturePath = before;
                        }
                    }
                    s->hframes = std::max(s->hframes, 1);
                    s->vframes = std::max(s->vframes, 1);
                    s->frame = std::clamp(s->frame, 0, s->hframes * s->vframes - 1);
                }
            }
            break;

        case ComponentKind::RigidBody2D:
            if (RigidBody2D* rb = m_ecsRef->GetComponent<RigidBody2D>(entity))
            {
                menu.canPaste = std::holds_alternative<RigidBody2DClipboard>(m_clipboard);
                ImTextureID iconHandle = m_iconRigidbody ? (ImTextureID)(intptr_t)m_iconRigidbody->GetHandle() : 0;
                drawComponent("RigidBody2D", *rb, iconHandle, menu, &InspectorPanel::beginComponentHeader);

                if (menu.copyRequested)
                {
                    RigidBody2DClipboard clip;
                    clip.centerOffset = rb->centerOffset;
                    clip.shape = rb->GetShape();
                    clip.radius = rb->GetRadius();
                    clip.fullWidth = rb->GetFullWidth();
                    clip.fullHeight = rb->GetFullHeight();
                    clip.bodyType = rb->GetBodyType();
                    clip.isSensor = rb->IsSensor();
                    clip.applyGravity = rb->ApplyGravity();
                    clip.density = rb->GetDensity();
                    clip.restitution = rb->GetRestitution();
                    clip.friction = rb->GetFriction();
                    clip.lockRotation = rb->LockRotation();
                    clip.linearDamping = rb->GetLinearDamping();
                    clip.angularDamping = rb->GetAngularDamping();
                    clip.collisionLayer = rb->GetCollisionLayerRaw();
                    clip.collisionMask = rb->GetCollisionMaskRaw();
                    m_clipboard = clip;
                }
                if (menu.resetRequested)
                {
                    rb->centerOffset = Vector2::ZERO;
                    if (rb->GetShape() == Shape2D::CIRCLE)
                        rb->SetRadius(PHYSICS_PPM);
                    else
                        rb->SetDimensions(PHYSICS_PPM, PHYSICS_PPM);
                    rb->SetBodyType(RigidBodyType2D::Dynamic);
                    rb->SetSensor(false);
                    rb->SetApplyGravity(true);
                    rb->SetDensity(1.0f);
                    rb->SetRestitution(0.2f);
                    rb->SetFriction(0.5f);
                    rb->SetLockRotation(false);
                    rb->SetLinearDamping(0.0f);
                    rb->SetAngularDamping(0.0f);
                    rb->SetCollisionLayerRaw(1);
                    rb->SetCollisionMaskRaw(1);
                    s_changed = true;
                }
                if (menu.pasteRequested && menu.canPaste)
                {
                    const auto& clip = std::get<RigidBody2DClipboard>(m_clipboard);
                    if (rb->GetShape() != clip.shape)
                    {
                        RigidBody2D fresh = (clip.shape == Shape2D::CIRCLE)
                            ? RigidBody2D(clip.centerOffset, clip.radius, clip.bodyType, clip.isSensor,
                                clip.density, clip.restitution, clip.friction, clip.lockRotation,
                                clip.linearDamping, clip.angularDamping)
                            : RigidBody2D(clip.centerOffset, clip.fullWidth, clip.fullHeight, clip.bodyType, clip.isSensor,
                                clip.density, clip.restitution, clip.friction, clip.lockRotation,
                                clip.linearDamping, clip.angularDamping);
                        fresh.SetApplyGravity(clip.applyGravity);
                        fresh.SetCollisionLayerRaw(clip.collisionLayer);
                        fresh.SetCollisionMaskRaw(clip.collisionMask);
                        m_ecsRef->RemoveComponent<RigidBody2D>(entity);
                        m_ecsRef->AddComponent<RigidBody2D>(entity, std::move(fresh));
                    }
                    else
                    {
                        rb->centerOffset = clip.centerOffset;
                        if (clip.shape == Shape2D::CIRCLE)
                            rb->SetRadius(clip.radius);
                        else
                            rb->SetDimensions(clip.fullWidth, clip.fullHeight);
                        rb->SetBodyType(clip.bodyType);
                        rb->SetSensor(clip.isSensor);
                        rb->SetApplyGravity(clip.applyGravity);
                        rb->SetDensity(clip.density);
                        rb->SetRestitution(clip.restitution);
                        rb->SetFriction(clip.friction);
                        rb->SetLockRotation(clip.lockRotation);
                        rb->SetLinearDamping(clip.linearDamping);
                        rb->SetAngularDamping(clip.angularDamping);
                        rb->SetCollisionLayerRaw(clip.collisionLayer);
                        rb->SetCollisionMaskRaw(clip.collisionMask);
                    }
                    s_changed = true;
                }
                if (menu.removeRequested)
                {
                    m_ecsRef->RemoveComponent<RigidBody2D>(entity);
                    s_changed = true;
                }
            }
            break;

        case ComponentKind::Tilemap2D:
            if (Tilemap2D* tm = m_ecsRef->GetComponent<Tilemap2D>(entity))
            {
                menu.canPaste = std::holds_alternative<Tilemap2DClipboard>(m_clipboard);
                ImTextureID iconHandle = m_iconTilemap ? (ImTextureID)(intptr_t)m_iconTilemap->GetHandle() : 0;

                // Open file picker (next frame) and mark dirty (this frame) when adding path
                auto picker = [this, entity, tm, projectRoot](
                    const char*, const char* ext,
                    std::function<void(const std::string&)> cb)
                    {
                        std::string assetsDir = projectRoot.empty()
                            ? ""
                            : (projectRoot / "assets").string();

                        const char* title = "Select File";
                        const char* filterName = "All Files (*.*)";
                        const char* filter = "*.*";

                        if (ext && std::strcmp(ext, ".json") == 0)
                        {
                            title = "Select Tilemap";
                            filterName = "JSON Files (*.json)";
                            filter = "*.json";
                        }
                        else if (ext && std::strcmp(ext, ".png") == 0)
                        {
                            title = "Select Tileset Texture";
                            filterName = "Image Files (*.png;*.jpg;*.jpeg;*.bmp;*.tga)";
                            filter = "*.png;*.jpg;*.jpeg;*.bmp;*.tga";
                        }

                        std::string picked = OpenNativeFileDialog(
                            title, filterName, filter, assetsDir);

                        if (picked.empty())
                            return;

                        Tilemap2D* cur = m_ecsRef->GetComponent<Tilemap2D>(entity);
                        if (cur != tm)
                            return;

                        cb(picked);
                        s_changed = true;

                        if (m_ctxRef->scenePanelRef)
                            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
                    };

                drawComponent("Tilemap2D", *tm, iconHandle, menu, &InspectorPanel::beginComponentHeader, picker);

                // Fetch component again
                tm = m_ecsRef->GetComponent<Tilemap2D>(entity);

                if (tm && tm->ConsumePickNewTilesetRequest())
                {
                    std::string assetsDir = projectRoot.empty()
                        ? ""
                        : (projectRoot / "assets").string();

                    std::string picked = OpenNativeFileDialog(
                        "Select Tileset Texture",
                        "Image Files (*.png;*.jpg;*.jpeg;*.bmp;*.tga)",
                        "*.png;*.jpg;*.jpeg;*.bmp;*.tga",
                        assetsDir);

                    if (!picked.empty())
                    {
                        tm->AddTilesetSourceRecord(picked, tm->pendingFirstgid);
                        tm->pendingTexturePath.clear();
                        tm->pendingFirstgid = -1;
                        tm->MarkRebuildNeeded();
                        s_changed = true;

                        if (m_ctxRef->scenePanelRef)
                            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
                    }
                }

                if (menu.copyRequested && tm)
                {
                    Tilemap2DClipboard clip;
                    clip.sourceMapPath = tm->GetSourceMapPath();
                    clip.tilesetSources = tm->GetTilesetSources();
                    clip.tileW = tm->GetTileWidth();
                    clip.tileH = tm->GetTileHeight();
                    clip.collisionLayer = tm->collisionLayer;
                    clip.collisionGids = tm->collisionGids;
                    clip.pendingTexturePath = tm->pendingTexturePath;
                    clip.pendingFirstgid = tm->pendingFirstgid;
                    m_clipboard = std::move(clip);
                }

                if (menu.resetRequested)
                {
                    m_ecsRef->RemoveComponent<Tilemap2D>(entity);
                    m_ecsRef->AddComponent<Tilemap2D>(entity, Tilemap2D());
                    tm = m_ecsRef->GetComponent<Tilemap2D>(entity);
                    s_changed = true;
                }

                if (menu.pasteRequested && menu.canPaste)
                {
                    const auto& clip = std::get<Tilemap2DClipboard>(m_clipboard);
                    Tilemap2D fresh(clip.tileW, clip.tileH);
                    fresh.SetSourceMapPath(clip.sourceMapPath);
                    for (const auto& src : clip.tilesetSources)
                        fresh.AddTilesetSourceRecord(src.texturePath, src.firstgid);
                    fresh.collisionLayer = clip.collisionLayer;
                    fresh.collisionGids = clip.collisionGids;
                    fresh.pendingTexturePath = clip.pendingTexturePath;
                    fresh.pendingFirstgid = clip.pendingFirstgid;
                    if (!clip.tilesetSources.empty() && !clip.sourceMapPath.empty())
                        fresh.MarkRebuildNeeded();

                    m_ecsRef->RemoveComponent<Tilemap2D>(entity);
                    m_ecsRef->AddComponent<Tilemap2D>(entity, std::move(fresh));
                    tm = m_ecsRef->GetComponent<Tilemap2D>(entity);
                    s_changed = true;
                }

                if (menu.removeRequested)
                {
                    m_ecsRef->RemoveComponent<Tilemap2D>(entity);
                    tm = nullptr;
                    s_changed = true;
                }

                // Rebuild it if needed.
                // IMPORTANT: do NOT bake/render tile layers here (inspector draw) — it breaks the scene FBO/renderer state.
                // Recreate the component and let TilemapSystem2D::OnEntityAdded rebuild children.
                if (tm && tm->NeedsRebuild() && !ImGui::IsAnyItemActive())
                {
                    tm->ClearRebuildFlag();
                    s_changed = true;
                    if (m_ctxRef->scenePanelRef)
                        m_ctxRef->scenePanelRef->MarkSceneAsDirty();

                    // Copy settings needed to rebuild
                    const std::string mapPath = tm->GetSourceMapPath();
                    const std::vector<TilesetSource2D> tilesets = tm->GetTilesetSources();
                    const int tileW = tm->GetTileWidth();
                    const int tileH = tm->GetTileHeight();
                    const int collisionLayer = tm->collisionLayer;
                    const std::string collisionGids = tm->collisionGids;
                    const std::string pendingTex = tm->pendingTexturePath;
                    const int pendingGid = tm->pendingFirstgid;

                    Tilemap2D fresh(tileW, tileH);
                    fresh.SetSourceMapPath(mapPath);
                    fresh.collisionLayer = collisionLayer;
                    fresh.collisionGids = collisionGids;
                    fresh.pendingTexturePath = pendingTex;
                    fresh.pendingFirstgid = pendingGid;

                    if (!tilesets.empty() && !mapPath.empty())
                    {
                        bool tilesetsOk = true;
                        for (const auto& src : tilesets)
                        {
                            const std::string resolvedTex = ResolveProjectPath(src.texturePath, projectRoot).string();
                            const Texture* tex = m_contentLoaderRef->LoadTexture(resolvedTex);
                            if (!tex)
                            {
                                Debug::LogError("[Tilemap] Failed to load tileset: %s", src.texturePath.c_str());
                                tilesetsOk = false;
                                break;
                            }
                            fresh.AddTileset(tex, src.texturePath, src.firstgid);
                        }

                        if (tilesetsOk)
                        {
                            const std::string resolvedMap = ResolveProjectPath(mapPath, projectRoot).string();
                            if (const Json* mapJson = m_contentLoaderRef->LoadJson(resolvedMap, true))
                                fresh.LoadTilemap(*mapJson, mapPath);
                            fresh.SetSourceMapPath(mapPath);

                            if (!collisionGids.empty())
                            {
                                std::vector<int> tileIds;
                                std::istringstream ss(collisionGids);
                                std::string token;
                                while (std::getline(ss, token, ','))
                                {
                                    try { tileIds.push_back(std::stoi(token)); }
                                    catch (...) {}
                                }
                                if (!tileIds.empty())
                                    fresh.GenerateCollisionData(collisionLayer, tileIds);
                            }

                            m_ecsRef->RemoveComponent<Tilemap2D>(entity);
                            m_ecsRef->AddComponent<Tilemap2D>(entity, std::move(fresh));
                        }
                    }
                    else
                    {
                        for (const auto& src : tilesets)
                            fresh.AddTilesetSourceRecord(src.texturePath, src.firstgid);

                        m_ecsRef->RemoveComponent<Tilemap2D>(entity);
                        m_ecsRef->AddComponent<Tilemap2D>(entity, std::move(fresh));
                    }
                }
            }
            break;

        case ComponentKind::BehaviorScript:
            if (BehaviorScript* bs = m_ecsRef->GetComponent<BehaviorScript>(entity))
            {
                menu.canPaste = std::holds_alternative<BehaviorScriptClipboard>(m_clipboard);
                drawBehaviorScript(*bs, menu);
            }
            break;
        }

        if (menu.moveUpRequested && i > 0)
        {
            moveIndex = static_cast<int>(i);
            moveDelta = -1;
        }
        else if (menu.moveDownRequested && i + 1 < componentOrder.size())
        {
            moveIndex = static_cast<int>(i);
            moveDelta = 1;
        }
    }

    if (moveIndex >= 0)
    {
        int target = moveIndex + moveDelta;
        if (target >= 0 && target < static_cast<int>(componentOrder.size()))
            std::swap(componentOrder[moveIndex], componentOrder[target]);
    }

    ImGui::Spacing();
    drawAddComponentMenu();

    ImGuiWindow* inspectorWin = ImGui::GetCurrentWindow();
    if (ImGui::BeginDragDropTargetCustom(inspectorWin->Rect(), ImGui::GetID("##InspectorDrop")))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kAssetPayload))
        {
            s_changed = true;
            std::filesystem::path dropped(static_cast<const char*>(payload->Data));
            std::string ext = dropped.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga")
            {
                if (!m_ecsRef->HasComponent<Sprite2D>(entity))
                    m_ecsRef->AddComponent<Sprite2D>(entity, Sprite2D());

                if (Texture* tex = m_contentLoaderRef->LoadTexture(dropped.string()))
                {
                    Sprite2D* sp = m_ecsRef->GetComponent<Sprite2D>(entity);
                    sp->texture = tex;
                    sp->texturePath = ToProjectRelative(dropped, projectRoot);
                }
            }
            else if (ext == ".hpp")
            {
                if (!m_ecsRef->HasComponent<BehaviorScript>(entity))
                    m_ecsRef->AddComponent<BehaviorScript>(entity, BehaviorScript());

                BehaviorScript* bs = m_ecsRef->GetComponent<BehaviorScript>(entity);
                std::filesystem::path noExt = dropped;
                noExt.replace_extension();
                bs->scriptPath = ToProjectRelative(noExt, projectRoot);
                bs->behaviorName = dropped.stem().string();
                if (m_ctxRef->scenePanelRef)
                    m_ctxRef->scenePanelRef->RequestScriptBuild();
            }
            else
            {
                Debug::LogWarn("[Inspector] No component accepts '%s' files", ext.c_str());
            }

            if (m_ctxRef->scenePanelRef)
                m_ctxRef->scenePanelRef->MarkSceneAsDirty();
        }
        ImGui::EndDragDropTarget();
    }

    if (m_pendingPicker.has_value())
    {
        ImGui::OpenPopup(m_pendingPicker->popupId);
        m_pickerOpen = true;
    }

    if (m_pickerOpen && m_pendingPicker.has_value())
    {
        auto& req = *m_pendingPicker;
        ProjectManager* pm = Services::Fetch<ProjectManager>();
        std::string path = req.initialPath;
        if (path.empty() && pm && pm->HasProject())
        {
            if (req.filterExt == nullptr || req.filterExt[0] == '\0')
                path = pm->Current().scripts.string();
            else
                path = pm->Current().root.string();
        }
        if (!DrawFilePicker(req.popupId, path, req.filterExt, req.onConfirm))
        {
            s_changed = true;
            m_pendingPicker.reset();
            m_pickerOpen = false;
        }
    }

    // If components have been modified, mark scene as dirty
    if (!editedBefore && g.ActiveIdHasBeenEditedThisFrame)
    {
        s_changed = true;
        if (m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }

    if (s_changed && !ImGui::IsAnyItemActive() && s_before)
    {
        auto before = s_before;
        auto after = m_ecsRef->SnapshotComponents(entity);
        m_ctxRef->history.Execute(std::make_unique<LambdaCommand>(after, before));
        s_before = after;
        s_changed = false;
        if (m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }

    ImGui::End();
}

void InspectorPanel::drawAddComponentMenu()
{
    EntityID entity = static_cast<EntityID>(m_ctxRef->selectedEntity);

    if (ImGui::Button(ICON_FA_PLUS "  Add Component", ImVec2(-1.0f, 28.0f)))
        ImGui::OpenPopup("AddComponentPopup");

    if (ImGui::BeginPopup("AddComponentPopup"))
    {
        ImGui::TextDisabled("Components");
        ImGui::Separator();

        if (!m_ecsRef->HasComponent<Transform2D>(entity) && ImGui::MenuItem("Transform2D"))
        {
            m_ecsRef->AddComponent<Transform2D>(entity, Transform2D());
            if (!m_ecsRef->HasComponent<WorldTransform2D>(entity))
                m_ecsRef->AddComponent<WorldTransform2D>(entity, WorldTransform2D{});
        }

        if (!m_ecsRef->HasComponent<Camera2D>(entity) && ImGui::MenuItem("Camera2D"))
            m_ecsRef->AddComponent<Camera2D>(entity, Camera2D());

        if (!m_ecsRef->HasComponent<Sprite2D>(entity) && ImGui::MenuItem("Sprite2D"))
            m_ecsRef->AddComponent<Sprite2D>(entity, Sprite2D());

        if (!m_ecsRef->HasComponent<RigidBody2D>(entity) && ImGui::MenuItem("RigidBody2D (Circle)"))
            m_ecsRef->AddComponent<RigidBody2D>(entity, RigidBody2D(Vector2::ZERO, PHYSICS_PPM));

        if (!m_ecsRef->HasComponent<RigidBody2D>(entity) && ImGui::MenuItem("RigidBody2D (Box)"))
            m_ecsRef->AddComponent<RigidBody2D>(entity, RigidBody2D(Vector2::ZERO, PHYSICS_PPM, PHYSICS_PPM));

        if (!m_ecsRef->HasComponent<Tilemap2D>(entity) && ImGui::MenuItem("Tilemap2D"))
            m_ecsRef->AddComponent<Tilemap2D>(entity, Tilemap2D());

        if (!m_ecsRef->HasComponent<BehaviorScript>(entity) && ImGui::MenuItem("Script"))
            m_ecsRef->AddComponent<BehaviorScript>(entity, BehaviorScript());

        if (ImGui::IsWindowHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) 
            s_changed = true;

        ImGui::EndPopup();
    }
}

void InspectorPanel::drawBehaviorScript(BehaviorScript& bs, ComponentMenuState& menu)
{
    ImTextureID iconHandle = m_iconScript ? (ImTextureID)(intptr_t)m_iconScript->GetHandle() : 0;
    if (beginComponentHeader("BehaviorScript", menu, iconHandle))
    {
        if (bs.scriptPath.empty())
        {
            static char s_dirBuf[512] = {};
            static char s_classNameBuf[128] = {};
            static bool s_dirInitialized = false;

            // Pre fill the directory with the project's scripts folder on first use
            if (!s_dirInitialized)
            {
                ProjectManager* pm = Services::Fetch<ProjectManager>();
                if (pm && pm->HasProject())
                {
                    std::string scriptsDir = pm->Current().scripts.string();
                    std::strncpy(s_dirBuf, scriptsDir.c_str(), sizeof(s_dirBuf) - 1);
                    s_dirBuf[sizeof(s_dirBuf) - 1] = '\0';
                }
                s_dirInitialized = true;
            }

            static std::vector<std::filesystem::path> s_scripts;
            static char s_scriptFilter[64] = {};

            if (ImGui::Button("Select Existing Script...", ImVec2(-1.0f, 0.0f)))
            {
                s_scripts.clear();
                s_scriptFilter[0] = '\0';
                ProjectManager* pm = Services::Fetch<ProjectManager>();
                if (pm && pm->HasProject())
                {
                    std::error_code ec;
                    std::filesystem::recursive_directory_iterator it(pm->Current().scripts, ec), end;
                    for (; !ec && it != end; it.increment(ec))
                        if (it->is_regular_file(ec) && it->path().extension() == ".hpp")
                            s_scripts.push_back(it->path());
                    std::sort(s_scripts.begin(), s_scripts.end());
                }
                ImGui::OpenPopup("##PickScript");
            }

            if (ImGui::BeginPopup("##PickScript"))
            {
                ImGui::SetNextItemWidth(260.0f);
                ImGui::InputTextWithHint("##scriptFilter", "Search...", s_scriptFilter, sizeof(s_scriptFilter));
                ImGui::Separator();
                ImGui::BeginChild("##scriptList", ImVec2(260.0f, 200.0f));
                for (const auto& p : s_scripts)
                {
                    std::string name = p.stem().string();
                    if (s_scriptFilter[0] && name.find(s_scriptFilter) == std::string::npos) continue;
                    if (ImGui::Selectable(name.c_str()))
                    {
                        ProjectManager* pm = Services::Fetch<ProjectManager>();
                        std::filesystem::path noExt = p;
                        noExt.replace_extension();
                        bs.scriptPath = ToProjectRelative(noExt, pm ? pm->Current().root : std::filesystem::path());
                        bs.behaviorName = name;
                        if (m_ctxRef->scenePanelRef)
                            m_ctxRef->scenePanelRef->RequestScriptBuild();
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::EndChild();
                ImGui::EndPopup();
            }

            BeginPropertyTable();

            // Directory row
            NextRow();
            ImGui::PushID("scriptdir");
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted("Directory");
            ImGui::TableSetColumnIndex(1);
            float btnH = ImGui::GetFrameHeight();
            ImGui::SetNextItemWidth(-btnH - ImGui::GetStyle().ItemSpacing.x);
            ImGui::InputText("##dir", s_dirBuf, sizeof(s_dirBuf));
            ImGui::SameLine();
            if (ImGui::Button("...##dir", ImVec2(btnH, btnH)))
            {
                ProjectManager* pm = Services::Fetch<ProjectManager>();
                std::string startPath;
                if (s_dirBuf[0] != '\0' && std::filesystem::is_directory(s_dirBuf))
                    startPath = s_dirBuf;
                else if (pm && pm->HasProject())
                    startPath = pm->Current().scripts.string();

                std::string chosen = OpenNativeFolderDialog("Select Script Directory", startPath);
                if (!chosen.empty())
                {
                    std::strncpy(s_dirBuf, chosen.c_str(), sizeof(s_dirBuf) - 1);
                    s_dirBuf[sizeof(s_dirBuf) - 1] = '\0';
                }
            }
            ImGui::PopID();

            // Class name row
            NextRow();
            ImGui::PushID("scriptname");
            ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted("Class Name");
            ImGui::TableSetColumnIndex(1);
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::InputText("##name", s_classNameBuf, sizeof(s_classNameBuf));
            ImGui::PopID();

            // Full path preview
            if (s_dirBuf[0] != '\0' && s_classNameBuf[0] != '\0')
            {
                char previewBuf[640];
                std::snprintf(previewBuf, sizeof(previewBuf), "%s/%s", s_dirBuf, s_classNameBuf);
                NextRow(); FieldReadOnly("Full Path", previewBuf);
            }

            EndPropertyTable();

            ImGui::TextDisabled("Class name only, no extension");

            bool canCreate = s_dirBuf[0] != '\0' && s_classNameBuf[0] != '\0';
            if (!canCreate) ImGui::BeginDisabled();

            if (ImGui::Button("Create & Bind", ImVec2(-1.0f, 0.0f)))
            {
                std::string fullPath = std::string(s_dirBuf) + "/" + std::string(s_classNameBuf);
                std::string className = std::string(s_classNameBuf);

                generateBehaviorStub(fullPath, className);

                bs.scriptPath = fullPath;
                bs.behaviorName = className;
                s_changed = true;
                if (m_ctxRef->scenePanelRef)
                    m_ctxRef->scenePanelRef->RequestScriptBuild();
                s_classNameBuf[0] = '\0';
                // Keep s_dirBuf so the next script uses the same folder
            }

            if (!canCreate) ImGui::EndDisabled();
        }
        else
        {
            // Script bound
            BeginPropertyTable();
            NextRow(); FieldReadOnly("Name", bs.behaviorName.c_str());
            NextRow(); FieldReadOnly("Path", (bs.scriptPath + ".hpp").c_str());
            EndPropertyTable();

            if (ImGui::Button("Clear", ImVec2(-1.0f, 0.0f)))
            {
                bs.scriptPath.clear();
                bs.behaviorName.clear();
                s_changed = true;
                if (m_ctxRef->scenePanelRef)
                    m_ctxRef->scenePanelRef->RequestScriptBuild();
            }
        }

        if (bs.instance)
        {
            ImGui::Separator();
            EditorFields visitor;
            BeginPropertyTable();
            bs.instance->ReflectFields(visitor);
            EndPropertyTable();
        }
        else if (!bs.scriptPath.empty())
        {
            ImGui::TextDisabled("Script instance not loaded");
        }

        EndComponent();
    }

    if (menu.copyRequested)
        m_clipboard = BehaviorScriptClipboard{ bs.scriptPath, bs.behaviorName };

    if (menu.resetRequested)
    {
        bs.scriptPath.clear();
        bs.behaviorName.clear();
        bs.instance.reset();
        bs.started = false;
        s_changed = true;
        if (m_ctxRef->scenePanelRef)
        {
            m_ctxRef->scenePanelRef->RequestScriptBuild();
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
        }
    }

    if (menu.pasteRequested && menu.canPaste)
    {
        const auto& clip = std::get<BehaviorScriptClipboard>(m_clipboard);
        bs.scriptPath = clip.scriptPath;
        bs.behaviorName = clip.behaviorName;
        bs.instance.reset();
        bs.started = false;
        s_changed = true;
        if (m_ctxRef->scenePanelRef)
        {
            m_ctxRef->scenePanelRef->RequestScriptBuild();
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
        }
    }

    if (menu.removeRequested)
    {
        m_ecsRef->RemoveComponent<BehaviorScript>(static_cast<EntityID>(m_ctxRef->selectedEntity));
        s_changed = true;
        if (m_ctxRef->scenePanelRef)
        {
            m_ctxRef->scenePanelRef->RequestScriptBuild();
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
        }
    }
}

void InspectorPanel::generateBehaviorStub(const std::string& path, const std::string& className)
{
    std::string hppPath = path + ".hpp";
    std::string cppPath = path + ".cpp";

    // Do not overwrite existing files
    if (std::ifstream(hppPath) || std::ifstream(cppPath))
    {
        Debug::LogWarn("Behavior stub already exists at: %s", path.c_str());
        return;
    }

    std::ofstream hpp(hppPath);
    if (hpp.is_open())
    {
        hpp << "#pragma once\n";
        hpp << "#include <Core/Behavior/Behavior.h>\n\n";
        hpp << "class " << className << " : public Nova::Behavior\n";
        hpp << "{\n";
        hpp << "public:\n";
        hpp << "    const char* GetName() const override { return \"" << className << "\"; }\n\n";
        hpp << "    void OnStart()          override {}\n";
        hpp << "    void OnUpdate(float dt) override {}\n";
        hpp << "    void OnDestroy()        override {}\n";
        hpp << "};\n";
    }

    std::ofstream cpp(cppPath);
    if (cpp.is_open())
    {
        cpp << "#include \"" << className << ".hpp\"\n";
        cpp << "#include <Core/Behavior/BehaviorRegistry.h>\n\n";
        cpp << "REGISTER_BEHAVIOR(" << className << ")\n";
    }

    Debug::LogInfo("[Editor] Generated behavior stub: %s.hpp / %s.cpp", path.c_str(), path.c_str());
}
