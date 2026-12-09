#pragma once
// The fixed pool of 250 BOOK forms in Hearthquill.esp (local IDs 0x800..0x8F9). Each bound book (the page's state.lib[i])
// owns one form; its title, cover model and value are written onto the form when bound and again after every load.
#include "State.h"

namespace hq::pool
{
	inline constexpr std::string_view kPlugin = "Hearthquill.esp";
	inline constexpr RE::FormID       kFirstBook = 0x800;
	inline constexpr RE::FormID       kPress = 0xA00;
	inline constexpr RE::FormID       kRoller = 0xA01, kAwl = 0xA02, kNeedle = 0xA03, kBrush = 0xA04;

	bool               Init();                                    // kDataLoaded
	RE::TESObjectBOOK* Form(int slot);
	const LibBook*     BookFor(const RE::TESObjectBOOK* form);    // null if not a bound pool book
	// which book and grade a pool form is (false if none): a book's own form is its Good copies (and the original)
	bool               Which(const RE::TESObjectBOOK* form, std::size_t& libIndex, rules::Grade& grade);
	RE::TESObjectBOOK* GradeForm(std::size_t libIndex, rules::Grade grade);   // null if it has none yet
	void               Apply(std::size_t libIndex);               // title, cover, value onto its form
	void               ApplyAll();                                // after load / revert / a reputation level
	const char*        CoverModel(std::uint8_t cover, std::uint8_t dye);
	void               SyncBookseller();                          // the price perk on the player, its level global
	void               JoinBooksellers(RE::Actor* merchant);      // a merchant who bought your books
}
