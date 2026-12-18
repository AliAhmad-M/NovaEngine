#include <Runtime/Scene/SceneManager.h>

using namespace Nova;

void SceneManager::ChangeScene(const std::string& path) 
{
    SceneLoader loader;
    if (!loader.Load(path))
    {
        Debug::LogError("Failed to load scene: %s", path.c_str());
        return;
    }
    m_currentScenePath = path;
}

void SceneManager::ApplyPendingScene() 
{
    if (m_pendingScene.empty()) return;

    std::string path = std::move(m_pendingScene);
    m_pendingScene.clear();
    ChangeScene(path);
}