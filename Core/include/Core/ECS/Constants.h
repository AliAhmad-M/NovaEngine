#pragma once
#include <limits>
#include <cstdint>

namespace Nova 
{
	/**
	 * @brief Defines the maximum number of supported entities.
	 */
	constexpr std::uint32_t MAX_ENTITIES = std::numeric_limits<std::uint32_t>::max();

	/**
	 * @brief Defines the maximum number of supported component types.
	 */
	constexpr std::uint8_t MAX_COMPONENTS = 32;

	/**
	 * @brief Represents an invalid entity identifier.
	 */
	constexpr uint32_t INVALID_ENTITY = MAX_ENTITIES;

	/**
	 * @brief Defines the number of entity slots allocated per sparse-set page.
	 */
	constexpr size_t MAX_PAGE_SIZE = 1024;
}