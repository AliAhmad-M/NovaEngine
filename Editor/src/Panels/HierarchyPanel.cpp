#define _CRT_SECURE_NO_WARNINGS
#include <Editor/Panels/HierarchyPanel.h>
#include <Editor/Theme.h>
#include <Editor/EditorIcons.h>
#include <Core/Components.h>
#include <Graphics/Components.h>
#include <Physics/Components.h>
#include <World/Components.h>
#include <Editor/Panels/ScenePanel.h>
#include <Editor/Scene/Scene.h>
#include <Core/Services.h>
#include <imgui.h>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace Nova;
using namespace Nova::Editor;

// (entity id, parent id), in list order
using HierarchyState = std::vector<std::pair<EntityID, EntityID>>;

// Default cube icon for all entities in the hierarchy
static const char* entityIcon(EntityID)
{
    return ICON_FA_CUBE;
}

static HierarchyState captureHierarchy(Scene* scene)
{
    HierarchyState state;
    for (auto& e : scene->GetEntities())
        state.push_back({ e.id, e.parentId });
    return state;
}

static void restoreHierarchy(Scene* scene, const HierarchyState& state)
{
    auto& entities = scene->GetEntities();

    for (auto& [id, parent] : state)
        for (auto& e : entities)
            if (e.id == id && e.parentId != parent)
            {
                scene->SetParent(id, parent);
                break;
            }

    for (size_t i = 0; i < state.size() && i < entities.size(); ++i)
        for (size_t j = i; j < entities.size(); ++j)
            if (entities[j].id == state[i].first)
            {
                std::swap(entities[i], entities[j]);
                break;
            }
}

static void recordHierarchy(Context* ctx, Scene* scene,
    HierarchyState before)
{
    HierarchyState after = captureHierarchy(scene);
    if (before == after) return;

    ctx->history.Execute(std::make_unique<LambdaCommand>(
        [scene, after] { restoreHierarchy(scene, after); },
        [scene, before] { restoreHierarchy(scene, before); }));
}

static void setEntityName(Scene* scene, EntityID id, const std::string& name)
{
    for (auto& e : scene->GetEntities())
        if (e.id == id) e.name = name;
}

static std::string uniqueCopyName(Scene* scene, const std::string& original)
{
    // Strip a trailing " (number)" to get the base name
    std::string base = original;
    size_t open = base.rfind(" (");
    if (open != std::string::npos && base.back() == ')')
    {
        bool digits = base.size() > open + 3;
        for (size_t i = open + 2; i + 1 < base.size(); ++i)
            if (!std::isdigit((unsigned char)base[i])) digits = false;
        if (digits) base = base.substr(0, open);
    }

    for (int n = 1;; ++n)
    {
        std::string candidate = base + " (" + std::to_string(n) + ")";
        bool taken = false;
        for (auto& e : scene->GetEntities())
            if (e.name == candidate) { taken = true; break; }
        if (!taken) return candidate;
    }
}

class EntityCommand : public ICommand
{
public:
    // ids must be in the same order as the scene list
    EntityCommand(Context* ctx, ECS* ecs, Scene* scene,
        std::vector<EntityID> ids, bool isCreate)
        : m_ctx(ctx), m_ecs(ecs), m_scene(scene),
        m_ids(std::move(ids)), m_isCreate(isCreate) {}

    void Execute() override { if (m_isCreate) restore(); else remove(); }
    void Undo() override { if (m_isCreate) remove(); else restore(); }

private:
    struct Saved { SceneEntity node; size_t index; std::function<bool()> revive; };

