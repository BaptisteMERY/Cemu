#include "SkylanderProgress.h"
#include "SkylanderData.h"

#include "util/crypto/aes128.h"

#include <openssl/evp.h>

// The format is documented at https://github.com/skylandersNFC/Docs/tree/master/Skylander_Format
// Games alternate between two copies of each data area. The sequence number tells which one is newer
namespace nsyshid
{
	constexpr size_t BLOCK_SIZE = 16;
	// total experience required for each level
	constexpr std::array<uint32, 20> LEVEL_EXPERIENCE{0, 1000, 2200, 3800, 6000, 9000, 13000, 18200, 24800, 33000, 42700, 53900, 66600, 80800, 96500, 113700, 132400, 152600, 174300, 197500};

	static bool HasLevel(const std::array<uint8, SKY_FIGURE_SIZE>& data)
	{
		const uint16 id = uint16(data[0x11]) << 8 | data[0x10];
		const uint16 variant = uint16(data[0x1D]) << 8 | data[0x1C];
		const auto info = g_skylanderInfo.find({id, variant});
		if (info == g_skylanderInfo.end())
			return false;
		switch (info->second.type)
		{
		case SkylanderType::Skylander:
		case SkylanderType::Giant:
		case SkylanderType::TrapMaster:
		case SkylanderType::Mini:
			return true;
		case SkylanderType::Swapper:
			return id >= 2000; // the progress is stored on the top half
		default:
			return false;
		}
	}

	static std::array<uint8, BLOCK_SIZE> DecryptBlock(const std::array<uint8, SKY_FIGURE_SIZE>& data, uint8 block)
	{
		std::array<uint8, BLOCK_SIZE> encrypted;
		std::copy_n(data.begin() + block * BLOCK_SIZE, BLOCK_SIZE, encrypted.begin());
		// blocks which were never written aren't encrypted
		if (std::all_of(encrypted.begin(), encrypted.end(), [](uint8 c) { return c == 0; }))
			return encrypted;

		// the key is the hash of the first two blocks, the block index and a constant
		constexpr std::string_view suffix = " Copyright (C) 2010 Activision. All Rights Reserved. ";
		std::array<uint8, 2 * BLOCK_SIZE + 1 + suffix.size()> keySource;
		std::copy_n(data.begin(), 2 * BLOCK_SIZE, keySource.begin());
		keySource[2 * BLOCK_SIZE] = block;
		std::copy(suffix.begin(), suffix.end(), keySource.begin() + 2 * BLOCK_SIZE + 1);
		std::array<uint8, 16> key;
		EVP_Digest(keySource.data(), keySource.size(), key.data(), nullptr, EVP_md5(), nullptr);

		std::array<uint8, BLOCK_SIZE> decrypted;
		AES128_ECB_decrypt(encrypted.data(), key.data(), decrypted.data());
		return decrypted;
	}

	static bool IsNewer(uint8 sequence, uint8 otherSequence)
	{
		return (sint8)(sequence - otherSequence) > 0; // the sequence number can overflow
	}

	template<size_t TSize>
	static uint32 ReadLE(const std::array<uint8, TSize>& data, size_t offset, size_t size)
	{
		uint32 value = 0;
		for (size_t i = 0; i < size; i++)
			value |= uint32(data[offset + i]) << (8 * i);
		return value;
	}

	std::optional<SkylanderProgress> GetSkylanderProgress(const std::array<uint8, SKY_FIGURE_SIZE>& data)
	{
		if (!HasLevel(data))
			return std::nullopt;

		constexpr std::array<uint8, BLOCK_SIZE> emptyBlock{};

		// gold and the experience up to level 10
		std::optional<std::array<uint8, BLOCK_SIZE>> mainArea;
		bool isDamaged = false;
		for (const uint8 block : {0x08, 0x24})
		{
			const auto area = DecryptBlock(data, block);
			if (area == emptyBlock)
				continue;
			auto checksumSource = area;
			checksumSource[0xE] = 0x05;
			checksumSource[0xF] = 0x00;
			if (g_skyportal.SkylanderCRC16(0xFFFF, checksumSource.data(), checksumSource.size()) != ReadLE(area, 0xE, 2))
				isDamaged = true;
			else if (!mainArea || IsNewer(area[9], (*mainArea)[9]))
				mainArea = area;
		}
		if (!mainArea)
		{
			if (isDamaged)
				return std::nullopt;
			mainArea = emptyBlock; // the figure hasn't been used yet
		}

		// the experience for higher levels, which were added by later games
		std::optional<std::array<uint8, 4 * BLOCK_SIZE>> extraArea;
		for (const uint8 firstBlock : {0x11, 0x2D})
		{
			std::array<uint8, 4 * BLOCK_SIZE> area;
			auto out = area.begin();
			for (const uint8 offset : {0, 1, 3, 4}) // the block in between contains access keys
			{
				const auto block = DecryptBlock(data, firstBlock + offset);
				out = std::copy(block.begin(), block.end(), out);
			}
			auto checksumSource = area;
			checksumSource[0] = 0x06;
			checksumSource[1] = 0x01;
			if (g_skyportal.SkylanderCRC16(0xFFFF, checksumSource.data(), checksumSource.size()) != ReadLE(area, 0, 2))
				continue;
			if (!extraArea || IsNewer(area[2], (*extraArea)[2]))
				extraArea = area;
		}

		uint64 experience = ReadLE(*mainArea, 0, 3);
		if (extraArea)
			experience += (uint64)ReadLE(*extraArea, 3, 2) + ReadLE(*extraArea, 8, 4);
		const auto level = std::upper_bound(LEVEL_EXPERIENCE.begin(), LEVEL_EXPERIENCE.end(), experience) - LEVEL_EXPERIENCE.begin();
		return SkylanderProgress{(uint8)level, (uint16)ReadLE(*mainArea, 3, 2)};
	}
} // namespace nsyshid
