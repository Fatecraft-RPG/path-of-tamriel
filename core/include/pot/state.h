#pragma once

#include "pot/item.h"

namespace pot
{
	/// Two weapons and the skills that aren't on a weapon. The hand skills live on the items themselves.
	struct Loadout
	{
		std::uint64_t main{ 0 }, off{ 0 };
		std::string   power, middle;
		std::vector<std::string> always;               // always-on skills
		std::string              emptyMain, emptyOff;  // what a hand does while it holds nothing
		bool                     bare{ false };        // the main hand is empty on purpose, not just never filled
	};

	/// A stack of materials lying in the world. Picking it up adds it to the wallet.
	struct Bundle
	{
		std::string key;
		long long   count{ 1 };
	};

	/// Everything the mod keeps in the save file.
	struct State
	{
		static constexpr int kVersion = 1;

		std::uint64_t                               nextUid{ 1 };
		std::map<std::uint64_t, Item>               items;
		std::map<std::uint64_t, Bundle>             bundles;
		/// Stackable things by key: "currency:<id>:<tier>", "currency:<id>" (no tiers), "shard:<modifier>:<tier>",
		/// "augment:<id>:<tier>", "scrap:<tier>", "tome:<level>", "soulgem:<grade>", "gold".
		std::map<std::string, long long, std::less<>> wallet;
		std::map<std::string, int, std::less<>>       skills;    // owned skills by level
		std::map<std::string, int, std::less<>>       supports;  // owned supports by soul gem grade
		std::vector<Loadout>                          loadouts;
		int                                           active{ 0 };
		Rng                                           craftRng, lootRng;

		[[nodiscard]] long long Count(std::string_view a_key) const;
		void                    Add(const std::string& a_key, long long a_count);
		Item&                   NewItem();

		[[nodiscard]] Json   ToJson() const;
		[[nodiscard]] static State FromJson(const Json& a_json);
	};

	/// What the rules need to know about the player character.
	struct Character
	{
		int                                        level{ 1 };
		std::map<std::string, double, std::less<>> skills;

		[[nodiscard]] double Skill(std::string_view a_id) const;
	};

	/// The items the loaded game can hand out. A base with dropWeight 0 is known but never drops.
	class Catalogue
	{
	public:
		void                                   Set(std::vector<Base> a_bases);
		[[nodiscard]] const Base*              Find(std::string_view a_key) const;
		[[nodiscard]] const Base*              InFamily(std::string_view a_family, int a_tier) const;
		[[nodiscard]] const std::vector<Base>& All() const { return _bases; }

	private:
		std::vector<Base>                               _bases;
		std::map<std::string, std::size_t, std::less<>> _index;
	};

	/// Some gear has no model in every tier. This adds the missing tiers with the nearest worse model, under a key that
	/// ends in "@<tier>", so every class can drop and be reforged in all ten.
	void FillTierGaps(std::vector<Base>& a_bases, const Content& a_content);

	/// A wallet key split into its parts.
	struct Key
	{
		std::string kind, id;
		int         tier{ -1 };  // tier, level or grade; -1 if the key has none
	};
	[[nodiscard]] Key         ParseKey(std::string_view a_key);
	[[nodiscard]] std::string MakeKey(std::string_view a_kind, std::string_view a_id, int a_tier = -1);
	[[nodiscard]] std::string KeyName(std::string_view a_key, const Content& a_content);
}