    void remove()
    {
        auto& list = m_scene->GetEntities();
        m_saved.clear();
        for (size_t i = 0; i < list.size(); ++i)
            for (EntityID id : m_ids)
                if (list[i].id == id)
                    m_saved.push_back({ list[i], i, m_ecs->SnapshotEntity(id) });

        for (auto it = m_saved.rbegin(); it != m_saved.rend(); ++it)
        {
            const EntityID deletedId = it->node.id;
            m_ecs->DeleteEntity(deletedId);
            list.erase(list.begin() + it->index);
            auto& sel = m_ctx->selection;
            sel.erase(std::remove(sel.begin(), sel.end(), deletedId), sel.end());
            if (m_ctx->selectedEntity == static_cast<int>(deletedId))
                m_ctx->selectedEntity = sel.empty() ? -1 : static_cast<int>(sel.back());
        }
    }

    void restore()
    {
        auto& list = m_scene->GetEntities();
        for (auto& s : m_saved)
            if (s.revive())
                list.insert(list.begin() + std::min(s.index, list.size()), s.node);
        m_saved.clear(); // empty on the first run of a create
    }

    Context* m_ctx;
    ECS* m_ecs;
    Scene* m_scene;
    std::vector<EntityID> m_ids;
    std::vector<Saved> m_saved;
    bool m_isCreate;
};

HierarchyPanel::HierarchyPanel(Context* ctx) : m_ctxRef(ctx)
{
    m_ecsRef = Services::Fetch<ECS>();
}

void HierarchyPanel::drawSearchBar()
{
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 5.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, Theme::Sunken());
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, Theme::Raised());
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, Theme::RaisedHover());
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, Theme::TextDim());

    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##search", ICON_FA_MAGNIFYING_GLASS "  Search scene...",
        m_searchBuffer, sizeof(m_searchBuffer));

    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
}

void HierarchyPanel::Draw()
{
    ImGui::Begin(NOVA_WIN_HIERARCHY);

    syncSelection();

    if (m_ctxRef->activeSceneRef)
    {
        drawCreateButton();
        ImGui::Spacing();
        drawSearchBar();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        drawEntityList();
    }
    else
    {
        ImVec2 avail = ImGui::GetContentRegionAvail();
        float textH = ImGui::GetTextLineHeight() * 2.0f;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (avail.y - textH) * 0.4f);
        const char* msg = "No scene open";
        float textW = ImGui::CalcTextSize(msg).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - textW) * 0.5f);
        ImGui::TextDisabled("%s", msg);
    }

    processPending();

    if (m_ctxRef->activeSceneRef && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered())
    {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyShift)
        {
            m_ctxRef->ClearSelection();
            m_selectAnchor = NO_PARENT;
        }
        else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !m_ctxRef->HasSelection())
        {
            ImGui::OpenPopup("HierarchyContextMenu");
        }
    }

    drawContextMenu();

    ImGui::End();
}

void HierarchyPanel::createEntity(EntityID parentId)
{
    if (!m_ctxRef->activeSceneRef) return;

    EntityID newEntity = m_ecsRef->CreateEntity();

    char name[64];
    std::snprintf(name, sizeof(name), "Entity_%zu",
        m_ctxRef->activeSceneRef->GetEntities().size());

    m_ctxRef->activeSceneRef->AddEntity(newEntity, name, parentId);

    if (m_ctxRef->scenePanelRef)
        m_ctxRef->scenePanelRef->MarkSceneAsDirty();

    m_ctxRef->history.Execute(std::make_unique<EntityCommand>(
        m_ctxRef, m_ecsRef, m_ctxRef->activeSceneRef,
        std::vector<EntityID>{ newEntity }, true));
}

bool HierarchyPanel::isSelected(EntityID id) const
{
    return m_ctxRef->IsSelected(id);
}

void HierarchyPanel::selectOnly(EntityID id)
{
    m_ctxRef->SelectOnly(id, false);
    m_selectAnchor = id;
}

