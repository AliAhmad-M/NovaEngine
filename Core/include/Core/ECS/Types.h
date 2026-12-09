#pragma once
#include <cstdint>
#include <bitset>
#include "Constants.h"

namespace Nova 
{
	/**
	 * @brief Unique identifier for an entity.
	 */
	using EntityID = uint32_t;

	/**
	 * @brief Unique identifier for a component type.
	 */
	using ComponentID = uint8_t;

	/**
	 * @brief Bitset describing which components are present on an entity.
	 */
	using Signature = std::bitset<MAX_COMPONENTS>;
}
