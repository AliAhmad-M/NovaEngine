#pragma once
#include <Runtime/Scene/SceneLoader.h>
#include <Core/Debug.h>
#include <unordered_map>
#include <memory>
#include <string>

namespace Nova 
{
    /**
     * @brief Manages the active scene and scene transitions.
     */
    class SceneManager
    {
    public:
        /**
         * @brief Sets the current active game scene immediately.
         * @param path File path to the .json scene.
         */
        void ChangeScene(const std::string& path);

        /**
         * @brief Requests to set the current active game scene.
         * @param path File path to the .json scene.
         */
        void RequestSceneChange(const std::string& path) { m_pendingScene = path; }

        /**
         * @brief Reloads the current active game scene immediately.
         */
        void ReloadCurrentScene() { ChangeScene(m_currentScenePath); }

        /**
         * @brief Requests to reload the current active game scene.
         */
        void RequestReloadCurrentScene() { RequestSceneChange(m_currentScenePath); }

        /**
         * @brief Applies pending scene change at start of frame.
         */
        void ApplyPendingScene();

        /**
         * @brief Get the scene loader reference.
         * @return A pointer to the scene loader.
         */
        SceneLoader* GetLoader() { return &m_loader; }

    private:
        SceneLoader m_loader;
        std::string m_currentScenePath;
        std::string m_pendingScene;
    };
}