// Keeps the list valid when something else changes the selection (undo, tab switch, viewport)
void HierarchyPanel::syncSelection()
{
    auto& ctx = *m_ctxRef;
    Scene* scene = ctx.activeSceneRef;
    ctx.PruneSelection(scene);

    if (!scene || !ctx.HasSelection())
    {
        ctx.revealSelectionInHierarchy = false;
        m_expandAncestors.clear();
        m_scrollToEntity = INVALID_ENTITY;
        return;
    }

    const EntityID primary = ctx.PrimarySelected();
    if (m_selectAnchor == NO_PARENT || scene->FindEntity(m_selectAnchor) == nullptr)
        m_selectAnchor = primary;

    if (ctx.revealSelectionInHierarchy)
    {
        ctx.revealSelectionInHierarchy = false;
        m_selectAnchor = primary;
        m_expandAncestors.clear();
        m_scrollToEntity = primary;

        // Clear search filter if it would hide the newly picked entity from viewport
        if (m_searchBuffer[0] != '\0')
        {
            if (const SceneEntity* target = scene->FindEntity(primary))
            {
                std::string name = target->name;
                std::string search = m_searchBuffer;
                std::transform(name.begin(), name.end(), name.begin(), ::tolower);
                std::transform(search.begin(), search.end(), search.begin(), ::tolower);
                if (name.find(search) == std::string::npos)
                    m_searchBuffer[0] = '\0';
            }
        }

        // Collect all ancestor IDs so drawEntityNode expands every collapsed parent
        EntityID cur = primary;
        const size_t maxSteps = scene->GetEntities().size() + 1;
        for (size_t step = 0; step < maxSteps; ++step)
        {
            const SceneEntity* node = scene->FindEntity(cur);
            if (!node || node->parentId == NO_PARENT)
                break;
            m_expandAncestors.insert(node->parentId);
            cur = node->parentId;
        }
    }
}

void HierarchyPanel::handleClick(EntityID id)
{
    Scene* scene = m_ctxRef->activeSceneRef;
    const ImGuiIO& io = ImGui::GetIO();
    auto& sel = m_ctxRef->selection;

    if (io.KeyShift && m_selectAnchor != NO_PARENT && scene->FindEntity(m_selectAnchor))
    {
        // Range in tree order (collapsed children are included)
        std::vector<EntityID> order;
        std::function<void(EntityID)> walk = [&](EntityID parent)
            {
                for (auto& e : scene->GetEntities())
                    if (e.parentId == parent) { order.push_back(e.id); walk(e.id); }
            };
        walk(NO_PARENT);

        auto a = std::find(order.begin(), order.end(), m_selectAnchor);
        auto b = std::find(order.begin(), order.end(), id);
        if (a != order.end() && b != order.end())
        {
            if (a > b) std::swap(a, b);
            sel.assign(a, b + 1);
            m_ctxRef->selectedEntity = static_cast<int>(id);
            return;
        }
    }

    if (io.KeyCtrl)
    {
        m_ctxRef->ToggleSelection(id, false);
        m_selectAnchor = id;
        return;
    }

    selectOnly(id);
}

void HierarchyPanel::SelectAll()
{
    Scene* scene = m_ctxRef->activeSceneRef;
    if (!scene || scene->GetEntities().empty()) return;
    m_ctxRef->selection.clear();
    for (auto& e : scene->GetEntities()) m_ctxRef->selection.push_back(e.id);
    m_ctxRef->selectedEntity = static_cast<int>(m_ctxRef->selection.back());
}

// Selected entities that don't have a selected ancestor, in scene order
std::vector<EntityID> HierarchyPanel::topLevelSelection()
{
    std::vector<EntityID> out;
    Scene* scene = m_ctxRef->activeSceneRef;
    if (!scene) return out;

    for (auto& e : scene->GetEntities())
    {
        if (!isSelected(e.id)) continue;
        bool covered = false;
        for (EntityID s : m_ctxRef->selection)
            if (s != e.id && wouldCreateCycle(s, e.id)) { covered = true; break; }
        if (!covered) out.push_back(e.id);
    }
    return out;
}

