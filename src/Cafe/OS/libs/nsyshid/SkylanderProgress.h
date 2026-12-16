#pragma once

#include "Skylander.h"

namespace nsyshid
{
	struct SkylanderProgress
	{
		uint8 level;
		uint16 gold;

		bool operator==(const SkylanderProgress&) const = default;
	};

	// Reads the progress which the games have stored on a figure
	// Returns an empty value for figures without a level, such as items and the bottom half of swappers, and for damaged data
	std::optional<SkylanderProgress> GetSkylanderProgress(const std::array<uint8, SKY_FIGURE_SIZE>& data);
} // namespace nsyshid
