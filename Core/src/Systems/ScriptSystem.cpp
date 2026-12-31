#include <Core/Systems/ScriptSystem.h>
#include <Core/Behavior/BehaviorRegistry.h>
#include <Core/Services.h>
#include <Core/Components/BehaviorScript.h>

using namespace Nova;

ScriptSystem::ScriptSystem()
{
    m_ecsRef = Services::Fetch<ECS>();
}

void ScriptSystem::Update(float dt)
{
    if (entities.empty()) return;

    auto* behaviorSet = m_ecsRef->GetComponentSparseSet<BehaviorScript>();
    for (EntityID entity : entities)
    {
        BehaviorScript* bs = behaviorSet->GetData(entity);
        if (!bs || !bs->instance) continue;

        if (!bs->started)
        {
            bs->instance->m_ecsRef = m_ecsRef;
            bs->instance->m_entity = entity;
            bs->instance->OnStart();
            bs->started = true;
        }

        bs->instance->OnUpdate(dt);
    }
}

void ScriptSystem::OnEntityAdded(EntityID e)
{
    InstantiateBehavior(e);
}

bool ScriptSystem::InstantiateBehavior(EntityID e)
{
    BehaviorScript* bs = m_ecsRef->GetComponent<BehaviorScript>(e);
    if (!bs || bs->behaviorName.empty()) return false;

    if (!BehaviorRegistry::Get().Has(bs->behaviorName))
    {
        bs->instance.reset();
        bs->started = false;
        return false;
    }

    bs->instance = BehaviorRegistry::Get().Create(bs->behaviorName);
    bs->started = false;

    if (!bs->instance)
    {
        Debug::LogError("ScriptSystem: failed to create behavior '%s' (entity %u).",
            bs->behaviorName.c_str(), (unsigned)e);
        return false;
    }

    bs->instance->m_ecsRef = m_ecsRef;
    bs->instance->m_entity = e;
    bs->ApplyFields();
    return true;
}

void ScriptSystem::CaptureAllFields()
{
    if (entities.empty()) return;

    auto* behaviorSet = m_ecsRef->GetComponentSparseSet<BehaviorScript>();
    for (EntityID e : entities)
    {
        BehaviorScript* bs = behaviorSet->GetData(e);
        if (bs && bs->instance)
            bs->CaptureFields();
    }
}

void ScriptSystem::DestroyAllInstances()
{
    if (entities.empty()) return;

    auto* behaviorSet = m_ecsRef->GetComponentSparseSet<BehaviorScript>();
    for (EntityID e : entities)
    {
        BehaviorScript* bs = behaviorSet->GetData(e);
        if (!bs || !bs->instance) continue;

        if (bs->started)
            bs->instance->OnDestroy();
        bs->instance.reset();
        bs->started = false;
    }
}

void ScriptSystem::InstantiateAllBehaviors()
{
    if (entities.empty()) return;

    for (EntityID e : entities)
    {
        BehaviorScript* bs = m_ecsRef->GetComponent<BehaviorScript>(e);
        if (bs && !bs->instance && !bs->behaviorName.empty())
            InstantiateBehavior(e);
    }
}

void ScriptSystem::OnEntityRemoved(EntityID e)
{
    BehaviorScript* bs = m_ecsRef->GetComponent<BehaviorScript>(e);
    if (bs && bs->instance)
    {
        if (bs->started)
            bs->instance->OnDestroy();
        bs->instance.reset();
        bs->started = false;
    }
}

void ScriptSystem::OnAllEntitiesRemoved()
{
    DestroyAllInstances();
}