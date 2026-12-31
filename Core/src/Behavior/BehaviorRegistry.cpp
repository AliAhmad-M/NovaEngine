#include <Core/Behavior/BehaviorRegistry.h>
#include <Core/Debug.h>
#include <algorithm>

using namespace Nova;

BehaviorRegistry* BehaviorRegistry::s_boundInstance = nullptr;

BehaviorRegistry& BehaviorRegistry::Local()
{
    static BehaviorRegistry instance;
    return instance;
}

BehaviorRegistry& BehaviorRegistry::Get()
{
    return s_boundInstance ? *s_boundInstance : Local();
}

void BehaviorRegistry::BindInstance(BehaviorRegistry* host)
{
    s_boundInstance = host;
}

void BehaviorRegistry::Register(const std::string& name, Factory factory)
{
    if (m_factories.count(name))
    {
        m_factories[name] = std::move(factory);
        return;
    }
    m_names.push_back(name);
    m_factories[name] = std::move(factory);
}

void BehaviorRegistry::Unregister(const std::string& name)
{
    auto it = m_factories.find(name);
    if (it != m_factories.end())
        m_factories.erase(it);

    m_names.erase(
        std::remove(m_names.begin(), m_names.end(), name),
        m_names.end());
}

bool BehaviorRegistry::Has(const std::string& name) const
{
    return m_factories.find(name) != m_factories.end();
}

std::unique_ptr<Behavior> BehaviorRegistry::Create(const std::string& name) const
{
    auto it = m_factories.find(name);
    if (it != m_factories.end())
        return it->second();

    Debug::LogError("Unknown behavior name: %s", name.c_str());
    return nullptr;
}

const std::vector<std::string>& BehaviorRegistry::GetNames() const
{
    return m_names;
}

std::vector<std::string> BehaviorRegistry::TransferTo(BehaviorRegistry& target)
{
    std::vector<std::string> transferred;
    transferred.reserve(m_names.size());

    for (const auto& name : m_names)
    {
        auto it = m_factories.find(name);
        if (it != m_factories.end())
        {
            target.Register(name, std::move(it->second));
            transferred.push_back(name);
        }
    }

    Clear();
    return transferred;
}

void BehaviorRegistry::Clear()
{
    m_factories.clear();
    m_names.clear();
}