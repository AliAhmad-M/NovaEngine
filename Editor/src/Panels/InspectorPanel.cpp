#define _CRT_SECURE_NO_WARNINGS
#include <Editor/Panels/InspectorPanel.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <Core/ECS/ECS.h>
#include <Core/Behavior/BehaviorRegistry.h>
#include <Core/Systems/ScriptSystem.h>
#include <Physics/Systems/RigidBodySystem2D.h>
#include <Runtime/Systems/TransformSystem2D.h>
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
#include <unordered_map>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <functional>

using namespace Nova::Editor;

using namespace Nova;

static bool s_changed = false;
static EntityID s_entity{};
static Scene* s_scene = nullptr;
static std::function<void()> s_before;

static bool s_multiChanged = false;
static Scene* s_multiScene = nullptr;
static std::vector<EntityID> s_multiIds;
static std::vector<std::pair<EntityID, Transform2D>> s_multiBefore;

static void applyTransformBatch(ECS* ecs, const std::vector<std::pair<EntityID, Transform2D>>& batch)
{
    if (!ecs) return;
    for (const auto& [id, tr] : batch)
    {
        if (!ecs->EntityExists(id)) continue;
        if (Transform2D* t = ecs->GetComponent<Transform2D>(id))
            *t = tr;
    }
    if (auto ts = ecs->GetSystem<TransformSystem2D>())
        ts->Update();
}

