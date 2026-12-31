#pragma once
#include <Core/ECS/ECS.h>
#include <Editor/Context.h>
#include <string>
#include <unordered_set>
#include <imgui.h>

namespace Nova::Editor
{
    /**
     * @brief Editor panel that displays and edits the scene entity hierarchy.
     */
    class HierarchyPanel
    {
    public:
        /**
         * @brief Constructs the hierarchy panel.
         * @param ctx Editor context shared across panels.
         */
        explicit HierarchyPanel(Context* ctx);

        /**
         * @brief Draws the hierarchy panel.
         */
        void Draw();

        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

        /**
         * @brief Copies the selected entities to the clipboard.
         */
        void CopySelected();
        
        /**
         * @brief Pastes clipboard entities into the scene.
         */
        void Paste();
        
        /**
         * @brief Duplicates the selected entities.
         */
        void DuplicateSelected();
        
        /**
         * @brief Deletes the selected entities.
         */
        void DeleteSelected();
        
        /**
         * @brief Selects all entities in the active scene.
         */
        void SelectAll();
        
        /**
         * @brief Begins renaming the primary selected entity.
         */
        void BeginRename();

    private:
        int  m_renamingEntity = -1;
        char m_renameBuffer[128] = {};
        char m_searchBuffer[128] = {};
        EntityID m_pendingCreateParent = NO_PARENT;
        EntityID m_selectAnchor = NO_PARENT;
        EntityID m_pendingCollapse = NO_PARENT;
        std::unordered_set<EntityID> m_expandAncestors;
        EntityID m_scrollToEntity = INVALID_ENTITY;

        /**
         * @brief Synchronizes internal selection state with the editor context.
         */
        void syncSelection();

        /**
         * @brief Checks whether an entity is currently selected.
         * @param id Entity identifier.
         * @return True if the entity is selected.
         */
        bool isSelected(EntityID id) const;

        /**
         * @brief Selects a single entity and clears other selections.
         * @param id Entity identifier to select.
         */
        void selectOnly(EntityID id);

        /**
         * @brief Handles selection input for an entity row.
         * @param id Entity identifier that was clicked.
         */
        void handleClick(EntityID id);

        /**
         * @brief Gets the top-level entities from the current selection.
         * @return Selected entities that are not descendants of another selected entity.
         */
        std::vector<EntityID> topLevelSelection();

        /**
         * @brief Deletes a set of entity trees.
         * @param roots Root entities to delete.
         */
        void deleteTrees(const std::vector<EntityID>& roots);

        /**
         * @brief Draws the entity list contents.
         */
        void drawEntityList();

        /**
         * @brief Draws the hierarchy context menu.
         */
        void drawContextMenu();

        /**
         * @brief Draws the entity creation button.
         */
        void drawCreateButton();

        /**
         * @brief Creates a new entity in the scene.
         * @param parentId Optional parent entity identifier.
         */
        void createEntity(EntityID parentId = NO_PARENT);

        /**
         * @brief Draws a single entity node and its children.
         * @param node Entity node to draw.
         * @param entities Scene entity list.
         */
        void drawEntityNode(SceneEntity& node, std::vector<SceneEntity>& entities);

        /**
         * @brief Draws the hierarchy search bar.
         */
        void drawSearchBar();

        /**
         * @brief Processes deferred hierarchy actions.
         */
        void processPending();

        /**
         * @brief Drop target zones used when reparenting entities.
         */
        enum class DropZone { Into, Before, After };

        /**
         * @brief Types of deferred hierarchy actions.
         */
        enum class PendingType { None, Create, Delete, Move };

        bool m_renameFocus = false;

        /**
         * @brief Describes a deferred hierarchy modification.
         */
        struct PendingAction
        {
            PendingType type = PendingType::None;
            EntityID    id = 0;
            EntityID    target = 0;             // Move only
            DropZone    zone = DropZone::Into;  // Move only
        };

        /**
         * @brief Serialized clipboard node used for copy/paste operations.
         */
        struct ClipNode
        {
            std::string name;
            int parent;                        // index in the clipboard, -1 for a root
            std::function<EntityID()> make;
            EntityID srcParent = NO_PARENT;    // original parent (roots only)
        };

        /**
         * @brief Pastes clipboard nodes into the scene hierarchy.
         * @param nodes Clipboard nodes to paste.
         * @param parent Parent entity for pasted roots.
         * @param keepParents Whether to preserve original parent relationships when possible.
         */
        void pasteNodes(const std::vector<ClipNode>& nodes, EntityID parent, bool keepParents);
        std::vector<ClipNode> m_clipboard;
        bool m_duplicateRequested = false;

        /**
         * @brief Collects an entity subtree into a clipboard node list.
         * @param id Root entity identifier.
         * @param parentIdx Parent index in the output list.
         * @param out Output clipboard node list.
         */
        void collectSubtree(EntityID id, int parentIdx, std::vector<ClipNode>& out);

        /**
         * @brief Paste Nodes.
         * @param nodes Parameter.
         * @param parent Parameter.
         */
        void pasteNodes(const std::vector<ClipNode>& nodes, EntityID parent);

        /**
         * @brief Delete Tree.
         * @param id Parameter.
         */
        void deleteTree(EntityID id);

        PendingAction m_pending;

        /**
         * @brief Checks whether reparenting would create a hierarchy cycle.
         * @param id Entity to move.
         * @param newParent Proposed parent entity.
         * @return True if the move would create a cycle.
         */
        bool wouldCreateCycle(EntityID id, EntityID newParent);

        /**
         * @brief Finds the index of an entity in the scene entity list.
         * @param id Entity identifier.
         * @return Index of the entity, or -1 if not found.
         */
        int  findIndex(EntityID id);

        /**
         * @brief Finds a sibling entity in a given direction.
         * @param id Entity identifier.
         * @param dir Direction to search (-1 for previous, 1 for next).
         * @param out Receives the sibling identifier on success.
         * @return True if a sibling was found.
         */
        bool findSibling(EntityID id, int dir, EntityID& out);

        /**
         * @brief Applies a pending move/reparent action.
         * @param m Pending move action.
         * @return True if the move was applied.
         */
        bool applyMove(const PendingAction& m);

        Context* m_ctxRef = nullptr;
        ImGuiWindowFlags m_windowFlags = 0;

        ECS* m_ecsRef = nullptr;
    };
}