#include <Runtime/Engine.h>
#include <Core/Services.h>
#include <Core/Components.h>
#include <Graphics/Components.h>
#include <Physics/Components.h>
#include <World/Components.h>

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>

#include <algorithm>
#include <thread>

using namespace Nova;

void Engine::registerComponents()
{
    m_ecs.RegisterComponent<Transform2D>();
    m_ecs.RegisterComponent<Parent>();
    m_ecs.RegisterComponent<WorldTransform2D>();
    m_ecs.RegisterComponent<BehaviorScript>();
    m_ecs.RegisterComponent<Sprite2D>();
    m_ecs.RegisterComponent<RigidBody2D>();
    m_ecs.RegisterComponent<Tilemap2D>();
    m_ecs.RegisterComponent<Camera2D>();
}

void Engine::initializeSystems()
{
    m_ecs.RegisterSystem<TransformSystem2D>();
    m_ecs.AddComponentToSystem<Transform2D, TransformSystem2D>();
    m_ecs.AddComponentToSystem<WorldTransform2D, TransformSystem2D>();

    m_ecs.RegisterSystem<ScriptSystem>();
    m_ecs.AddComponentToSystem<BehaviorScript, ScriptSystem>();

    m_ecs.RegisterSystem<SpriteSystem2D>();
    m_ecs.AddComponentToSystem<WorldTransform2D, SpriteSystem2D>();
    m_ecs.AddComponentToSystem<Sprite2D, SpriteSystem2D>();

    m_ecs.RegisterSystem<CameraSystem2D>();
    m_ecs.AddComponentToSystem<Camera2D, CameraSystem2D>();

    m_ecs.RegisterSystem<RigidBodySystem2D>();
    m_ecs.AddComponentToSystem<Transform2D, RigidBodySystem2D>();
    m_ecs.AddComponentToSystem<RigidBody2D, RigidBodySystem2D>();

    m_ecs.RegisterSystem<TilemapSystem2D>();
    m_ecs.AddComponentToSystem<Transform2D, TilemapSystem2D>();
    m_ecs.AddComponentToSystem<WorldTransform2D, TilemapSystem2D>();
    m_ecs.AddComponentToSystem<Tilemap2D, TilemapSystem2D>();
}

void Engine::renderApplication()
{
    m_frameProfiler.BeginGpu();

    int fbW = m_window.GetWidth();
    int fbH = m_window.GetHeight();
    m_window.GetFramebufferSize(&fbW, &fbH);
    fbW = std::max(1, fbW);
    fbH = std::max(1, fbH);

    // Clear the whole framebuffer first so letterbox bars are cleared too
    glViewport(0, 0, fbW, fbH);
    glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    float projW = (float)m_window.GetWidth();
    float projH = (float)m_window.GetHeight();

    if (m_stretchMode == 1)
    {
        projW = (float)m_baseWidth;
        projH = (float)m_baseHeight;
    }
    else if (m_stretchMode == 2)
    {
        float scale = std::min((float)fbW / (float)m_baseWidth, (float)fbH / (float)m_baseHeight);
        int vpW = std::max(1, (int)(m_baseWidth * scale));
        int vpH = std::max(1, (int)(m_baseHeight * scale));
        int vpX = (fbW - vpW) / 2;
        int vpY = (fbH - vpH) / 2;
        glViewport(vpX, vpY, vpW, vpH);
        projW = (float)m_baseWidth;
        projH = (float)m_baseHeight;
    }

    Matrix4x4 projection = Matrix4x4::CreateOrthographicOffCenter(
        0, projW, projH, 0, -100.0f, 100.0f
    );

    m_spriteSystem2dRef->SetViewportSize(static_cast<int>(projW), static_cast<int>(projH));
    m_renderer.Begin(projection);
    m_spriteSystem2dRef->Update();
    m_scriptSystemRef->Update(m_deltaTime);
    m_renderer.Flush();
    m_frameProfiler.EndGpu();
}

bool Engine::Init()
{
    Services::Init();
    Services::Register(&m_ecs);
	Services::Register(&m_threadPool);
    Services::Register(&m_window);
    Services::Register(&m_renderer);
    Services::Register(&m_inputMap);
    Services::Register(&m_sceneManager);
    Services::Register(&m_contentLoader);
	Services::Register(&m_frameProfiler);

    if (!m_window.Init(1280, 720, "Nova Engine"))
        return false;

    glfwSwapInterval(0);

    m_renderer.Init();
    m_frameProfiler.Init();

    m_ecs.Init();
    registerComponents();
    initializeSystems();

	m_scriptSystemRef       = m_ecs.GetSystem<ScriptSystem>();
	m_spriteSystem2dRef     = m_ecs.GetSystem<SpriteSystem2D>();
	m_cameraSystem2dRef     = m_ecs.GetSystem<CameraSystem2D>();
    m_rigidBodySystem2dRef  = m_ecs.GetSystem<RigidBodySystem2D>();
	m_tilemapSystem2dRef    = m_ecs.GetSystem<TilemapSystem2D>();
	m_transformSystem2dRef  = m_ecs.GetSystem<TransformSystem2D>();

    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();

    return true;
}

