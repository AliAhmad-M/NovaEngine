#pragma once
#include <unordered_set>
#include "Types.h"

namespace Nova 
{
	/**
	 * @brief Base interface for all systems with a set of entities.
	 */
	struct ISystem
	{
		std::unordered_set<EntityID> entities;

		/**
		 * @brief Updates the system.
		 * @param dt Time elapsed since the previous update in seconds.
		 */
		virtual void Update(float dt) = 0;
		/**
		 * @brief Handles an entity added to the system.
		 * @param e Entity that was added.
		 */
		virtual void OnEntityAdded(EntityID e) = 0;
		/**
		 * @brief Handles an entity removed from the system.
		 * @param e Entity that was removed.
		 */
		virtual void OnEntityRemoved(EntityID e) = 0;
		/**
		 * @brief Handles removal of all entities from the system.
		 */
		virtual void OnAllEntitiesRemoved() = 0;

	};
}