void HierarchyPanel::deleteTrees(const std::vector<EntityID>& roots)
{
    Scene* scene = m_ctxRef->activeSceneRef;
    if (!scene || roots.empty()) return;

    std::vector<EntityID> ids;   // scene order, each root plus its descendants
    for (auto& e : scene->GetEntities())
        for (EntityID r : roots)
            if (e.id == r || wouldCreateCycle(r, e.id)) { ids.push_back(e.id); break; }
    if (ids.empty()) return;

    m_ctxRef->history.Execute(std::make_unique<EntityCommand>(
        m_ctxRef, m_ecsRef, scene, ids, false));
}

void HierarchyPanel::collectSubtree(EntityID id, int parentIdx, std::vector<ClipNode>& out)
{
    SceneEntity* node = m_ctxRef->activeSceneRef->FindEntity(id);
    if (!node) return;

    const int index = (int)out.size();
    out.push_back({ node->name, parentIdx, m_ecsRef->CaptureEntity(id), node->parentId });

    for (EntityID child : m_ctxRef->activeSceneRef->GetChildren(id))
        collectSubtree(child, index, out);
}

void HierarchyPanel::pasteNodes(const std::vector<ClipNode>& nodes, EntityID parent, bool keepParents)
{
    Scene* scene = m_ctxRef->activeSceneRef;
    if (!scene || nodes.empty()) return;

    std::vector<EntityID> ids, roots;
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        EntityID id = nodes[i].make();
        ids.push_back(id);

        EntityID p = (nodes[i].parent >= 0) ? ids[nodes[i].parent]
            : (keepParents ? nodes[i].srcParent : parent);

        std::string name = nodes[i].name;
        if (nodes[i].parent < 0)
        {
            name = uniqueCopyName(scene, name);
            roots.push_back(id);
        }

        scene->AddEntity(id, name, p);
        scene->SetParent(id, p);
    }

    m_ctxRef->history.Execute(std::make_unique<EntityCommand>(
        m_ctxRef, m_ecsRef, scene, ids, true));

    m_ctxRef->selection = roots;
    m_ctxRef->selectedEntity = static_cast<int>(roots.back());
    m_selectAnchor = roots.back();
    if (m_ctxRef->scenePanelRef)
        m_ctxRef->scenePanelRef->MarkSceneAsDirty();
}

void HierarchyPanel::CopySelected()
{
    if (!m_ctxRef->activeSceneRef || m_ctxRef->selection.empty()) return;
    m_clipboard.clear();
    for (EntityID id : topLevelSelection())
        collectSubtree(id, -1, m_clipboard);
}

void HierarchyPanel::Paste()
{
    pasteNodes(m_clipboard, NO_PARENT, false);   // top level, works across tabs
}

void HierarchyPanel::DuplicateSelected()
{
    if (!m_ctxRef->activeSceneRef || m_ctxRef->selection.empty()) return;
    std::vector<ClipNode> nodes;
    for (EntityID id : topLevelSelection())
        collectSubtree(id, -1, nodes);
    pasteNodes(nodes, NO_PARENT, true);          // each copy stays beside its original
}

void HierarchyPanel::deleteTree(EntityID id)
{
    deleteTrees({ id });
}

void HierarchyPanel::DeleteSelected()
{
    if (!m_ctxRef->activeSceneRef || m_ctxRef->selection.empty()) return;
    deleteTrees(m_ctxRef->selection);
    if (m_ctxRef->scenePanelRef)
        m_ctxRef->scenePanelRef->MarkSceneAsDirty();
}
void HierarchyPanel::drawCreateButton()
{
    if (!m_ctxRef->activeSceneRef) return;

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 5.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Raised());
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::RaisedHover());
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentFillActive());
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::Text());

    if (ImGui::Button(ICON_FA_PLUS "  Add Entity", ImVec2(-1.0f, 28.0f)))
        createEntity(NO_PARENT);

    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
}