void Engine::ConfigureWindow(int width, int height, int windowMode, bool resizable, int stretchMode)
{
    m_baseWidth     = std::max(1, width);
    m_baseHeight    = std::max(1, height);
    m_stretchMode   = std::clamp(stretchMode, 0, 2);

    m_window.SetResizable(resizable);
    m_window.SetWindowMode(windowMode, m_baseWidth, m_baseHeight);
}

void Engine::SetGameViewportConfig(int baseWidth, int baseHeight, int stretchMode)
{
    m_baseWidth   = std::max(1, baseWidth);
    m_baseHeight  = std::max(1, baseHeight);
    m_stretchMode = std::clamp(stretchMode, 0, 2);
}

void Engine::Update()
{
    double lastTime = glfwGetTime();

    while (m_running)
    {
        m_frameProfiler.BeginFrame();
        double currentTime = glfwGetTime();
        m_deltaTime = (float)(currentTime - lastTime);
        lastTime = currentTime;

        m_sceneManager.ApplyPendingScene();

        m_window.PollEvents();
        if (m_window.ShouldClose()) m_running = false;

        m_inputMap.Update(m_window.GetNativeWindow());

        m_rigidBodySystem2dRef->Update(m_deltaTime);
        m_transformSystem2dRef->Update();
        m_tilemapSystem2dRef->Update();
        m_cameraSystem2dRef->Update(m_deltaTime);

        renderApplication();
        m_frameProfiler.MarkSubmitDone();
        m_window.SwapBuffers();
    }
}

void Engine::UpdateEditMode(unsigned int targetFBO, int vpWidth, int vpHeight)
{
    m_cameraSystem2dRef->SetViewportOverride(0, 0);
    m_transformSystem2dRef->Update();
    m_tilemapSystem2dRef->Update();

    glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);
    glViewport(0, 0, vpWidth, vpHeight);
    glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Matrix4x4 projection = Matrix4x4::CreateOrthographicOffCenter(
        0.0f, (float)vpWidth, (float)vpHeight, 0.0f, -100.0f, 100.0f);

    m_spriteSystem2dRef->SetViewportSize(vpWidth, vpHeight);
    m_renderer.Begin(projection);
    m_spriteSystem2dRef->Update();
    m_renderer.Flush();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Engine::UpdatePlayMode(unsigned int targetFBO, int vpWidth, int vpHeight,
    float dt, bool stepSimulation, bool allowInput)
{
    m_deltaTime = dt;

    const int logicalW = std::max(1, m_baseWidth);
    const int logicalH = std::max(1, m_baseHeight);
    const float projW = static_cast<float>(logicalW);
    const float projH = static_cast<float>(logicalH);

    // Match the game's logical resolution for camera clamping & sprite culling
    m_cameraSystem2dRef->SetViewportOverride(logicalW, logicalH);

    if (stepSimulation)
    {
        m_sceneManager.ApplyPendingScene();

        if (allowInput)
            m_inputMap.Update(m_window.GetNativeWindow());
        else
            m_inputMap.ResetStates();

        m_rigidBodySystem2dRef->Update(dt);
        m_transformSystem2dRef->Update();
        m_tilemapSystem2dRef->Update();
        m_cameraSystem2dRef->Update(dt);
    }
    else
    {
        m_transformSystem2dRef->Update();
        m_tilemapSystem2dRef->Update();
        m_cameraSystem2dRef->Update(0.0f);
    }

    // Fit the logical game resolution cleanly inside the editor viewport FBO
    int drawX = 0;
    int drawY = 0;
    int drawW = std::max(1, vpWidth);
    int drawH = std::max(1, vpHeight);
    if (m_stretchMode != 1) // Preserve aspect ratio (fit-to-view with letterbox/pillarbox bars)
    {
        const float scale = std::min(
            static_cast<float>(drawW) / projW,
            static_cast<float>(drawH) / projH);
        drawW = std::max(1, static_cast<int>(projW * scale + 0.5f));
        drawH = std::max(1, static_cast<int>(projH * scale + 0.5f));
        drawX = (vpWidth - drawW) / 2;
        drawY = (vpHeight - drawH) / 2;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);

    // Clear entire FBO for letterbox/pillarbox bars
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, vpWidth, vpHeight);
    glClearColor(0.05f, 0.05f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Clear & render the fitted game viewport rect
    glEnable(GL_SCISSOR_TEST);
    glScissor(drawX, drawY, drawW, drawH);
    glViewport(drawX, drawY, drawW, drawH);
    glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Matrix4x4 projection = Matrix4x4::CreateOrthographicOffCenter(
        0.0f, projW, projH, 0.0f, -100.0f, 100.0f);

    m_spriteSystem2dRef->SetViewportSize(logicalW, logicalH);
    m_renderer.Begin(projection);
    m_spriteSystem2dRef->Update();
    if (stepSimulation)
        m_scriptSystemRef->Update(dt);
    m_renderer.Flush();

    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Engine::Close()
{
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
    JPH::UnregisterTypes();

    m_ecs.DeleteAllEntities();
    m_contentLoader.Cleanup();
    m_frameProfiler.Shutdown();
    m_renderer.Shutdown();
    m_window.Exit();
    Services::Shutdown();
}
