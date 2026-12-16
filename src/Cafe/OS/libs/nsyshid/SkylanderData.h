// Copyright 2022 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
// The figure table was ported from Dolphin (Core/IOS/USB/Emulated/Skylanders/Skylander.cpp)

#pragma once

#include <map>

namespace nsyshid
{
	enum class SkylanderGame : uint8
	{
		SpyrosAdv,
		Giants,
		SwapForce,
		TrapTeam,
		Superchargers,
		COUNT
	};

	enum class SkylanderElement : uint8
	{
		Magic = 1,
		Fire,
		Air,
		Life,
		Undead,
		Earth,
		Water,
		Tech,
		Dark,
		Light,
		Other,
		COUNT
	};

	enum class SkylanderType : uint8
	{
		Skylander = 1,
		Giant,
		Swapper,
		TrapMaster,
		Mini,
		Item,
		Trophy,
		Vehicle,
		Trap,
		COUNT
	};

	struct SkylanderInfo
	{
		const char* name;
		SkylanderGame game;
		SkylanderElement element;
		SkylanderType type;
	};

	// maps {id, variant} to the known figures
	extern const std::map<std::pair<uint16, uint16>, SkylanderInfo> g_skylanderInfo;
} // namespace nsyshid
