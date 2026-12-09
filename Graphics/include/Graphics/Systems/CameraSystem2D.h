#pragma once
#include <Core/ECS/ISystem.h>
#include <Core/ECS/ECS.h>
#include <Platform/Window.h>

namespace Nova 
{
	/**
	 * @brief Updates active 2D camera projection and viewport state.
	 */
	struct CameraSystem2D : public ISystem
	{
/**
 * @brief Executes the CameraSystem2D operation.
 * @return Result value.
 */
		CameraSystem2D();
		/**
		 * @brief Updates the object state.
		 * @param dt Time elapsed since the last update in seconds.
		 */
		void Update(float dt = 0.0f) override;
		void OnEntityAdded(EntityID e)	override {}
		void OnEntityRemoved(EntityID e) override {}
		void OnAllEntitiesRemoved() override {}

	private:
		Window* m_windowRef;
		ECS* m_ecsRef;
	};
}