InspectorPanel::InspectorPanel(Context* ctx) : m_ctxRef(ctx)
{
    m_ecsRef = Services::Fetch<ECS>();
    m_contentLoaderRef = Services::Fetch<ContentLoader>();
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

bool InspectorPanel::beginComponentHeader(const char* name, ComponentMenuState& menu,
    const char* iconGlyph, ImVec4 iconColor)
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

    const ImVec2 hdrMin = ImGui::GetItemRectMin();
    const ImVec2 hdrMax = ImGui::GetItemRectMax();
    const float hdrCenterY = (hdrMin.y + hdrMax.y) * 0.5f;
    const float lineHeight = ImGui::GetFrameHeight();
    const float textHeight = ImGui::GetTextLineHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Crisp vector icon after the disclosure arrow (aligned in a fixed 18px slot)
    float labelOffsetX = hdrMin.x + ImGui::GetTreeNodeToLabelSpacing();
    if (iconGlyph && iconGlyph[0] != '\0')
    {
        constexpr float iconSlotW = 18.0f;
        const ImVec2 gs = ImGui::CalcTextSize(iconGlyph);
        const ImVec2 iconPos(
            std::floor(labelOffsetX + (iconSlotW - gs.x) * 0.5f),
            std::floor(hdrCenterY - gs.y * 0.5f));
        dl->AddText(iconPos, Theme::U32(iconColor), iconGlyph);
        labelOffsetX += iconSlotW + 6.0f;
    }

    // Component title label
    dl->AddText(
        ImVec2(std::floor(labelOffsetX), std::floor(hdrCenterY - textHeight * 0.5f)),
        Theme::U32(Theme::Text()), name);

    // Button with 3 dots
    float btnW = lineHeight - 2.0f;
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
    const char* iconGlyph,
    ImVec4 iconColor,
    MenuState& menu,
    bool (*beginHeader)(const char*, MenuState&, const char*, ImVec4),
    EditorFields::PickerFn picker = nullptr)
{
    if (beginHeader(label, menu, iconGlyph, iconColor))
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

    m_ctxRef->PruneSelection(m_ctxRef->activeSceneRef);

    if (!m_ctxRef->HasSelection() || !m_ctxRef->activeSceneRef)
    {
        s_multiChanged = false;
        s_multiIds.clear();
        s_multiBefore.clear();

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

    if (m_ctxRef->selection.size() > 1)
    {
        drawMultiSelection();
        ImGui::End();
        return;
    }

    s_multiChanged = false;
    s_multiIds.clear();
    s_multiBefore.clear();

    ProjectManager* pm = Services::Fetch<ProjectManager>();
    const std::filesystem::path projectRoot = (pm && pm->HasProject()) ? pm->Current().root : std::filesystem::path();

    EntityID entity = m_ctxRef->PrimarySelected();
    if (entity == INVALID_ENTITY || !m_ecsRef->EntityExists(entity))
    {
        m_ctxRef->ClearSelection();
        ImGui::End();
        return;
    }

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
                drawComponent("Transform2D", *t, ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT,
                    Theme::AccentText(), menu, &InspectorPanel::beginComponentHeader);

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
                drawComponent("Camera2D", *c, ICON_FA_VIDEO,
                    Theme::WarnColor(), menu, &InspectorPanel::beginComponentHeader);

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

                drawComponent("Sprite2D", *s, ICON_FA_IMAGE,
                    Theme::Rgb(132, 214, 168), menu, &InspectorPanel::beginComponentHeader, picker);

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
                drawComponent("RigidBody2D", *rb, ICON_FA_ATOM,
                    Theme::Rgb(116, 210, 224), menu, &InspectorPanel::beginComponentHeader);

                if (rb->NeedsShapeRebuild())
                {
                    if (auto phys = m_ecsRef->GetSystem<RigidBodySystem2D>())
                        phys->RebuildBody(entity);
                    s_changed = true;
                }

                if (menu.copyRequested)
                {
                    RigidBody2DClipboard clip;
                    clip.centerOffset = rb->centerOffset;
                    clip.shape = rb->GetShape();
                    clip.radius = rb->GetRadius();
                    clip.fullWidth = rb->GetFullWidth();
                    clip.fullHeight = rb->GetFullHeight();
                    clip.capsuleRadius = rb->GetCapsuleRadius();
                    clip.capsuleHeight = rb->GetCapsuleHeight();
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
                        rb->SetRadius(PHYSICS_PPM * 0.5f);
                    else if (rb->GetShape() == Shape2D::BOX)
                        rb->SetDimensions(PHYSICS_PPM, PHYSICS_PPM);
                    else if (rb->GetShape() == Shape2D::CAPSULE)
                        rb->SetCapsuleDimensions(PHYSICS_PPM * 0.25f, PHYSICS_PPM);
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
                    if (auto phys = m_ecsRef->GetSystem<RigidBodySystem2D>())
                        phys->RebuildBody(entity);
                    s_changed = true;
                }
                if (menu.pasteRequested && menu.canPaste)
                {
                    const auto& clip = std::get<RigidBody2DClipboard>(m_clipboard);
                    rb->centerOffset = clip.centerOffset;
                    rb->SetShape(clip.shape);
                    if (clip.shape == Shape2D::CIRCLE)
                        rb->SetRadius(clip.radius);
                    else if (clip.shape == Shape2D::BOX)
                        rb->SetDimensions(clip.fullWidth, clip.fullHeight);
                    else if (clip.shape == Shape2D::CAPSULE)
                        rb->SetCapsuleDimensions(clip.capsuleRadius, clip.capsuleHeight);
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
                    if (auto phys = m_ecsRef->GetSystem<RigidBodySystem2D>())
                        phys->RebuildBody(entity);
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

                drawComponent("Tilemap2D", *tm, ICON_FA_TABLE_CELLS,
                    Theme::Rgb(192, 158, 245), menu, &InspectorPanel::beginComponentHeader, picker);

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
            else if (ext == ".hpp" || ext == ".h" || ext == ".cpp")
            {
                if (!m_ecsRef->HasComponent<BehaviorScript>(entity))
                    m_ecsRef->AddComponent<BehaviorScript>(entity, BehaviorScript());

                BehaviorScript* bs = m_ecsRef->GetComponent<BehaviorScript>(entity);
                std::filesystem::path noExt = dropped;
                noExt.replace_extension();
                bs->scriptPath = ToProjectRelative(noExt, projectRoot);
                bs->behaviorName = dropped.stem().string();
                bs->instance.reset();
                bs->started = false;
                if (BehaviorRegistry::Get().Has(bs->behaviorName))
                {
                    if (auto scriptSys = m_ecsRef->GetSystem<ScriptSystem>())
                        scriptSys->InstantiateBehavior(entity);
                }
                else if (m_ctxRef->scenePanelRef)
                {
                    m_ctxRef->scenePanelRef->RequestScriptBuild();
                }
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

    // If components have been modified, mark scene as dirty (only in Edit mode; Play edits are discarded on Stop)
    if (!m_ctxRef->IsPlaying())
    {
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
    }
    else
    {
        s_changed = false;
    }

    ImGui::End();
}

void InspectorPanel::drawMultiSelection()
{
    const size_t totalSelected = m_ctxRef->selection.size();
    std::vector<EntityID> targets;
    targets.reserve(totalSelected);
    for (EntityID id : m_ctxRef->selection)
    {
        if (m_ecsRef->EntityExists(id) && m_ecsRef->HasComponent<Transform2D>(id))
            targets.push_back(id);
    }

    // Header summary card
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float availW = ImGui::GetContentRegionAvail().x;
        dl->ChannelsSplit(2);
        dl->ChannelsSetCurrent(1);

        const ImVec2 cardStart = ImGui::GetCursorScreenPos();
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(availW, 6.0f));
        ImGui::Indent(10.0f);

        ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentText());
        ImGui::TextUnformatted(ICON_FA_LAYER_GROUP);
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0f, 8.0f);

        char headerBuf[96];
        std::snprintf(headerBuf, sizeof(headerBuf), "%zu Entities Selected", totalSelected);
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::Text());
        ImGui::TextUnformatted(headerBuf);
        ImGui::PopStyleColor();

        if (targets.empty())
            ImGui::TextDisabled("None of the selected entities have a Transform2D");
        else if (targets.size() == totalSelected)
            ImGui::TextDisabled("Editing shared Transform2D across all %zu entities", totalSelected);
        else
            ImGui::TextDisabled("Editing shared Transform2D (%zu of %zu entities)", targets.size(), totalSelected);

        ImGui::Unindent(10.0f);
        ImGui::Dummy(ImVec2(availW, 6.0f));
        ImGui::EndGroup();

        const ImVec2 cardEnd(cardStart.x + availW, ImGui::GetItemRectMax().y);
        dl->ChannelsSetCurrent(0);
        dl->AddRectFilled(cardStart, cardEnd, Theme::U32(Theme::Sunken()), 4.0f);
        dl->AddRect(cardStart, cardEnd, Theme::U32(Theme::Border()), 4.0f, 0, 1.0f);
        dl->ChannelsMerge();
    }

    ImGui::Spacing();

    if (targets.empty())
    {
        s_multiChanged = false;
        s_multiIds.clear();
        s_multiBefore.clear();
        return;
    }

    // Snapshot before-state for group undo when selection changes or idle
    if (s_multiScene != m_ctxRef->activeSceneRef || s_multiIds != targets)
    {
        s_multiScene = m_ctxRef->activeSceneRef;
        s_multiIds = targets;
        s_multiChanged = false;
        s_multiBefore.clear();
        s_multiBefore.reserve(targets.size());
        for (EntityID id : targets)
            s_multiBefore.emplace_back(id, *m_ecsRef->GetComponent<Transform2D>(id));
    }
    else if (!s_multiChanged && !ImGui::IsAnyItemActive())
    {
        s_multiBefore.clear();
        s_multiBefore.reserve(targets.size());
        for (EntityID id : targets)
            s_multiBefore.emplace_back(id, *m_ecsRef->GetComponent<Transform2D>(id));
    }

    // Compute shared / mixed Transform2D values
    auto computeChannel = [&](auto getter, float& outAvg, bool& outMixed)
    {
        const float first = getter(*m_ecsRef->GetComponent<Transform2D>(targets[0]));
        double sum = first;
        outMixed = false;
        for (size_t i = 1; i < targets.size(); ++i)
        {
            const float v = getter(*m_ecsRef->GetComponent<Transform2D>(targets[i]));
            if (std::abs(v - first) > 1e-3f)
                outMixed = true;
            sum += v;
        }
        outAvg = static_cast<float>(sum / static_cast<double>(targets.size()));
    };

    float posX = 0.0f, posY = 0.0f, rot = 0.0f, sclX = 1.0f, sclY = 1.0f;
    bool mixPosX = false, mixPosY = false, mixRot = false, mixSclX = false, mixSclY = false;
    computeChannel([](const Transform2D& t) { return t.position.x; }, posX, mixPosX);
    computeChannel([](const Transform2D& t) { return t.position.y; }, posY, mixPosY);
    computeChannel([](const Transform2D& t) { return t.rotation; }, rot, mixRot);
    computeChannel([](const Transform2D& t) { return t.scale.x; }, sclX, mixSclX);
    computeChannel([](const Transform2D& t) { return t.scale.y; }, sclY, mixSclY);

    ComponentMenuState menu;
    menu.canRemove = false;
    menu.canMoveUp = false;
    menu.canMoveDown = false;
    menu.canPaste = std::holds_alternative<Transform2D>(m_clipboard);

    bool editedThisFrame = false;

    if (beginComponentHeader("Transform2D", menu, ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, Theme::AccentText()))
    {
        auto pushStyle = []()
        {
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 4.0f));
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.094f, 0.094f, 0.094f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.125f, 0.125f, 0.125f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.15f, 0.15f, 0.15f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.26f, 0.26f, 0.26f, 1.00f));
        };
        auto popStyle = []()
        {
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(3);
        };

        // Renders a DragFloat that displays a clean "—" when mixed and idle, applies delta on drag, or sets directly on text entry
        auto drawMixedDrag = [&](const char* dragId, float avgVal, bool mixed, float speed, float width,
            auto applyDelta, auto applySet)
        {
            const ImGuiID widgetId = ImGui::GetID(dragId);
            const bool isActive = (ImGui::GetActiveID() == widgetId);
            const bool showDash = mixed && !isActive;

            float val = avgVal;
            ImGui::SetNextItemWidth(width);
            if (showDash)
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));

            const bool changed = ImGui::DragFloat(dragId, &val, speed, 0.0f, 0.0f, "%.2f");
            const bool isInputText = ImGui::TempInputIsActive(widgetId);

            if (showDash)
            {
                ImGui::PopStyleColor();
                const ImVec2 rMin = ImGui::GetItemRectMin();
                const ImVec2 rMax = ImGui::GetItemRectMax();
                const char* dash = "\xE2\x80\x94"; // em-dash
                const ImVec2 ts = ImGui::CalcTextSize(dash);
                ImGui::GetWindowDrawList()->AddText(
                    ImVec2(rMin.x + (rMax.x - rMin.x - ts.x) * 0.5f,
                           rMin.y + (rMax.y - rMin.y - ts.y) * 0.5f),
                    Theme::U32(Theme::TextDim(), 0.75f), dash);
            }

            if (changed)
            {
                if (mixed && !isInputText)
                    applyDelta(val - avgVal);
                else
                    applySet(val);
                editedThisFrame = true;
            }
        };

        auto drawMixedAxis = [&](const char* axisLabel, const char* dragId, float avgVal, bool mixed,
            float speed, float resetVal, float width, const ImVec4& baseCol, const ImVec4& hoverCol,
            auto applyDelta, auto applySet)
        {
            const float h = ImGui::GetFrameHeight();
            const float capW = 20.0f;
            const float capGap = 3.0f;
            const float dragW = std::max(32.0f, width - capW - capGap);

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, ImGui::GetStyle().FramePadding.y));
            ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
            ImGui::PushStyleColor(ImGuiCol_Button, baseCol);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hoverCol);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, baseCol);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.92f, 0.90f, 0.95f));
            if (ImGui::Button(axisLabel, ImVec2(capW, h)))
            {
                applySet(resetVal);
                editedThisFrame = true;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Click to set all to %.0f", resetVal);
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(3);

            ImGui::SameLine(0.0f, capGap);
            drawMixedDrag(dragId, avgVal, mixed, speed, dragW, applyDelta, applySet);
        };

        BeginPropertyTable();
        pushStyle();

        // Position
        NextRow();
        ImGui::PushID("MultiPos");
        PropLabel("Position");
        {
            const float gap = 6.0f;
            const float halfW = (ImGui::GetContentRegionAvail().x - gap) * 0.5f;
            drawMixedAxis("X##mpx", "##mpx", posX, mixPosX, 0.1f, 0.0f, halfW,
                ImVec4(0.58f, 0.30f, 0.30f, 1.00f), ImVec4(0.68f, 0.36f, 0.36f, 1.00f),
                [&](float d) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->position.x += d; },
                [&](float v) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->position.x = v; });
            ImGui::SameLine(0.0f, gap);
            drawMixedAxis("Y##mpy", "##mpy", posY, mixPosY, 0.1f, 0.0f, halfW,
                ImVec4(0.32f, 0.52f, 0.36f, 1.00f), ImVec4(0.38f, 0.60f, 0.42f, 1.00f),
                [&](float d) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->position.y += d; },
                [&](float v) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->position.y = v; });
        }
        ImGui::PopID();

        // Rotation
        NextRow();
        ImGui::PushID("MultiRot");
        PropLabel("Rotation");
        drawMixedDrag("##mrot", rot, mixRot, 0.1f, -1.0f,
            [&](float d) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->rotation += d; },
            [&](float v) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->rotation = v; });
        ImGui::PopID();

        // Scale
        NextRow();
        ImGui::PushID("MultiScale");
        PropLabel("Scale");
        {
            const float gap = 6.0f;
            const float halfW = (ImGui::GetContentRegionAvail().x - gap) * 0.5f;
            drawMixedAxis("X##msx", "##msx", sclX, mixSclX, 0.05f, 1.0f, halfW,
                ImVec4(0.58f, 0.30f, 0.30f, 1.00f), ImVec4(0.68f, 0.36f, 0.36f, 1.00f),
                [&](float d) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->scale.x += d; },
                [&](float v) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->scale.x = v; });
            ImGui::SameLine(0.0f, gap);
            drawMixedAxis("Y##msy", "##msy", sclY, mixSclY, 0.05f, 1.0f, halfW,
                ImVec4(0.32f, 0.52f, 0.36f, 1.00f), ImVec4(0.38f, 0.60f, 0.42f, 1.00f),
                [&](float d) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->scale.y += d; },
                [&](float v) { for (EntityID id : targets) m_ecsRef->GetComponent<Transform2D>(id)->scale.y = v; });
        }
        ImGui::PopID();

        popStyle();
        EndPropertyTable();
        EndComponent();
    }

    if (menu.copyRequested)
        m_clipboard = *m_ecsRef->GetComponent<Transform2D>(targets.back());

    if (menu.resetRequested)
    {
        for (EntityID id : targets)
            *m_ecsRef->GetComponent<Transform2D>(id) = Transform2D();
        editedThisFrame = true;
    }

    if (menu.pasteRequested && menu.canPaste)
    {
        const Transform2D& clip = std::get<Transform2D>(m_clipboard);
        for (EntityID id : targets)
            *m_ecsRef->GetComponent<Transform2D>(id) = clip;
        editedThisFrame = true;
    }

    if (editedThisFrame)
    {
        if (auto ts = m_ecsRef->GetSystem<TransformSystem2D>())
            ts->Update();
        s_multiChanged = true;
        if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }

    if (!m_ctxRef->IsPlaying())
    {
        if (s_multiChanged && !ImGui::IsAnyItemActive() && !s_multiBefore.empty())
        {
            auto before = s_multiBefore;
            std::vector<std::pair<EntityID, Transform2D>> after;
            after.reserve(targets.size());
            for (EntityID id : targets)
                after.emplace_back(id, *m_ecsRef->GetComponent<Transform2D>(id));

            ECS* ecs = m_ecsRef;
            m_ctxRef->history.Execute(std::make_unique<LambdaCommand>(
                [ecs, after] { applyTransformBatch(ecs, after); },
                [ecs, before] { applyTransformBatch(ecs, before); }));

            s_multiBefore = after;
            s_multiChanged = false;
            if (m_ctxRef->scenePanelRef)
                m_ctxRef->scenePanelRef->MarkSceneAsDirty();
        }
    }
    else
    {
        s_multiChanged = false;
    }
}

