#pragma once

#include "pot/state.h"

namespace pot
{
	struct Drop
	{
		std::string   key;  // wallet key, or empty for a piece of gear
		long long     count{ 1 };
		Item          item;
		std::uint64_t uid{ 0 };  // set once the engine has registered it; gold and soul gems have none
	};

	class LootRoller
	{
	public:
		LootRoller(const Content& a_content, const Settings& a_settings, const Catalogue& a_catalogue) :
			_content(a_content), _settings(a_settings), _catalogue(a_catalogue) {}

		/// What one enemy or container drops in an area of this level.
		[[nodiscard]] std::vector<Drop> Roll(std::string_view a_source, int a_areaLevel, Rng& a_rng, double a_rarityBonus = 0) const;
		/// One piece of gear. a_tier -1 picks a tier from the area level; an empty class picks any.
		[[nodiscard]] std::optional<Item> RollGear(int a_areaLevel, double a_rarityBonus, Rng& a_rng, int a_tier = -1, std::string_view a_class = {}, std::optional<Rarity> a_rarity = {}) const;
		/// Rolls modifiers onto a plain item, for example one the game itself placed.
		void MakeRarity(Item& a_item, Rarity a_rarity, Rng& a_rng) const;
		/// A plain item from a base.
		[[nodiscard]] Item Plain(const Base& a_base, int a_tier, int a_level) const;

		[[nodiscard]] int PickTier(int a_areaLevel, Rng& a_rng) const;

	private:
		[[nodiscard]] std::optional<Drop> RollCategory(const std::string& a_category, int a_areaLevel, double a_rarityBonus, Rng& a_rng) const;

		const Content&   _content;
		const Settings&  _settings;
		const Catalogue& _catalogue;
	};
}
