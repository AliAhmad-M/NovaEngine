#include <Graphics/Systems/CameraSystem2D.h>
#include <Core/Services.h>
#include <Core/Debug.h>
#include <Core/Components/WorldTransform2D.h>
#include <Graphics/Components/Camera2D.h>

using namespace Nova;

CameraSystem2D::CameraSystem2D() 
{
    m_windowRef = Services::Fetch<Window>();
    m_ecsRef = Services::Fetch<ECS>();
}

void CameraSystem2D::Update(float dt)
{
    (void)dt;

    if (entities.empty())
    {
        Services::Unregister<Camera2D>();
        return;
    }

    auto* cameraSet = m_ecsRef->GetComponentSparseSet<Camera2D>();
    auto* worldTransformSet = m_ecsRef->GetComponentSparseSet<WorldTransform2D>();

    int windowWidth = m_viewportOverrideW;
    int windowHeight = m_viewportOverrideH;
    if (windowWidth <= 0 || windowHeight <= 0)
        m_windowRef->GetSize(&windowWidth, &windowHeight);

    EntityID mainCamEntity = INVALID_ENTITY;

    // Find the first camera flagged as main
    for (EntityID e : entities)
    {
        Camera2D* c = cameraSet->GetData(e);
        if (c && c->isMain)
        {
            mainCamEntity = e;
            break;
        }
    }

    if (mainCamEntity == INVALID_ENTITY)
        mainCamEntity = *entities.begin();

    // Update and register / unregister
    if (mainCamEntity != INVALID_ENTITY)
    {
        Camera2D* c = cameraSet->GetData(mainCamEntity);

        // Update camera state before clamping offset
        c->SetViewportSize(windowWidth, windowHeight);

        if (WorldTransform2D* t = worldTransformSet->GetData(mainCamEntity))
            c->SetOffset(t->position);

        // Register this as main camera
        Services::Register<Camera2D>(c);
    }
    else
    {
        // No main camera entity at all
        Services::Unregister<Camera2D>();
    }
}