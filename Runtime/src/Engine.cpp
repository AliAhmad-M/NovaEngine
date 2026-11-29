#include <Runtime/Engine.h>
#include <Core/Services.h>
#include <Core/Components.h>
#include <Core/Systems.h>
#include <Graphics/Components.h>
#include <Graphics/Systems.h>
#include <Physics/Components.h>
#include <Physics/Systems.h>
#include <World/Components.h>
#include <World/Systems.h>
#include <Runtime/Systems/TransformSystem2D.h>

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>

#include <algorithm>
#include <thread>

using namespace Nova;

bool Engine::Init()
{
    // Register services
    Services::Init();
    Services::Register(&m_ecs);
    Services::Register(&m_window);
    Services::Register(&m_renderer);
    Services::Register(&m_contentLoader);
    Services::Register(&m_inputMap);
    Services::Register(&m_sceneManager);

    // Create window
    if (!m_window.Init(1280, 720, "Nova Engine")) 
    {
        return false;
    }

    // Init renderer
    m_renderer.Init();

    // Setup ECS
    m_ecs.Init();
    registerComponents();
    initializeSystems();

    // Initialize Jolt physics
    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();

    return true;
}

void Engine::ConfigureWindow(int width, int height, int windowMode, bool resizable, int stretchMode)
{
    m_baseWidth = std::max(1, width);
    m_baseHeight = std::max(1, height);
    m_stretchMode = std::clamp(stretchMode, 0, 2);

    m_window.SetResizable(resizable);
    m_window.SetWindowMode(windowMode, m_baseWidth, m_baseHeight);
}

void Engine::renderApplication() 
{
    int fbW = m_window.GetWidth();
    int fbH = m_window.GetHeight();
    m_window.GetFramebufferSize(&fbW, &fbH);
    fbW = std::max(1, fbW);
    fbH = std::max(1, fbH);

    float projW = (float)m_window.GetWidth();
    float projH = (float)m_window.GetHeight();

    if (m_stretchMode == 1) // Stretch
    {
        glViewport(0, 0, fbW, fbH);
        projW = (float)m_baseWidth;
        projH = (float)m_baseHeight;
    }
    else if (m_stretchMode == 2) // Keep Aspect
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
    else // Disabled
    {
        glViewport(0, 0, fbW, fbH);
    }

    Matrix4x4 projection = Matrix4x4::CreateOrthographicOffCenter(
        0, projW, projH, 0, -100.0f, 100.0f);

    m_renderer.Begin(projection);
        m_ecs.GetSystem<SpriteSystem2D>()->Update();
    m_renderer.Flush();
}

void Engine::Update()
{
    const double targetFrameTime = 1.0 / 60.0;
    double lastTime = glfwGetTime();

    while (m_running) 
    {
        double currentTime = glfwGetTime();
        double frameStartTime = currentTime;
        m_deltaTime = (float)(currentTime - lastTime);
        lastTime = currentTime;

        if (m_deltaTime > 0.1) m_deltaTime = (float)targetFrameTime;

        m_window.PollEvents();
        if (m_window.ShouldClose()) m_running = false;

        m_inputMap.Update(m_window.GetNativeWindow());

        int fbW = 0, fbH = 0;
        m_window.GetFramebufferSize(&fbW, &fbH);
        if (fbW > 0 && fbH > 0)
            glViewport(0, 0, fbW, fbH);

        glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        
        m_ecs.GetSystem<ScriptSystem>()->Update(m_deltaTime);
		m_ecs.GetSystem<RigidBodySystem2D>()->Update(m_deltaTime);
		m_ecs.GetSystem<TransformSystem2D>()->Update();
		m_ecs.GetSystem<TilemapSystem2D>()->Update(); 
		m_ecs.GetSystem<TransformSystem2D>()->Update();
		m_ecs.GetSystem<CameraSystem2D>()->Update(m_deltaTime);

        renderApplication();

        m_window.SwapBuffers();

        while (glfwGetTime() < frameStartTime + targetFrameTime)
            std::this_thread::yield();
    }
}

void Engine::UpdateEditMode(unsigned int targetFBO, int vpWidth, int vpHeight)
{
    m_ecs.GetSystem<TransformSystem2D>()->Update();
    m_ecs.GetSystem<TilemapSystem2D>()->Update();
    m_ecs.GetSystem<TransformSystem2D>()->Update();

    // Render
    glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);
    glViewport(0, 0, vpWidth, vpHeight);
    glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Matrix4x4 projection = Matrix4x4::CreateOrthographicOffCenter(
        0.0f, (float)vpWidth, (float)vpHeight, 0.0f, -100.0f, 100.0f);

    m_renderer.Begin(projection);
    m_ecs.GetSystem<SpriteSystem2D>()->Update();
    m_renderer.Flush();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Engine::Close() 
{
    // Clear Jolt instance
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
    JPH::UnregisterTypes();

    // Clear the engine context
    m_ecs.DeleteAllEntities();
    m_contentLoader.Cleanup();
    m_window.Exit();
    Services::Shutdown();
}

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
    // Initialize hierarchy transform system (2D)
    m_ecs.RegisterSystem<TransformSystem2D>();
    m_ecs.AddComponentToSystem<Transform2D, TransformSystem2D>();
    m_ecs.AddComponentToSystem<WorldTransform2D, TransformSystem2D>();

    // Initialize behavior script system
    m_ecs.RegisterSystem<ScriptSystem>();
    m_ecs.AddComponentToSystem<BehaviorScript, ScriptSystem>();

    // Initialize sprite system (2D)
    m_ecs.RegisterSystem<SpriteSystem2D>();
    m_ecs.AddComponentToSystem<WorldTransform2D, SpriteSystem2D>();
    m_ecs.AddComponentToSystem<Sprite2D, SpriteSystem2D>();

	// Initialize camera system (2D)
	m_ecs.RegisterSystem<CameraSystem2D>();
	m_ecs.AddComponentToSystem<Camera2D, CameraSystem2D>();

    // Initialize physics system (2D)
    m_ecs.RegisterSystem<RigidBodySystem2D>();
    m_ecs.AddComponentToSystem<Transform2D, RigidBodySystem2D>();
    m_ecs.AddComponentToSystem<RigidBody2D, RigidBodySystem2D>();

	// Initialize tilemap system (2D)
	m_ecs.RegisterSystem<TilemapSystem2D>();
	m_ecs.AddComponentToSystem<Transform2D, TilemapSystem2D>();
	m_ecs.AddComponentToSystem<WorldTransform2D, TilemapSystem2D>();
	m_ecs.AddComponentToSystem<Tilemap2D, TilemapSystem2D>();
}
