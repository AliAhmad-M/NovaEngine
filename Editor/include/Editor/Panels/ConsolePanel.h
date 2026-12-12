#pragma once
#include <imgui.h>
#include <Editor/Context.h>

namespace Nova::Editor
{
    /**
     * @brief Editor panel that displays engine log output.
     */
    class ConsolePanel
    {
    public:
        /**
         * @brief Constructs the console panel.
         * @param ctx Editor context shared across panels.
         */
        explicit ConsolePanel(EditorContext* ctx);
        
        /**
         * @brief Draws the console panel.
         */
        void Draw();

        /**
         * @brief Sets ImGui window flags used when drawing the panel.
         * @param flags ImGui window flags.
         */
        void SetWindowFlags(ImGuiWindowFlags flags) { m_windowFlags = flags; }

    private:
        EditorContext* m_ctx = nullptr;
        ImGuiWindowFlags m_windowFlags = 0;

        bool m_scrollToBottom = true;
        bool m_showLog = true;
        bool m_showInfo = true;
        bool m_showWarn = true;
        bool m_showError = true;

        bool   m_collapse = false;
        bool   m_autoScroll = true;
        int    m_selected = -1;
        size_t m_lastCount = 0;

        char m_filter[128] = {};
    };
}
