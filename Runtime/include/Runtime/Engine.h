#pragma once

#include <Core/ECS/ECS.h>
#include <Core/Systems.h>
#include <Platform/Window.h>
#include <Platform/InputMap.h>
#include <Graphics/Renderer.h>
#include <Graphics/Systems.h>
#include <Physics/Systems.h>
#include <World/Systems.h>
#include <Runtime/ContentLoader.h>
#include <Runtime/Scene/SceneManager.h>
#include <Runtime/Systems.h>

namespace Nova 
{
	class Engine
	{
	public:
		bool Init();
		void Update();
		void Close();

		void UpdateEditMode(unsigned int targetFBO, int vpWidth, int vpHeight);
		void ConfigureWindow(int width, int height, int windowMode, bool resizable, int stretchMode);

	private:
		void renderApplication();
		void registerComponents();
		void initializeSystems();

		ECS           m_ecs;
		Window        m_window;
		InputMap      m_inputMap;
		Renderer      m_renderer;
		ContentLoader m_contentLoader;
		SceneManager  m_sceneManager;

		std::shared_ptr<ScriptSystem>		m_scriptSystemRef{};
		std::shared_ptr<SpriteSystem2D>		m_spriteSystem2dRef{};
		std::shared_ptr<CameraSystem2D>		m_cameraSystem2dRef{};
		std::shared_ptr<RigidBodySystem2D>	m_rigidBodySystem2dRef{};
		std::shared_ptr<TilemapSystem2D>	m_tilemapSystem2dRef{};
		std::shared_ptr<TransformSystem2D>  m_transformSystem2dRef{};

		bool          m_running = true;
		float         m_deltaTime = 0;

		int           m_baseWidth = 1280;
		int           m_baseHeight = 720;
		int           m_stretchMode = 0; // 0 = Disabled, 1 = Stretch, 2 = Keep Aspect
	};
}