void InspectorPanel::drawAddComponentMenu()
{
    EntityID entity = m_ctxRef->PrimarySelected();
    if (entity == INVALID_ENTITY || !m_ecsRef->EntityExists(entity))
        return;

    static char s_compSearch[64] = {};

    if (ImGui::Button(ICON_FA_PLUS "  Add Component", ImVec2(-1.0f, 28.0f)))
    {
        s_compSearch[0] = '\0';
        ImGui::OpenPopup("AddComponentPopup");
    }

    ImGui::SetNextWindowSize(ImVec2(290.0f, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
    if (ImGui::BeginPopup("AddComponentPopup"))
    {
        // Search bar at top (auto-focused on open, Unreal node-picker style)
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, Theme::Sunken());
        ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderStrong());
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        const bool enterPressed = ImGui::InputTextWithHint("##compSearch",
            ICON_FA_MAGNIFYING_GLASS "  Search components...",
            s_compSearch, sizeof(s_compSearch), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        std::string query = s_compSearch;
        std::transform(query.begin(), query.end(), query.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool isSearching = !query.empty();

        struct ComponentCatalogItem
        {
            const char* category;
            const char* name;
            const char* keywords;
            const char* icon;
            ImVec4      iconColor;
            bool        alreadyAdded;
            std::function<void()> addFn;
        };

        const std::vector<ComponentCatalogItem> catalog = {
            {
                "Core", "Transform2D", "transform position rotation scale core",
                ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT, Theme::AccentText(),
                m_ecsRef->HasComponent<Transform2D>(entity),
                [&]()
                {
                    m_ecsRef->AddComponent<Transform2D>(entity, Transform2D());
                    if (!m_ecsRef->HasComponent<WorldTransform2D>(entity))
                        m_ecsRef->AddComponent<WorldTransform2D>(entity, WorldTransform2D{});
                }
            },
            {
                "Core", "BehaviorScript", "script behavior cpp code core",
                ICON_FA_FILE_CODE, Theme::AccentText(),
                m_ecsRef->HasComponent<BehaviorScript>(entity),
                [&]()
                {
                    m_ecsRef->AddComponent<BehaviorScript>(entity, BehaviorScript());
                }
            },
            {
                "Graphics", "Camera2D", "camera view zoom main graphics",
                ICON_FA_VIDEO, Theme::WarnColor(),
                m_ecsRef->HasComponent<Camera2D>(entity),
                [&]()
                {
                    m_ecsRef->AddComponent<Camera2D>(entity, Camera2D());
                }
            },
            {
                "Graphics", "Sprite2D", "sprite texture image animation graphics",
                ICON_FA_IMAGE, Theme::Rgb(132, 214, 168),
                m_ecsRef->HasComponent<Sprite2D>(entity),
                [&]()
                {
                    m_ecsRef->AddComponent<Sprite2D>(entity, Sprite2D());
                }
            },
            {
                "Physics", "RigidBody2D", "rigidbody collider body circle box capsule physics",
                ICON_FA_ATOM, Theme::Rgb(116, 210, 224),
                m_ecsRef->HasComponent<RigidBody2D>(entity),
                [&]()
                {
                    m_ecsRef->AddComponent<RigidBody2D>(entity, RigidBody2D());
                }
            },
            {
                "World", "Tilemap2D", "tilemap tiled grid map level world",
                ICON_FA_TABLE_CELLS, Theme::Rgb(192, 158, 245),
                m_ecsRef->HasComponent<Tilemap2D>(entity),
                [&]()
                {
                    m_ecsRef->AddComponent<Tilemap2D>(entity, Tilemap2D());
                }
            }
        };

        auto matchesQuery = [&](const ComponentCatalogItem& item) -> bool
        {
            if (!isSearching) return true;
            std::string hay = std::string(item.category) + " " + item.name + " " + item.keywords;
            std::transform(hay.begin(), hay.end(), hay.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return hay.find(query) != std::string::npos;
        };

        static constexpr const char* kCategories[] = { "Core", "Graphics", "Physics", "World" };

        bool addedComponent = false;
        const ComponentCatalogItem* firstAddableMatch = nullptr;
        int totalMatches = 0;

        ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::Sunken());
        ImGui::BeginChild("##compTree", ImVec2(0.0f, 245.0f), true);

        for (const char* cat : kCategories)
        {
            std::vector<const ComponentCatalogItem*> catItems;
            for (const auto& item : catalog)
            {
                if (std::strcmp(item.category, cat) == 0 && matchesQuery(item))
                {
                    catItems.push_back(&item);
                    if (!item.alreadyAdded && !firstAddableMatch)
                        firstAddableMatch = &item;
                }
            }
            if (catItems.empty())
                continue;

            totalMatches += static_cast<int>(catItems.size());

            ImGuiTreeNodeFlags catFlags =
                ImGuiTreeNodeFlags_DefaultOpen |
                ImGuiTreeNodeFlags_SpanAvailWidth |
                ImGuiTreeNodeFlags_FramePadding;
            if (isSearching)
                ImGui::SetNextItemOpen(true, ImGuiCond_Always);

            ImGui::PushStyleColor(ImGuiCol_Header, Theme::Raised());
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, Theme::RaisedHover());
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, Theme::RaisedHover());
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextDim());
            const bool catOpen = ImGui::TreeNodeEx(cat, catFlags);
            ImGui::PopStyleColor(4);

            if (catOpen)
            {
                for (const ComponentCatalogItem* item : catItems)
                {
                    ImGui::PushID(item->name);
                    ImGui::BeginDisabled(item->alreadyAdded);

                    if (ImGui::Selectable("##compRow", false, ImGuiSelectableFlags_None, ImVec2(0.0f, 24.0f)))
                    {
                        item->addFn();
                        addedComponent = true;
                    }

                    const ImVec2 rMin = ImGui::GetItemRectMin();
                    const ImVec2 rMax = ImGui::GetItemRectMax();
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    const float cy = (rMin.y + rMax.y) * 0.5f;
                    const float lineH = ImGui::GetTextLineHeight();
                    const float alpha = item->alreadyAdded ? 0.45f : 1.0f;

                    const ImVec2 gs = ImGui::CalcTextSize(item->icon);
                    dl->AddText(
                        ImVec2(std::floor(rMin.x + 6.0f + (16.0f - gs.x) * 0.5f), std::floor(cy - gs.y * 0.5f)),
                        Theme::U32(item->iconColor, alpha), item->icon);
                    dl->AddText(
                        ImVec2(std::floor(rMin.x + 28.0f), std::floor(cy - lineH * 0.5f)),
                        Theme::U32(Theme::Text(), alpha), item->name);

                    if (item->alreadyAdded)
                    {
                        const char* addedTag = "Added";
                        const ImVec2 ts = ImGui::CalcTextSize(addedTag);
                        dl->AddText(
                            ImVec2(rMax.x - ts.x - 6.0f, std::floor(cy - lineH * 0.5f)),
                            Theme::U32(Theme::TextDim(), 0.55f), addedTag);
                    }

                    ImGui::EndDisabled();
                    ImGui::PopID();
                }
                ImGui::TreePop();
            }
        }

        if (totalMatches == 0)
        {
            ImGui::Spacing();
            ImGui::TextDisabled("  No matching components");
        }

        ImGui::EndChild();
        ImGui::PopStyleColor();

        if (enterPressed && firstAddableMatch && !addedComponent)
        {
            firstAddableMatch->addFn();
            addedComponent = true;
        }

        if (addedComponent)
        {
            s_changed = true;
            if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
                m_ctxRef->scenePanelRef->MarkSceneAsDirty();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void InspectorPanel::drawBehaviorScript(BehaviorScript& bs, ComponentMenuState& menu)
{
    EntityID entity = static_cast<EntityID>(m_ctxRef->selectedEntity);
    ProjectManager* pm = Services::Fetch<ProjectManager>();
    const std::filesystem::path projectRoot = (pm && pm->HasProject()) ? pm->Current().root : std::filesystem::path();

    // Auto-instantiate behavior if registered in DLL and not yet created
    if (!bs.instance && !bs.behaviorName.empty() && BehaviorRegistry::Get().Has(bs.behaviorName))
    {
        if (auto scriptSys = m_ecsRef->GetSystem<ScriptSystem>())
            scriptSys->InstantiateBehavior(entity);
    }

    struct ScriptEntry
    {
        std::string className;
        std::string relBasePath;
        std::string folderLabel;
        bool hasHpp = false;
        bool hasCpp = false;
    };

    static std::vector<ScriptEntry> s_scripts;
    static char s_scriptFilter[64] = {};

    auto refreshScriptList = [&]()
    {
        s_scripts.clear();
        s_scriptFilter[0] = '\0';
        if (!pm || !pm->HasProject())
            return;

        std::error_code ec;
        std::unordered_map<std::string, size_t> byBase;
        std::filesystem::recursive_directory_iterator it(pm->Current().scripts, ec), end;
        for (; !ec && it != end; it.increment(ec))
        {
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext != ".hpp" && ext != ".h" && ext != ".cpp")
                continue;

            std::filesystem::path noExt = it->path();
            noExt.replace_extension();
            const std::string relBase = ToProjectRelative(noExt, projectRoot);

            auto found = byBase.find(relBase);
            if (found == byBase.end())
            {
                ScriptEntry entry;
                entry.className = it->path().stem().string();
                entry.relBasePath = relBase;
                std::filesystem::path relDir = std::filesystem::relative(it->path().parent_path(), pm->Current().scripts, ec);
                if (!ec && !relDir.empty() && relDir != ".")
                    entry.folderLabel = relDir.generic_string();
                entry.hasHpp = (ext == ".hpp" || ext == ".h");
                entry.hasCpp = (ext == ".cpp");
                byBase[relBase] = s_scripts.size();
                s_scripts.push_back(std::move(entry));
            }
            else
            {
                if (ext == ".hpp" || ext == ".h") s_scripts[found->second].hasHpp = true;
                if (ext == ".cpp") s_scripts[found->second].hasCpp = true;
            }
        }

        std::sort(s_scripts.begin(), s_scripts.end(),
            [](const ScriptEntry& a, const ScriptEntry& b) { return a.className < b.className; });
    };

    auto bindScriptEntry = [&](const ScriptEntry& entry)
    {
        if (bs.instance && bs.started)
            bs.instance->OnDestroy();
        bs.scriptPath = entry.relBasePath;
        bs.behaviorName = entry.className;
        bs.instance.reset();
        bs.started = false;
        s_changed = true;
        if (BehaviorRegistry::Get().Has(bs.behaviorName))
        {
            if (auto scriptSys = m_ecsRef->GetSystem<ScriptSystem>())
                scriptSys->InstantiateBehavior(entity);
        }
        else if (m_ctxRef->scenePanelRef)
        {
            m_ctxRef->scenePanelRef->RequestScriptBuild(true);
        }
        if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    };

    auto drawScriptPickerPopup = [&]()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
        if (ImGui::BeginPopup("##PickScript"))
        {
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, Theme::Sunken());
            ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderStrong());
            ImGui::SetNextItemWidth(270.0f);
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::InputTextWithHint("##scriptFilter", ICON_FA_MAGNIFYING_GLASS "  Search scripts...",
                s_scriptFilter, sizeof(s_scriptFilter));
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar(2);

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            std::string filterLower = s_scriptFilter;
            std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

            ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::Sunken());
            ImGui::BeginChild("##scriptList", ImVec2(270.0f, 210.0f), true);
            int shown = 0;
            for (const auto& entry : s_scripts)
            {
                std::string nameLower = entry.className;
                std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (!filterLower.empty() && nameLower.find(filterLower) == std::string::npos)
                    continue;

                ++shown;
                const bool isCurrent = (!bs.behaviorName.empty() && bs.behaviorName == entry.className);
                ImGui::PushID(entry.relBasePath.c_str());
                if (ImGui::Selectable("##pickRow", isCurrent, ImGuiSelectableFlags_None, ImVec2(0.0f, 26.0f)))
                {
                    bindScriptEntry(entry);
                    ImGui::CloseCurrentPopup();
                }

                const ImVec2 rMin = ImGui::GetItemRectMin();
                const ImVec2 rMax = ImGui::GetItemRectMax();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const float cy = (rMin.y + rMax.y) * 0.5f;
                const float lineH = ImGui::GetTextLineHeight();

                dl->AddText(ImVec2(rMin.x + 6.0f, cy - lineH * 0.5f),
                    Theme::U32(Theme::AccentText()), ICON_FA_FILE_CODE);
                dl->AddText(ImVec2(rMin.x + 26.0f, cy - lineH * 0.5f),
                    Theme::U32(Theme::Text()), entry.className.c_str());

                if (!entry.folderLabel.empty())
                {
                    const ImVec2 fs = ImGui::CalcTextSize(entry.folderLabel.c_str());
                    dl->AddText(ImVec2(rMax.x - fs.x - 6.0f, cy - lineH * 0.5f),
                        Theme::U32(Theme::TextDim(), 0.7f), entry.folderLabel.c_str());
                }
                ImGui::PopID();
            }

            if (shown == 0)
            {
                ImGui::Spacing();
                ImGui::TextDisabled("  No scripts found in scripts/");
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();
    };

    if (beginComponentHeader("BehaviorScript", menu, ICON_FA_FILE_CODE, Theme::AccentText()))
    {
        const bool isBuilding = m_ctxRef->scenePanelRef && m_ctxRef->scenePanelRef->IsBuilding();
        const bool isPlaying  = m_ctxRef->IsPlaying();

        if (bs.scriptPath.empty() && bs.behaviorName.empty())
        {
            static char s_dirBuf[512] = {};
            static char s_classNameBuf[128] = {};
            static std::string s_lastProjectRoot;

            if (pm && pm->HasProject())
            {
                const std::string curRoot = pm->Current().root.string();
                if (s_lastProjectRoot != curRoot)
                {
                    s_lastProjectRoot = curRoot;
                    std::string scriptsDir = pm->Current().scripts.string();
                    std::snprintf(s_dirBuf, sizeof(s_dirBuf), "%s", scriptsDir.c_str());
                }
            }

            // Recessed empty state card
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float availW = ImGui::GetContentRegionAvail().x;
            dl->ChannelsSplit(2);
            dl->ChannelsSetCurrent(1);

            const ImVec2 cardStart = ImGui::GetCursorScreenPos();
            ImGui::BeginGroup();
            ImGui::Dummy(ImVec2(availW, 4.0f));
            ImGui::Indent(10.0f);

            ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextDim());
            ImGui::TextUnformatted(ICON_FA_FILE_CODE "  No Script Assigned");
            ImGui::PopStyleColor();

            ImGui::PushTextWrapPos(cardStart.x + availW - 10.0f);
            ImGui::TextDisabled("Drag a .hpp or .cpp file onto the Inspector, or choose an existing script below.");
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentFill());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentFillHover());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentFillActive());
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
            if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS "  Select Existing Script...", ImVec2(availW - 20.0f, 26.0f)))
            {
                refreshScriptList();
                ImGui::OpenPopup("##PickScript");
            }
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar();

            ImGui::Unindent(10.0f);
            ImGui::Dummy(ImVec2(availW, 6.0f));
            ImGui::EndGroup();

            const ImVec2 cardEnd(cardStart.x + availW, ImGui::GetItemRectMax().y);
            dl->ChannelsSetCurrent(0);
            dl->AddRectFilled(cardStart, cardEnd, Theme::U32(Theme::Sunken()), 4.0f);
            dl->AddRect(cardStart, cardEnd, Theme::U32(Theme::Border()), 4.0f, 0, 1.0f);
            dl->ChannelsMerge();

            drawScriptPickerPopup();

            ImGui::Spacing();

            // Collapsible "Create New Script" drawer
            ImGui::PushStyleColor(ImGuiCol_Header, Theme::Raised());
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, Theme::RaisedHover());
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, Theme::RaisedHover());
            const bool createOpen = ImGui::TreeNodeEx("##CreateNewScript",
                ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding,
                ICON_FA_PLUS "  Create New Script");
            ImGui::PopStyleColor(3);

            if (createOpen)
            {
                ImGui::Spacing();
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 4.0f));
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.094f, 0.094f, 0.094f, 1.00f));
                ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.125f, 0.125f, 0.125f, 1.00f));
                ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.15f, 0.15f, 0.15f, 1.00f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.26f, 0.26f, 0.26f, 1.00f));

                BeginPropertyTable();

                // Directory row
                NextRow();
                ImGui::PushID("scriptdir");
                PropLabel("Directory");
                const float btnH = ImGui::GetFrameHeight();
                ImGui::SetNextItemWidth(-btnH - 4.0f);
                ImGui::InputText("##dir", s_dirBuf, sizeof(s_dirBuf));
                ImGui::SameLine(0.0f, 4.0f);
                if (ImGui::Button("...##dir", ImVec2(btnH, btnH)))
                {
                    std::string startPath;
                    if (s_dirBuf[0] != '\0' && std::filesystem::is_directory(s_dirBuf))
                        startPath = s_dirBuf;
                    else if (pm && pm->HasProject())
                        startPath = pm->Current().scripts.string();

                    std::string chosen = OpenNativeFolderDialog("Select Script Directory", startPath);
                    if (!chosen.empty())
                        std::snprintf(s_dirBuf, sizeof(s_dirBuf), "%s", chosen.c_str());
                }
                ImGui::PopID();

                // Class name row
                NextRow();
                ImGui::PushID("scriptname");
                PropLabel("Class Name");
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::InputTextWithHint("##name", "e.g. PlayerController", s_classNameBuf, sizeof(s_classNameBuf));
                ImGui::PopID();

                if (s_classNameBuf[0] != '\0')
                {
                    char filesPreview[300];
                    std::snprintf(filesPreview, sizeof(filesPreview), "%s.hpp / %s.cpp", s_classNameBuf, s_classNameBuf);
                    NextRow(); FieldReadOnly("Files", filesPreview);
                }

                EndPropertyTable();

                ImGui::PopStyleColor(4);
                ImGui::PopStyleVar(3);

                ImGui::Spacing();
                const bool canCreate = (s_dirBuf[0] != '\0' && s_classNameBuf[0] != '\0');
                ImGui::BeginDisabled(!canCreate);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
                ImGui::PushStyleColor(ImGuiCol_Button, Theme::Success());
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::SuccessHover());
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::SuccessActive());
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
                if (ImGui::Button(ICON_FA_PLUS "  Create & Bind", ImVec2(-1.0f, 26.0f)))
                {
                    std::filesystem::path fullPath = std::filesystem::path(s_dirBuf) / std::string(s_classNameBuf);
                    std::string className = std::string(s_classNameBuf);

                    generateBehaviorStub(fullPath.string(), className);

                    bs.scriptPath = ToProjectRelative(fullPath, projectRoot);
                    bs.behaviorName = className;
                    bs.instance.reset();
                    bs.started = false;
                    s_changed = true;
                    if (m_ctxRef->scenePanelRef)
                        m_ctxRef->scenePanelRef->RequestScriptBuild(true);
                    if (m_ctxRef->onOpenScript)
                        m_ctxRef->onOpenScript((fullPath.string() + ".hpp"), 1);
                    s_classNameBuf[0] = '\0';
                }
                ImGui::PopStyleColor(4);
                ImGui::PopStyleVar();
                ImGui::EndDisabled();

                ImGui::TreePop();
            }
        }
        else
        {
            // Resolve script files on disk (.hpp / .h / .cpp)
            std::error_code ec;
            std::filesystem::path hppFile;
            std::filesystem::path cppFile;
            if (!bs.scriptPath.empty())
            {
                const std::filesystem::path hppCand = ResolveProjectPath(bs.scriptPath + ".hpp", projectRoot);
                const std::filesystem::path hCand   = ResolveProjectPath(bs.scriptPath + ".h", projectRoot);
                const std::filesystem::path cppCand = ResolveProjectPath(bs.scriptPath + ".cpp", projectRoot);
                if (std::filesystem::exists(hppCand, ec))      hppFile = hppCand;
                else if (std::filesystem::exists(hCand, ec))   hppFile = hCand;
                if (std::filesystem::exists(cppCand, ec))      cppFile = cppCand;
            }
            const std::string primaryFile = !hppFile.empty() ? hppFile.string()
                : (!cppFile.empty() ? cppFile.string() : std::string());

            // Script Identity & Actions Card
            const bool isLoaded = (bs.instance != nullptr);
            const ImVec4 iconColor = isLoaded ? Theme::AccentText() : Theme::WarnColor();

            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float availW = ImGui::GetContentRegionAvail().x;
            dl->ChannelsSplit(2);
            dl->ChannelsSetCurrent(1);

            const ImVec2 cardStart = ImGui::GetCursorScreenPos();
            ImGui::BeginGroup();
            ImGui::Dummy(ImVec2(availW, 5.0f));
            ImGui::Indent(10.0f);

            // Header row: icon + script class name
            const float innerRight = cardStart.x + availW - 10.0f;

            ImGui::PushStyleColor(ImGuiCol_Text, iconColor);
            ImGui::TextUnformatted(ICON_FA_FILE_CODE);
            ImGui::PopStyleColor();
            ImGui::SameLine(0.0f, 7.0f);

            const std::string displayTitle = bs.behaviorName.empty() ? "(Unnamed Script)" : bs.behaviorName;
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::Text());
            ImGui::TextUnformatted(displayTitle.c_str());
            ImGui::PopStyleColor();

            // Subtitle row: relative path + .hpp / .cpp file chips
            {
                std::string pathLabel = bs.scriptPath.empty() ? "(built-in behavior)" : bs.scriptPath;
                if (!hppFile.empty() && !cppFile.empty())
                    pathLabel += "  (.hpp, .cpp)";
                else if (!hppFile.empty())
                    pathLabel += "  (" + hppFile.extension().string() + ")";
                else if (!cppFile.empty())
                    pathLabel += "  (.cpp)";

                ImGui::PushStyleColor(ImGuiCol_Text, Theme::Rgb(152, 152, 150));
                ImGui::TextUnformatted(pathLabel.c_str());
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered() && !primaryFile.empty())
                    ImGui::SetTooltip("%s", primaryFile.c_str());
            }

            // Subtle divider inside card
            ImGui::Dummy(ImVec2(0.0f, 3.0f));
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                dl->AddLine(ImVec2(p.x, p.y), ImVec2(innerRight, p.y), Theme::U32(Theme::Border(), 0.7f), 1.0f);
            }
            ImGui::Dummy(ImVec2(0.0f, 5.0f));

            // Action bar: [Edit] [Visual Studio]   [Swap] [Clear]
            const float btnH = 25.0f;
            const float iconBtnW = 26.0f;
            const float gap = 5.0f;
            const float rowAvailW = std::max(60.0f, availW - 20.0f);
            const float mainBtnsW = std::max(40.0f, rowAvailW - (iconBtnW * 2.0f) - (gap * 3.0f));
            const float editBtnW = std::floor(mainBtnsW * 0.38f);
            const float vsBtnW   = std::max(40.0f, mainBtnsW - editBtnW);

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));

            ImGui::BeginDisabled(primaryFile.empty());
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentFill());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentFillHover());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentFillActive());
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::OnAccent());
            if (ImGui::Button(ICON_FA_CODE "  Edit", ImVec2(editBtnW, btnH)))
            {
                if (m_ctxRef->onOpenScript)
                    m_ctxRef->onOpenScript(primaryFile, 1);
            }
            ImGui::PopStyleColor(4);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Open .hpp and .cpp in built-in Code Editor");

            ImGui::SameLine(0.0f, gap);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::Raised());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::RaisedHover());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::BorderStrong());
            ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderStrong());
            if (ImGui::Button(ICON_FA_UP_RIGHT_FROM_SQUARE "  Visual Studio", ImVec2(vsBtnW, btnH)))
            {
                if (m_ctxRef->onOpenExternalScript)
                    m_ctxRef->onOpenExternalScript(primaryFile, 1);
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("Open script in Visual Studio");
            ImGui::EndDisabled();

            ImGui::SameLine(0.0f, gap);
            if (ImGui::Button(ICON_FA_ARROW_RIGHT_ARROW_LEFT "##swapScript", ImVec2(iconBtnW, btnH)))
            {
                refreshScriptList();
                ImGui::OpenPopup("##PickScript");
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Change script");
            ImGui::PopStyleColor(4);

            ImGui::SameLine(0.0f, gap);
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::Raised());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::DangerFill());
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::DangerFillActive());
            ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderStrong());
            if (ImGui::Button(ICON_FA_XMARK "##clearScript", ImVec2(iconBtnW, btnH)))
            {
                if (bs.instance && bs.started)
                    bs.instance->OnDestroy();
                bs.instance.reset();
                bs.started = false;
                bs.scriptPath.clear();
                bs.behaviorName.clear();
                bs.serializedFields = Json::Object();
                s_changed = true;
                if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
                    m_ctxRef->scenePanelRef->MarkSceneAsDirty();
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Unbind script");
            ImGui::PopStyleColor(4);
            ImGui::PopStyleVar(3);

            ImGui::Unindent(10.0f);
            ImGui::Dummy(ImVec2(availW, 7.0f));
            ImGui::EndGroup();

            const ImVec2 cardEnd(cardStart.x + availW, ImGui::GetItemRectMax().y);
            dl->ChannelsSetCurrent(0);
            dl->AddRectFilled(cardStart, cardEnd, Theme::U32(Theme::Sunken()), 4.0f);
            dl->AddRect(cardStart, cardEnd, Theme::U32(Theme::Border()), 4.0f, 0, 1.0f);
            dl->ChannelsMerge();

            drawScriptPickerPopup();
        }

        if (bs.instance)
        {
            ImGui::Spacing();

            // Section header: Exposed Fields + subtle divider line (+ Live indicator during Play)
            {
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const float availW = ImGui::GetContentRegionAvail().x;
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextDim());
                ImGui::TextUnformatted(ICON_FA_SLIDERS "  Exposed Fields");
                ImGui::PopStyleColor();

                const ImVec2 lblMax = ImGui::GetItemRectMax();
                const float lineY = (pos.y + lblMax.y) * 0.5f;
                float lineEndX = pos.x + availW;

                if (isPlaying)
                {
                    const char* liveTag = "Live";
                    const ImVec2 ts = ImGui::CalcTextSize(liveTag);
                    const float tagW = ts.x + 10.0f;
                    const ImVec2 tMin(pos.x + availW - tagW, pos.y - 1.0f);
                    const ImVec2 tMax(pos.x + availW, lblMax.y + 1.0f);
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(tMin, tMax, Theme::U32(Theme::Rgb(42, 128, 72, 0.30f)), 3.0f);
                    dl->AddText(ImVec2(tMin.x + 5.0f, pos.y), Theme::U32(Theme::Rgb(154, 232, 178)), liveTag);
                    lineEndX = tMin.x - 8.0f;
                }

                if (lineEndX > lblMax.x + 12.0f)
                {
                    ImGui::GetWindowDrawList()->AddLine(
                        ImVec2(lblMax.x + 8.0f, lineY),
                        ImVec2(lineEndX, lineY),
                        Theme::U32(Theme::Border(), 0.8f), 1.0f);
                }
            }

            ImGui::Spacing();

            EditorFields visitor;
            visitor.requestPicker = [this, projectRoot](
                const char*, const char* ext, std::function<void(const std::string&)> cb)
            {
                std::string startDir = projectRoot.empty() ? "" : (projectRoot / "assets").string();
                if (!startDir.empty() && !std::filesystem::exists(startDir))
                    startDir = projectRoot.string();

                std::string filterName = "All Files (*.*)";
                std::string filterSpec = "*.*";
                if (ext && ext[0] != '\0')
                {
                    std::string cleanExt = ext;
                    if (cleanExt[0] != '.') cleanExt = "." + cleanExt;
                    filterName = "Asset Files (*" + cleanExt + ")";
                    filterSpec = "*" + cleanExt;
                }

                std::string picked = OpenNativeFileDialog("Select Asset", filterName.c_str(), filterSpec.c_str(), startDir);
                if (!picked.empty() && cb)
                {
                    cb(ToProjectRelative(picked, projectRoot));
                    s_changed = true;
                    if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
                        m_ctxRef->scenePanelRef->MarkSceneAsDirty();
                }
            };

            BeginPropertyTable();
            bs.instance->ReflectFields(visitor);
            EndPropertyTable();

            if (visitor.fieldCount == 0)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::Rgb(145, 145, 143));
                ImGui::TextWrapped("No exposed fields.");
                ImGui::PopStyleColor();
            }

            bs.instance->OnInspect();

            if (visitor.anyChanged)
            {
                bs.CaptureFields();
                s_changed = true;
                if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
                    m_ctxRef->scenePanelRef->MarkSceneAsDirty();
            }
        }
        else if (!bs.scriptPath.empty() || !bs.behaviorName.empty())
        {
            ImGui::Spacing();

            // Amber callout banner with quick Compile button
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float availW = ImGui::GetContentRegionAvail().x;
            dl->ChannelsSplit(2);
            dl->ChannelsSetCurrent(1);

            const ImVec2 boxStart = ImGui::GetCursorScreenPos();
            ImGui::BeginGroup();
            ImGui::Dummy(ImVec2(availW, 5.0f));
            ImGui::Indent(10.0f);

            ImGui::PushTextWrapPos(boxStart.x + availW - 10.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::WarnColor());
            ImGui::TextUnformatted(ICON_FA_TRIANGLE_EXCLAMATION "  Script is not loaded yet.");
            ImGui::PopStyleColor();
            ImGui::TextDisabled("Compile GameScripts to instantiate this behavior and inspect its exposed fields.");
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::BeginDisabled(isBuilding);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::Raised());
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::RaisedHover());
            ImGui::PushStyleColor(ImGuiCol_Border, Theme::WarnColor());
            if (ImGui::Button(isBuilding ? ICON_FA_SPINNER "  Compiling..." : ICON_FA_HAMMER "  Compile Scripts",
                ImVec2(availW - 20.0f, 24.0f)))
            {
                if (m_ctxRef->onRebuildScripts)
                    m_ctxRef->onRebuildScripts(false);
            }
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar(2);
            ImGui::EndDisabled();

            ImGui::Unindent(10.0f);
            ImGui::Dummy(ImVec2(availW, 6.0f));
            ImGui::EndGroup();

            const ImVec2 boxEnd(boxStart.x + availW, ImGui::GetItemRectMax().y);
            dl->ChannelsSetCurrent(0);
            dl->AddRectFilled(boxStart, boxEnd, Theme::U32(Theme::Rgb(242, 201, 109, 0.08f)), 4.0f);
            dl->AddRect(boxStart, boxEnd, Theme::U32(Theme::WarnColor(), 0.35f), 4.0f, 0, 1.0f);
            dl->ChannelsMerge();
        }

        EndComponent();
    }

    if (menu.copyRequested)
    {
        if (bs.instance) bs.CaptureFields();
        m_clipboard = BehaviorScriptClipboard{ bs.scriptPath, bs.behaviorName, bs.serializedFields };
    }

    if (menu.resetRequested)
    {
        if (bs.instance && bs.started)
            bs.instance->OnDestroy();
        bs.scriptPath.clear();
        bs.behaviorName.clear();
        bs.serializedFields = Json::Object();
        bs.instance.reset();
        bs.started = false;
        s_changed = true;
        if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }

    if (menu.pasteRequested && menu.canPaste)
    {
        const auto& clip = std::get<BehaviorScriptClipboard>(m_clipboard);
        if (bs.instance && bs.started)
            bs.instance->OnDestroy();
        bs.scriptPath = clip.scriptPath;
        bs.behaviorName = clip.behaviorName;
        bs.serializedFields = clip.serializedFields;
        bs.instance.reset();
        bs.started = false;
        if (BehaviorRegistry::Get().Has(bs.behaviorName))
        {
            if (auto scriptSys = m_ecsRef->GetSystem<ScriptSystem>())
                scriptSys->InstantiateBehavior(entity);
        }
        s_changed = true;
        if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }

    if (menu.removeRequested)
    {
        m_ecsRef->RemoveComponent<BehaviorScript>(entity);
        s_changed = true;
        if (!m_ctxRef->IsPlaying() && m_ctxRef->scenePanelRef)
            m_ctxRef->scenePanelRef->MarkSceneAsDirty();
    }
}