void HierarchyPanel::drawEntityList()
{
    auto& entities = m_ctxRef->activeSceneRef->GetEntities();

    for (auto& node : entities)
    {
        if (node.parentId != NO_PARENT) continue;
        drawEntityNode(node, entities);
    }
}

void HierarchyPanel::drawEntityNode(SceneEntity& node, std::vector<SceneEntity>& entities)
{
    // Search filter
    if (m_searchBuffer[0] != '\0')
    {
        std::string name = node.name;
        std::string search = m_searchBuffer;
        std::transform(name.begin(), name.end(), name.begin(), ::tolower);
        std::transform(search.begin(), search.end(), search.begin(), ::tolower);
        if (name.find(search) == std::string::npos) return;
    }

    constexpr float rowH = 24.0f;
    constexpr float iconSize = 24.0f;
    constexpr float iconGap = 8.0f;
    constexpr float rounding = 4.0f;

    bool selected = isSelected(node.id);
    auto children = m_ctxRef->activeSceneRef->GetChildren(node.id);
    bool hasChildren = !children.empty();

    ImGui::PushID(static_cast<int>(node.id));

    ImVec2  rowMin = ImGui::GetCursorScreenPos();
    float   availWidth = ImGui::GetContentRegionAvail().x;
    ImVec2  rowMax = ImVec2(rowMin.x + availWidth, rowMin.y + rowH);

    bool hovered = ImGui::IsWindowHovered()
        && ImGui::IsRectVisible(rowMin, rowMax)
        && ImGui::IsMouseHoveringRect(rowMin, rowMax);

    // Row background
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (selected)
    {
        ImU32 accent = Theme::U32(Theme::Accent());
        ImU32 selBg = (accent & 0x00FFFFFFu) | 0x35000000u;   // ~20% alpha
        dl->AddRectFilled(rowMin, rowMax, selBg, rounding);
        dl->AddRectFilled(rowMin, ImVec2(rowMin.x + 3.0f, rowMax.y),
            accent, 2.0f, ImDrawFlags_RoundCornersLeft);
    }
    else if (hovered)
    {
        dl->AddRectFilled(rowMin, rowMax, IM_COL32(255, 255, 255, 20), rounding);
    }

    // Tree node
    ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 0, 0));

    ImGuiTreeNodeFlags treeFlags =
        ImGuiTreeNodeFlags_OpenOnArrow |
        ImGuiTreeNodeFlags_SpanAvailWidth |
        ImGuiTreeNodeFlags_FramePadding |
        ImGuiTreeNodeFlags_AllowOverlap;

    if (!hasChildren) treeFlags |= ImGuiTreeNodeFlags_Leaf;

    float padY = (rowH - ImGui::GetFontSize()) * 0.5f;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
        ImVec2(ImGui::GetStyle().FramePadding.x, padY));

    if (m_expandAncestors.erase(node.id) > 0)
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);

    bool open = ImGui::TreeNodeEx("##node", treeFlags);

    if (m_scrollToEntity == node.id)
    {
        ImGui::SetScrollHereY(0.5f);
        m_scrollToEntity = INVALID_ENTITY;
    }

    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    // Selection / interaction
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        const ImGuiIO& io = ImGui::GetIO();
        if (!io.KeyCtrl && !io.KeyShift && selected && m_ctxRef->selection.size() > 1)
            m_pendingCollapse = node.id;   // wait for release so a multi-drag still works
        else
            handleClick(node.id);
    }

    if (m_pendingCollapse == node.id && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
    {
        ImVec2 d = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 4.0f);
        if (d.x == 0.0f && d.y == 0.0f && ImGui::IsItemHovered())
            selectOnly(node.id);
        m_pendingCollapse = NO_PARENT;
    }

    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        m_renamingEntity = static_cast<int>(node.id);
        std::strncpy(m_renameBuffer, node.name.c_str(), sizeof(m_renameBuffer));
        m_renameBuffer[sizeof(m_renameBuffer) - 1] = '\0';
        m_renameFocus = true;
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !selected)
        selectOnly(node.id);

    // Drag source
    if (ImGui::BeginDragDropSource())
    {
        EntityID dragId = node.id;
        ImGui::SetDragDropPayload("ENTITY_ID", &dragId, sizeof(EntityID));
        ImGui::Text("Move: %s", node.name.c_str());
        ImGui::EndDragDropSource();
    }

    // Drop target
    if (ImGui::BeginDragDropTarget())
    {
        const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ENTITY_ID",
            ImGuiDragDropFlags_AcceptBeforeDelivery |
            ImGuiDragDropFlags_AcceptNoDrawDefaultRect);

        if (payload)
        {
            EntityID draggedId = *(const EntityID*)payload->Data;

            float t = (ImGui::GetMousePos().y - rowMin.y) / (rowMax.y - rowMin.y);
            DropZone zone = DropZone::Into;
            if (t < 0.25f)
                zone = DropZone::Before;
            else if (t > 0.75f && !(open && hasChildren))
                zone = DropZone::After;

            EntityID newParent = (zone == DropZone::Into) ? node.id : node.parentId;
            bool valid = draggedId != node.id && !wouldCreateCycle(draggedId, newParent);

            ImU32 col = valid ? Theme::U32(Theme::Accent()) : Theme::U32(Theme::Danger());
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            if (zone == DropZone::Into)
                fg->AddRect(rowMin, rowMax, col, rounding, 0, 2.0f);
            else
            {
                float y = (zone == DropZone::Before) ? rowMin.y : rowMax.y;
                fg->AddLine(ImVec2(rowMin.x, y), ImVec2(rowMax.x, y), col, 2.0f);
            }

            if (valid && payload->IsDelivery())
                m_pending = { PendingType::Move, draggedId, node.id, zone };
        }
        ImGui::EndDragDropTarget();
    }

    // Context menu
    if (ImGui::BeginPopupContextItem("EntityRowMenu"))
    {
        ImGui::TextDisabled("%s", node.name.c_str());
        ImGui::Separator();

        if (ImGui::MenuItem("Rename"))
        {
            m_renamingEntity = static_cast<int>(node.id);
            std::strncpy(m_renameBuffer, node.name.c_str(), sizeof(m_renameBuffer));
            m_renameBuffer[sizeof(m_renameBuffer) - 1] = '\0';
            m_renameFocus = true;
        }

        if (ImGui::MenuItem("Create Child Entity"))
        {
            m_pending = { PendingType::Create, node.id };
            m_pendingCreateParent = node.id;
        }

        if (node.parentId != NO_PARENT && ImGui::MenuItem("Unparent"))
        {
            // Dropped after its current parent's level on the next processPending()
            Scene* scene = m_ctxRef->activeSceneRef;
            auto before = captureHierarchy(scene);
            scene->SetParent(node.id, NO_PARENT);
            recordHierarchy(m_ctxRef, scene, before);
            if (m_ctxRef->scenePanelRef)
                m_ctxRef->scenePanelRef->MarkSceneAsDirty();
        }

        EntityID sibling;
        if (ImGui::MenuItem("Move Up", nullptr, false, findSibling(node.id, -1, sibling)))
            m_pending = { PendingType::Move, node.id, sibling, DropZone::Before };

        if (ImGui::MenuItem("Move Down", nullptr, false, findSibling(node.id, +1, sibling)))
            m_pending = { PendingType::Move, node.id, sibling, DropZone::After };

        if (ImGui::MenuItem("Copy", "Ctrl+C"))
        {
            if (!selected) selectOnly(node.id);
            CopySelected();
        }
        if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
        {
            if (!selected) selectOnly(node.id);
            m_duplicateRequested = true;   // done later so the list isn't modified while drawing
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Delete"))
            m_pending = { PendingType::Delete, node.id };

        ImGui::EndPopup();
    }

    // Icon + label
    float cy = (rowMin.y + rowMax.y) * 0.5f;
    float x = rowMin.x + ImGui::GetTreeNodeToLabelSpacing();

    ImU32 tint = selected ? Theme::U32(Theme::AccentText())
        : IM_COL32(150, 150, 160, 255);
    const char* icon = entityIcon(node.id);
    const ImVec2 iconTextSize = ImGui::CalcTextSize(icon);
    dl->AddText(ImVec2(x + (iconSize - iconTextSize.x) * 0.5f, cy - iconTextSize.y * 0.5f), tint, icon);
    x += iconSize + iconGap;

    if (m_renamingEntity == static_cast<int>(node.id))
    {
        ImVec2 next = ImGui::GetCursorScreenPos();

        // Fit inside the row so the panel never grows or scrolls sideways
        const float fieldW = std::max(40.0f, rowMax.x - x - 4.0f);
        ImGui::SetCursorScreenPos(ImVec2(x, rowMin.y));

        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f, padY));
        ImGui::SetNextItemWidth(fieldW);
        if (m_renameFocus)
        {
            ImGui::SetKeyboardFocusHere();
            m_renameFocus = false;
        }

        const bool committed = ImGui::InputText("##rename", m_renameBuffer, sizeof(m_renameBuffer),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        const bool deactivated = ImGui::IsItemDeactivated();   // must come right after InputText
        ImGui::PopStyleVar(2);

        if (committed)
        {
            Scene* scene = m_ctxRef->activeSceneRef;
            EntityID id = node.id;
            std::string oldName = node.name;
            std::string newName = m_renameBuffer;
            if (oldName != newName)
                m_ctxRef->history.Execute(std::make_unique<LambdaCommand>(
                    [scene, id, newName] { setEntityName(scene, id, newName); },
                    [scene, id, oldName] { setEntityName(scene, id, oldName); }));
            m_renamingEntity = -1;
            if (m_ctxRef->scenePanelRef)
                m_ctxRef->scenePanelRef->MarkSceneAsDirty();
            if (m_ctxRef->onSaveScene)
                m_ctxRef->onSaveScene();
        }
        else if (deactivated)
        {
            // Escape or a click anywhere else cancels without changing the name
            m_renamingEntity = -1;
        }

        ImGui::SetCursorScreenPos(next);
    }
    else
    {
        ImU32 textCol = selected ? IM_COL32(255, 255, 255, 255)
            : IM_COL32(210, 210, 215, 255);
        dl->AddText(ImVec2(x, cy - ImGui::GetFontSize() * 0.5f),
            textCol, node.name.c_str());
    }

    // Children
    if (open)
    {
        for (auto& child : entities)
            if (child.parentId == node.id)
                drawEntityNode(child, entities);
        ImGui::TreePop();
    }

    ImGui::PopID();
}

