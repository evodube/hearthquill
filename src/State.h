#pragma once
// Everything the preview keeps in `state`, kept per save in the SKSE co-save (Serialization.cpp).
// Gold and materials are the player's real gold and vanilla items, not copies.
#include "Rules.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace hq
{
	struct Draft
	{
		std::uint32_t id = 0;
		std::string   title, author, text;   // text in Skyrim book markup, as the editor serialises it
		std::uint8_t  cover = 0, dye = 0;    // COVERS / DYES indices
	};

	struct Book : Draft
	{
		std::uint16_t pages = 1;   // page count from the preview's paginate(), sent by the UI when binding
		std::int16_t  slot = -1;   // pool index 0..249 (HQ_Book001..250)
	};

	struct Stack
	{
		std::uint32_t book = 0;
		rules::Grade  grade = rules::Grade::Good;
		std::int32_t  n = 0;
	};

	struct State
	{
		std::vector<Draft>                        drafts;
		std::vector<Book>                         library;
		std::vector<Stack>                        stock;     // printed copies waiting to be sold
		std::map<std::string, rules::TitleSales>  sales;     // per title: this week / ever
		std::int32_t                              xp = 0;    // reputation (starts at level 1)
		bool                                      pressOwned = false;
		RE::FormID                                pressRef = 0;
		float                                     weekStart = 0;   // GameDaysPassed when the market week began
		std::uint32_t                             nextId = 1;

		void Clear() { *this = State{}; }
		Book*  FindBook(std::uint32_t id);
		int    FreeSlot() const;
	};

	State& GetState();
}
