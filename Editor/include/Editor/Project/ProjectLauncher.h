#pragma once
#include <Editor/Project/ProjectManager.h>
#include <functional>
#include <string>

namespace Nova::Editor
{
    /**
     * @brief Launcher UI for creating, opening, and managing recent projects.
     */
    class ProjectLauncher
    {
    public:
        /**
         * @brief Constructs the project launcher.
         */
        ProjectLauncher();
        /**
         * @brief Draws the project launcher UI.
         * @param pm Project manager providing project operations.
         * @param onOpen Callback invoked with a project path to open.
         * @param isOpening Whether a project open operation is in progress.
         */
        void Draw(ProjectManager& pm, const std::function<void(const std::string&)>& onOpen, bool isOpening = false);
        /**
         * @brief Sets an error message to display in the launcher.
         * @param e Error message text.
         */
        void SetError(const std::string& e) { m_error = e; }

    private:
        char m_name[64]      = "My Game";
        char m_location[512] = {};
        char m_openPath[512] = {};
        char m_search[128]   = {};
        
        int  m_sort         = 0;
        bool m_pinnedOnly   = false;
        bool m_openNewModal = false;

        std::string m_selected;
        std::string m_pendingDelete;
        std::string m_error;
        std::string m_pickRoot;

    };
}