void HierarchyPanel::drawContextMenu()
{
    if (ImGui::BeginPopup("HierarchyContextMenu"))
    {
        if (ImGui::MenuItem("Create Empty Entity"))
            createEntity(NO_PARENT);
        if (ImGui::MenuItem("Paste", "Ctrl+V", false, !m_clipboard.empty()))
            Paste();
        ImGui::EndPopup();
    }
}

void HierarchyPanel::processPending()
{
    if (m_duplicateRequested)
    {
        m_duplicateRequested = false;
        DuplicateSelected();
    }

    if (m_pending.type == PendingType::None) return;

    PendingAction a = m_pending;
    m_pending = {};

    bool changed = false;

    switch (a.type)
    {
    case PendingType::Delete:
        if (isSelected(a.id)) DeleteSelected();
        else deleteTrees({ a.id });
        changed = true;
        break;

    case PendingType::Create:
        createEntity(a.id);
        break;

    case PendingType::Move:
    {
        Scene* scene = m_ctxRef->activeSceneRef;
        if (!scene) break;

        std::vector<EntityID> movers;
        if (isSelected(a.id)) movers = topLevelSelection();
        else movers = { a.id };

        movers.erase(std::remove_if(movers.begin(), movers.end(),
            [&](EntityID m) { return m == a.target || wouldCreateCycle(m, a.target); }),
            movers.end());
        if (a.zone == DropZone::After)
            std::reverse(movers.begin(), movers.end());   // keeps their order

        auto before = captureHierarchy(scene);
        for (EntityID m : movers)
        {
            PendingAction one = a;
            one.id = m;
            changed |= applyMove(one);
        }
        if (changed) recordHierarchy(m_ctxRef, scene, before);
        break;
    }

    default:
        break;
    }

    if (changed && m_ctxRef->scenePanelRef)
        m_ctxRef->scenePanelRef->MarkSceneAsDirty();
}

