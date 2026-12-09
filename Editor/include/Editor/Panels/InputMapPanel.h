#pragma once
#pragma once
#include <Editor/Context.h>
#include <Editor/Project/ProjectSettings.h>
#include <Platform/InputMap.h>
#include <imgui.h>
#include <string>
#include <vector>

namespace Nova::Editor
{
    /**
     * @brief Editor panel for viewing and editing project input bindings.
     */
    class InputMapPanel
    {
    public:
        /**
         * @brief Constructs the input map panel.
         * @param ctx Editor context shared across panels.
         */
        explicit InputMapPanel(EditorContext* ctx);
        /**
         * @brief Draws the input map panel.
         * @param open Whether the panel window remains open.
         */
        void Draw(bool& open);
        /**
         * @brief Reloads bindings from project settings.
         */
        void Reload();
        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

    private:
        /**
         * @brief Represents a single action-to-key binding entry.
         */
        struct BindingEntry
        {
            std::string action;
            int         glfwKey = GLFW_KEY_UNKNOWN;
            bool        isMouseButton = false;
        };

        /**
         * @brief Draws the panel toolbar.
         */
        void drawToolbar();
        /**
         * @brief Draws the list of configured bindings.
         */
        void drawBindingList();
        /**
         * @brief Draws the popup used to add a new binding.
         */
        void drawAddBindingPopup();
        /**
         * @brief Draws the popup used to edit an existing binding.
         */
        void drawEditBindingPopup();
        /**
         * @brief Pushes the current bindings into the runtime input map.
         */
        void pushToInputMap();
        /**
         * @brief Applies edited bindings to project settings and the runtime input map.
         */
        void applyBindings();
        /**
         * @brief Commits a binding change to the undo history.
         * @param before Binding list state before the change.
         */
        void commitChange(const std::vector<BindingEntry>& before);

        /**
         * @brief Gets a display name for a GLFW key code.
         * @param key GLFW key code.
         * @return Human-readable key name.
         */
        const char* glfwKeyName(int key) const;
        /**
         * @brief Converts a key name to a GLFW key code.
         * @param name Key name to convert.
         * @return Matching GLFW key code, or GLFW_KEY_UNKNOWN if not found.
         */
        int         nameToGlfwKey(const char* name) const;

        EditorContext* m_ctx = nullptr;
        ProjectSettings* m_settings = nullptr;
        ImGuiWindowFlags m_windowFlags = 0;
        InputMap* m_inputMap = nullptr;

        std::vector<BindingEntry> m_bindings;
        int     m_editingIndex = -1;
        bool    m_listeningKey = false;
        char    m_newAction[64] = {};
        int     m_selectedIndex = -1;

        // Available keys list for dropdown
        /**
         * @brief Maps a display key name to a GLFW key code.
         */
        struct KeyEntry { const char* name; int code; };
        static const KeyEntry s_keys[];

        bool    m_waitingForKey = false;
        bool    m_openAddPopup = false;
        bool    m_openEditPopup = false;
        char    m_filter[64] = {};

        int m_newKey = -1;
        int m_editKey = -1;
    };
}