#pragma once
#include <Editor/Project/ProjectManager.h>
#include <Core/HostContext.h>
#include <filesystem>
#include <functional>
#include <future>
#include <string>
#include <vector>

namespace Nova::Editor
{
    /**
     * @brief Parsed compiler/linker diagnostic from a script build log.
     */
    struct CompileDiagnostic
    {
        std::string file;
        int         line = 0;
        int         column = 0;
        bool        isError = true;
        std::string message;
    };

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
         * @brief Loads the built script module for a project via shadow copy and binds host state.
         * @param p Project whose script module should be loaded.
         * @return True when the module was loaded and bound successfully.
         */
        bool Load(const ProjectInfo& p);
        /**
         * @brief Safely destroys behavior instances, unregisters DLL behaviors, unbinds host state, and frees the DLL.
         */
        void Unload();
        /**
         * @brief Checks whether a script module is loaded.
         * @return True when a module handle is active.
         */
        bool IsLoaded() const { return m_handle != nullptr; }

        /**
         * @brief Returns the list of behavior names registered by the currently loaded DLL.
         */
        const std::vector<std::string>& GetRegisteredBehaviors() const { return m_registered; }

        /**
         * @brief Generates a unique PDB suffix so rebuilds are never blocked by PDB file locks.
         */
        static std::string NextPdbSuffix();

        /**
         * @brief Parses MSVC compiler and linker error/warning lines from build output.
         */
        static std::vector<CompileDiagnostic> ParseBuildDiagnostics(const std::string& buildLog);

        /**
         * @brief Removes unlocked stale shadow-copied DLLs and unique PDBs.
         */
        static void CleanupStaleArtifacts(const ProjectInfo& p);

        // Destroy every live behavior here before FreeLibrary
        std::function<void()> onBeforeUnload;

    private:
        void ensureDllSearchPaths();

        void* m_handle = nullptr;
        Nova::GameCodeUnbindHostFn m_unbindFn = nullptr;
        std::filesystem::path m_loadedPath;
        std::vector<std::string> m_registered;
        std::future<int> m_build;
        std::string m_logPath;
        int m_loadCounter = 0;
        bool m_dllPathsConfigured = false;
    };
}