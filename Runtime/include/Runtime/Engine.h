#pragma once

#include <Core/ECS/ECS.h>
#include <Core/Systems.h>
#include <Core/ThreadPool.h>
#include <Platform/Window.h>
#include <Platform/InputMap.h>
#include <Graphics/Renderer.h>
#include <Graphics/Systems.h>
#include <Physics/Systems.h>
#include <World/Systems.h>
#include <Runtime/Scene/SceneManager.h>
#include <Runtime/ContentLoader.h>
#include <Runtime/FrameProfiler.h>
#include <Runtime/Systems.h>

namespace Nova 
{
	/**
	 * @brief Coordinates engine initialization, update loop, and shutdown.
	 */
	class Engine
	{
	public:
		/**
		 * @brief Initializes the object.
		 * @return True on success, otherwise false.
		 */
		bool Init();

		/**
		 * @brief Updates the object state.
		 */
		void Update();

		/**
		 * @brief Executes the Close operation.
		 */
		void Close();

		/**
		 * @brief Updates transform/tilemap and renders the scene in Edit mode to targetFBO.
		 * @param targetFBO OpenGL framebuffer object ID.
		 * @param vpWidth Viewport width in pixels.
		 * @param vpHeight Viewport height in pixels.
		 */
		void UpdateEditMode(unsigned int targetFBO, int vpWidth, int vpHeight);

		/**
		 * @brief Steps (optional) and renders the game simulation inside an editor viewport FBO.
		 * @param targetFBO OpenGL framebuffer object ID.
		 * @param vpWidth Viewport width in pixels.
		 * @param vpHeight Viewport height in pixels.
		 * @param dt Frame delta time in seconds.
		 * @param stepSimulation True to advance physics, scripts, and camera; false for paused render only.
		 * @param allowInput True to poll/update InputMap for this frame.
		 */
		void UpdatePlayMode(unsigned int targetFBO, int vpWidth, int vpHeight,
			float dt, bool stepSimulation, bool allowInput);

		/**
		 * @brief Executes the ConfigureWindow operation.
		 * @param width Width value.
		 * @param height Height value.
		 * @param windowMode Window instance.
		 * @param resizable Whether the option is enabled.
		 * @param stretchMode Parameter value.
		 */
		void ConfigureWindow(int width, int height, int windowMode, bool resizable, int stretchMode);

		/**
		 * @brief Configures the logical game resolution and stretch mode used in Play-in-Editor
		 *        without resizing the host editor window.
		 */
		void SetGameViewportConfig(int baseWidth, int baseHeight, int stretchMode);

	private:
		/**
		 * @brief Executes the renderApplication operation.
		 */
		void renderApplication();

		/**
		 * @brief Executes the registerComponents operation.
		 */
		void registerComponents();

		/**
		 * @brief Executes the initializeSystems operation.
		 */
		void initializeSystems();

		ECS           m_ecs;
		ThreadPool	  m_threadPool;
		Window        m_window;
		InputMap      m_inputMap;
		Renderer      m_renderer;
		SceneManager  m_sceneManager;
		ContentLoader m_contentLoader;
		FrameProfiler m_frameProfiler;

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

