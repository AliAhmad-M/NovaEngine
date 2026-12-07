#pragma once
#include <Core/ECS/ECS.h>
#include <Editor/Context.h>
#include <Graphics/Texture.h>
#include <Runtime/ContentLoader.h>
#include <string>
#include <imgui.h>

namespace Nova::Editor 
{
    class HierarchyPanel
    {
    public:
        explicit HierarchyPanel(EditorContext* ctx);

        void Draw();
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

        void CopySelected();
        void Paste();
        void DuplicateSelected();
        void DeleteSelected();
        void SelectAll();
        void BeginRename();

    private:
        int  m_renamingEntity = -1;
        char m_renameBuffer[128] = {};
        char m_searchBuffer[128] = {};
        EntityID m_pendingCreateParent = NO_PARENT;
        EntityID m_selectAnchor = NO_PARENT;
        EntityID m_pendingCollapse = NO_PARENT;

        void syncSelection();
        bool isSelected(EntityID id) const;
        void selectOnly(EntityID id);
        void handleClick(EntityID id);
        std::vector<EntityID> topLevelSelection();
        void deleteTrees(const std::vector<EntityID>& roots);


        void drawEntityList();
        void drawContextMenu();
        void drawCreateButton();
        void createEntity(EntityID parentId = NO_PARENT);
        void drawEntityNode(SceneEntity& node, std::vector<SceneEntity>& entities);
        void drawSearchBar();
        void processPending();

        enum class DropZone { Into, Before, After };
        enum class PendingType { None, Create, Delete, Move };

        bool m_renameFocus = false;

        struct PendingAction
        {
            PendingType type = PendingType::None;
            EntityID    id = 0;
            EntityID    target = 0;             // Move only
            DropZone    zone = DropZone::Into;  // Move only
        };

        struct ClipNode
        {
            std::string name;
            int parent;                        // index in the clipboard, -1 for a root
            std::function<EntityID()> make;
            EntityID srcParent = NO_PARENT;    // original parent (roots only)
        };

        void pasteNodes(const std::vector<ClipNode>& nodes, EntityID parent, bool keepParents);
        std::vector<ClipNode> m_clipboard;
        bool m_duplicateRequested = false;

        void collectSubtree(EntityID id, int parentIdx, std::vector<ClipNode>& out);
        void pasteNodes(const std::vector<ClipNode>& nodes, EntityID parent);
        void deleteTree(EntityID id);

        PendingAction m_pending;

        bool wouldCreateCycle(EntityID id, EntityID newParent);
        int  findIndex(EntityID id);
        bool findSibling(EntityID id, int dir, EntityID& out);
        bool applyMove(const PendingAction& m);

        EditorContext* m_ctxRef = nullptr;
        ImGuiWindowFlags m_windowFlags = 0;

        Texture* m_iconEntity;
        Texture* m_iconCamera;
        Texture* m_iconLight;

        ECS* m_ecsRef;
        ContentLoader* m_contentLoaderRef;
    };
}
