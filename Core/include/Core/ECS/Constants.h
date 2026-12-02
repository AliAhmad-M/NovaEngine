#pragma once
#include <limits>
#include <cstdint>

namespace Nova 
{
	constexpr std::uint32_t MAX_ENTITIES = std::numeric_limits<std::uint32_t>::max();
	constexpr std::uint8_t MAX_COMPONENTS = 32;

	constexpr uint32_t INVALID_ENTITY = MAX_ENTITIES;
	constexpr size_t MAX_PAGE_SIZE = 1024;
}