int HierarchyPanel::findIndex(EntityID id)
{
    auto& entities = m_ctxRef->activeSceneRef->GetEntities();
    for (int i = 0; i < (int)entities.size(); i++)
        if (entities[i].id == id) return i;
    return -1;
}

bool HierarchyPanel::wouldCreateCycle(EntityID id, EntityID newParent)
{
    if (newParent == NO_PARENT) return false;
    if (newParent == id) return true;

    auto& entities = m_ctxRef->activeSceneRef->GetEntities();
    EntityID cur = newParent;

    for (size_t steps = 0; steps <= entities.size(); ++steps)
    {
        if (cur == NO_PARENT) return false;
        if (cur == id) return true;

        int idx = findIndex(cur);
        if (idx < 0) return false;
        cur = entities[idx].parentId;
    }
    return true;
}

bool HierarchyPanel::findSibling(EntityID id, int dir, EntityID& out)
{
    auto& entities = m_ctxRef->activeSceneRef->GetEntities();
    int idx = findIndex(id);
    if (idx < 0) return false;

    EntityID parent = entities[idx].parentId;
    for (int i = idx + dir; i >= 0 && i < (int)entities.size(); i += dir)
    {
        if (entities[i].parentId == parent)
        {
            out = entities[i].id;
            return true;
        }
    }
    return false;
}

