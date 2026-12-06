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
    class InputMapPanel
    {
    public:
        explicit InputMapPanel(EditorContext* ctx);
        void Draw(bool& open);
        void Reload();
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

    private:
        struct BindingEntry
        {
            std::string action;
            int         glfwKey = GLFW_KEY_UNKNOWN;
            bool        isMouseButton = false;
        };

        void drawToolbar();
        void drawBindingList();
        void drawAddBindingPopup();
        void drawEditBindingPopup();
        void pushToInputMap();
        void applyBindings();
        void commitChange(const std::vector<BindingEntry>& before);

        const char* glfwKeyName(int key) const;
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