void InspectorPanel::generateBehaviorStub(const std::string& path, const std::string& className)
{
    std::string hppPath = path + ".hpp";
    std::string cppPath = path + ".cpp";

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);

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
        hpp << "#include <Core/Behavior/Behavior.h>\n";
        hpp << "#include <Core/Components/Transform2D.h>\n";
        hpp << "#include <Core/Debug.h>\n\n";
        hpp << "class " << className << " : public Nova::Behavior\n";
        hpp << "{\n";
        hpp << "public:\n";
        hpp << "    float speed = 100.0f;\n";
        hpp << "    bool active = true;\n\n";
        hpp << "    const char* GetName() const override { return \"" << className << "\"; }\n\n";
        hpp << "    NOVA_FIELDS(\n";
        hpp << "        NOVA_FIELD(speed),\n";
        hpp << "        NOVA_FIELD(active)\n";
        hpp << "    )\n\n";
        hpp << "    void OnStart() override\n";
        hpp << "    {\n";
        hpp << "    }\n\n";
        hpp << "    void OnUpdate(float dt) override\n";
        hpp << "    {\n";
        hpp << "        if (!active) return;\n";
        hpp << "    }\n\n";
        hpp << "    void OnDestroy() override\n";
        hpp << "    {\n";
        hpp << "    }\n";
        hpp << "};\n";
    }

    std::ofstream cpp(cppPath);
    if (cpp.is_open())
    {
        cpp << "#include \"" << className << ".hpp\"\n";
        cpp << "#include <Core/Behavior/BehaviorRegistry.h>\n\n";
        cpp << "REGISTER_BEHAVIOR(" << className << ")\n";
    }

    Debug::LogInfo("[Editor] Generated behavior script: %s.hpp / %s.cpp", path.c_str(), path.c_str());
}