bool HierarchyPanel::applyMove(const PendingAction& m)
{
    Scene* scene = m_ctxRef->activeSceneRef;
    if (!scene || m.id == m.target) return false;

    if (m.zone == DropZone::Into)
    {
        if (wouldCreateCycle(m.id, m.target)) return false;
        scene->SetParent(m.id, m.target);
        return true;
    }

    auto& entities = scene->GetEntities();
    int targetIdx = findIndex(m.target);
    if (targetIdx < 0 || findIndex(m.id) < 0) return false;

    EntityID newParent = entities[targetIdx].parentId;
    if (wouldCreateCycle(m.id, newParent)) return false;

    if (entities[findIndex(m.id)].parentId != newParent)
        scene->SetParent(m.id, newParent);

    int from = findIndex(m.id);
    SceneEntity moved = std::move(entities[from]);
    entities.erase(entities.begin() + from);

    int to = findIndex(m.target);
    entities.insert(entities.begin() + (m.zone == DropZone::After ? to + 1 : to),
        std::move(moved));
    return true;
}

void HierarchyPanel::BeginRename()
{
    Scene* scene = m_ctxRef->activeSceneRef;
    if (!scene || m_ctxRef->selectedEntity == -1) return;

    SceneEntity* e = scene->FindEntity(static_cast<EntityID>(m_ctxRef->selectedEntity));
    if (!e) return;

    m_renamingEntity = static_cast<int>(e->id);
    std::strncpy(m_renameBuffer, e->name.c_str(), sizeof(m_renameBuffer));
    m_renameBuffer[sizeof(m_renameBuffer) - 1] = '\0';
    m_renameFocus = true;
}