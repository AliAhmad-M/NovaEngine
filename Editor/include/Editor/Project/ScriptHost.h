#pragma once
#include <Editor/Project/ProjectManager.h>
#include <functional>
#include <future>
#include <string>
#include <vector>

namespace Nova::Editor
{
    /**
     * @brief Builds and loads project script modules for editor/runtime use.
     */
    class ScriptHost
    {
    public:
        ~ScriptHost() { Unload(); }

        /**
         * @brief Starts an asynchronous script build for a project.
         * @param p Project to build.
         */
        void BuildAsync(const ProjectInfo& p);
        /**
         * @brief Checks whether a build is currently in progress.
         * @return True when a build future is active.
         */
        bool IsBuilding() const { return m_build.valid(); }
        /**
         * @brief Polls the active build for completion.
         * @param log Receives build log output.
         * @param ok Receives whether the build succeeded.
         * @return True when the build finished during this poll.
         */
        bool PollBuild(std::string& log, bool& ok);

        /**
         * @brief Loads the built script module for a project.
         * @param p Project whose script module should be loaded.
         * @return True when the module was loaded successfully.
         */
        bool Load(const ProjectInfo& p);
        /**
         * @brief Unloads the currently loaded script module.
         */
        void Unload();
        /**
         * @brief Checks whether a script module is loaded.
         * @return True when a module handle is active.
         */
        bool IsLoaded() const { return m_handle != nullptr; }

        // Destroy every live behavior here
        std::function<void()> onBeforeUnload;

    private:
        void* m_handle = nullptr;
        std::vector<std::string> m_registered;
        std::future<int> m_build;
        std::string m_logPath;
        int m_loadCounter = 0;
    };
}