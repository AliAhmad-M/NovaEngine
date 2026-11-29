#pragma once

#include <Core/ECS/ECS.h>
#include <Platform/Window.h>
#include <Platform/InputMap.h>
#include <Graphics/Renderer.h>
#include <Graphics/Components/Camera2D.h>
#include <Runtime/ContentLoader.h>
#include <Runtime/Scene/SceneManager.h>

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

		bool          m_running = true;
		float         m_deltaTime = 0;

		int           m_baseWidth = 1280;
		int           m_baseHeight = 720;
		int           m_stretchMode = 0; // 0 = Disabled, 1 = Stretch, 2 = Keep Aspect
	};
}

