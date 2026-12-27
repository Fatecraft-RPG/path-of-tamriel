#pragma once

#include "pot/content.h"

namespace pot
{
	enum class Rarity
	{
		Normal,
		Magic,
		Rare,
		Unique
	};

	[[nodiscard]] const char* ToString(Rarity a_rarity);
	[[nodiscard]] Rarity      RarityFrom(std::string_view a_text);

	struct ModRoll
	{
		std::string id;
		int         tier{ 9 };
		double      value{ 0 };
		bool        beyond{ false };  // added by the final craft, so it doesn't use up a normal place
	};

	struct Socket
	{
		std::string augment;  // empty unless an augment fills it
		int         tier{ 9 };
	};

	/// What one loadout puts on an item. A two-handed weapon also carries the off-hand skill.
	struct Setup
	{
		std::string              skill, offSkill;
		std::vector<std::string> supports;  // support ids by socket; empty where there is none
	};

	struct Item
	{
		std::uint64_t        uid{ 0 };
		std::string          base;  // Base::key
		std::string          name;  // name of the base
		std::string          cls;   // item class id
		std::string          title;  // rolled name of a Rare
		std::string          unique;
		std::string          fate;  // outcome id of the final craft
		int                  tier{ 9 }, level{ 1 }, temper{ 0 };
		Rarity               rarity{ Rarity::Normal };
		bool                 locked{ false };
		std::vector<ModRoll> mods;
		std::vector<Socket>  sockets;
		std::vector<Setup>   setups;
	};

	void from_json(const Json& a_json, Item& a_item);
	void to_json(Json& a_json, const Item& a_item);

	/// How many modifiers one side of an item can hold at its rarity.
	[[nodiscard]] int         SideLimit(const Item& a_item, const Settings& a_settings);
	[[nodiscard]] int         SideCount(const Item& a_item, bool a_prefix, const Content& a_content);
	[[nodiscard]] bool        HasRoom(const Item& a_item, bool a_prefix, const Content& a_content, const Settings& a_settings);
	[[nodiscard]] bool        Fits(const Modifier& a_modifier, const ItemClass& a_class);
	[[nodiscard]] int         MaxSockets(const ItemClass& a_class, const Settings& a_settings);
	[[nodiscard]] std::string DisplayName(const Item& a_item, const Content& a_content);
	[[nodiscard]] std::string ModText(const ModRoll& a_roll, const Content& a_content);

	struct Window
	{
		int best{ 9 }, worst{ 9 };
	};

	struct Candidate
	{
		const Modifier* modifier{ nullptr };
		int             tier{ 9 };
		double          percent{ 0 };
	};

	/// Every modifier and tier the next random roll could give, with exact chances. This is what the roll itself uses.
	[[nodiscard]] std::vector<Candidate> Candidates(const Item& a_item, Window a_window, const Content& a_content, const Settings& a_settings, bool a_ignoreRoom = false);
	/// Adds one random modifier. Returns false, changing nothing, if none fits.
	bool AddRandom(Item& a_item, Window a_window, const Content& a_content, const Settings& a_settings, Rng& a_rng, bool a_ignoreRoom = false);
	[[nodiscard]] double RollValue(const Modifier& a_modifier, int a_tier, Rng& a_rng);
	[[nodiscard]] std::string RareTitle(const Content& a_content, const ItemClass& a_class, Rng& a_rng);
}
