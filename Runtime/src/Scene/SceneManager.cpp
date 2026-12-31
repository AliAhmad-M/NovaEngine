#include <Runtime/Scene/SceneManager.h>
#include <Core/ECS/ECS.h>
#include <Core/Services.h>
#include <Core/Systems/ScriptSystem.h>

using namespace Nova;

void SceneManager::ChangeScene(const std::string& path) 
{
    if (ECS* ecs = Services::Fetch<ECS>())
    {
        if (auto scriptSys = ecs->GetSystem<ScriptSystem>())
            scriptSys->DestroyAllInstances();
    }

    std::vector<LoadedEntity> loaded;
    if (!m_loader.Load(path, &loaded))
    {
        Debug::LogError("Failed to load scene: %s", path.c_str());
        return;
    }
    m_currentScenePath = path;

    if (m_onSceneChanged)
        m_onSceneChanged(path, loaded);
}

void SceneManager::ApplyPendingScene() 
{
    if (m_pendingScene.empty()) return;

    std::string path = std::move(m_pendingScene);
    m_pendingScene.clear();
    ChangeScene(path);
}