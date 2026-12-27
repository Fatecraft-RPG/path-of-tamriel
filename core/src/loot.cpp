#include "pot/loot.h"

#include <algorithm>
#include <cmath>

namespace pot
{
	int LootRoller::PickTier(int a_areaLevel, Rng& a_rng) const
	{
		const int           best = _content.TierForLevel(a_areaLevel);
		const double        falloff = _settings.Num("loot.tierFalloff") / 100.0;
		std::vector<double> weights;
		double              weight = 1;
		for (int tier = best; tier <= std::min(kWorstTier, best + _settings.Int("loot.tiersBelow")); ++tier, weight *= falloff)
			weights.push_back(weight);
		return best + std::max(0, a_rng.Weighted(weights));
	}

	Item LootRoller::Plain(const Base& a_base, int a_tier, int a_level) const
	{
		Item item;
		item.base = a_base.key;
		item.name = a_base.name;
		item.cls = a_base.cls;
		item.tier = a_base.tier >= 0 ? a_base.tier : a_tier;
		item.level = a_level;
		return item;
	}

	void LootRoller::MakeRarity(Item& a_item, Rarity a_rarity, Rng& a_rng) const
	{
		const auto* cls = _content.classes.Find(a_item.cls);
		if (!cls || a_rarity == Rarity::Normal || a_rarity == Rarity::Unique)
			return;
		a_item.rarity = a_rarity;
		const bool   magic = a_rarity == Rarity::Magic;
		const int    count = magic ? a_rng.Between(_settings.Int("loot.magicModsMin"), _settings.Int("loot.magicModsMax")) :
		                             a_rng.Between(_settings.Int("loot.rareModsMin"), _settings.Int("loot.rareModsMax"));
		const Window window{ _content.tiers[a_item.tier].windowBest, _content.tiers[a_item.tier].windowWorst };
		for (int i = 0; i < count; ++i)
			AddRandom(a_item, window, _content, _settings, a_rng);
		if (!magic)
			a_item.title = RareTitle(_content, *cls, a_rng);
	}

	std::optional<Item> LootRoller::RollGear(int a_areaLevel, double a_rarityBonus, Rng& a_rng, int a_tier, std::string_view a_class, std::optional<Rarity> a_rarity) const
	{
		const int wanted = a_tier >= 0 ? a_tier : PickTier(a_areaLevel, a_rng);

		// Pick the class first, then one of its bases, so a class with many models isn't more common.
		std::map<std::string, std::vector<const Base*>> byClass;
		for (const auto& base : _catalogue.All())
			if (base.dropWeight > 0 && (base.tier == wanted || base.tier < 0) && (a_class.empty() || base.cls == a_class))
				byClass[base.cls].push_back(&base);
		std::vector<double>                          weights;
		std::vector<const std::vector<const Base*>*> pools;
		for (const auto& [id, pool] : byClass) {
			const auto* cls = _content.classes.Find(id);
			weights.push_back(cls ? cls->dropWeight : 0);
			pools.push_back(&pool);
		}
		const int picked = a_rng.Weighted(weights);
		if (picked < 0)
			return std::nullopt;
		const auto&         pool = *pools[static_cast<std::size_t>(picked)];
		std::vector<double> baseWeights;
		for (const auto* base : pool)
			baseWeights.push_back(base->dropWeight);
		const auto& base = *pool[static_cast<std::size_t>(a_rng.Weighted(baseWeights))];

		Item item = Plain(base, wanted, a_areaLevel);

		Rarity rarity = Rarity::Normal;
		if (a_rarity) {
			rarity = *a_rarity;
		} else {
			const double bonus = std::max(0.0, 1.0 + (a_rarityBonus + _settings.Num("loot.rarityBonus")) / 100.0);
			const int    r = a_rng.Weighted({ _settings.Num("loot.normalWeight"), _settings.Num("loot.magicWeight") * bonus, _settings.Num("loot.rareWeight") * bonus });
			rarity = r == 2 ? Rarity::Rare : r == 1 ? Rarity::Magic : Rarity::Normal;
		}
		MakeRarity(item, rarity, a_rng);

		const auto& cls = *_content.classes.Find(item.cls);
		const int   max = std::min(MaxSockets(cls, _settings), _settings.Int("loot.socketsMax"));
		if (max > 0) {
			for (int i = 0; i < max && a_rng.Chance(_settings.Num("loot.socketChance")); ++i)
				item.sockets.push_back({});
		}
		return item;
	}

	std::optional<Drop> LootRoller::RollCategory(const std::string& a_category, int a_areaLevel, double a_rarityBonus, Rng& a_rng) const
	{
		const auto pick = [&](const auto& a_entries, auto&& a_weight) -> decltype(&*a_entries.begin()) {
			std::vector<double> weights;
			for (const auto& entry : a_entries)
				weights.push_back(a_weight(entry));
			const int i = a_rng.Weighted(weights);
			return i < 0 ? nullptr : &a_entries[static_cast<std::size_t>(i)];
		};

		if (a_category == "gear") {
			auto item = RollGear(a_areaLevel, a_rarityBonus, a_rng);
			if (!item)
				return std::nullopt;
			return Drop{ "", 1, std::move(*item) };
		}
		if (a_category == "currency") {
			const auto* currency = pick(_content.currencies.All(), [](const Currency& c) { return c.enabled ? c.dropWeight : 0.0; });
			if (!currency)
				return std::nullopt;
			return Drop{ MakeKey("currency", currency->id, currency->tiered ? PickTier(a_areaLevel, a_rng) : -1), 1, {} };
		}
		if (a_category == "shard") {
			const int   tier = PickTier(a_areaLevel, a_rng);
			const auto* modifier = pick(_content.modifiers.All(), [&](const Modifier& m) { return m.HasShard() && m.tiers[tier] ? m.weight : 0.0; });
			if (!modifier)
				return std::nullopt;
			return Drop{ MakeKey("shard", modifier->id, tier), 1, {} };
		}
		if (a_category == "augment") {
			const auto* augment = pick(_content.augments.All(), [](const Augment& a) { return a.enabled ? a.dropWeight : 0.0; });
			if (!augment)
				return std::nullopt;
			return Drop{ MakeKey("augment", augment->id, PickTier(a_areaLevel, a_rng)), 1, {} };
		}
		if (a_category == "scrap")
			return Drop{ MakeKey("scrap", "", PickTier(a_areaLevel, a_rng)), a_rng.Between(_settings.Int("loot.scrapMin"), _settings.Int("loot.scrapMax")), {} };
		if (a_category == "tome") {
			const int max = _settings.Int("skills.maxLevel");
			const int best = std::clamp(1 + static_cast<int>(a_areaLevel * (max - 1) / std::max(1.0, _settings.Num("loot.tomeTopLevel"))), 1, max);
			return Drop{ MakeKey("tome", "", std::max(1, best - a_rng.Between(0, _settings.Int("loot.tomeSpread")))), 1, {} };
		}
		if (a_category == "soulgem") {
			const int   top = 1 + static_cast<int>(a_areaLevel / std::max(1.0, _settings.Num("loot.levelsPerSoulGem")));
			const auto* gem = pick(_content.soulGems.All(), [&](const SoulGem& g) { return g.grade <= top ? g.dropWeight : 0.0; });
			if (!gem)
				return std::nullopt;
			return Drop{ MakeKey("soulgem", "", gem->grade), 1, {} };
		}
		if (a_category == "gold") {
			const double base = _settings.Num("loot.goldBase") + _settings.Num("loot.goldPerLevel") * a_areaLevel;
			const auto   amount = std::llround(base * (0.5 + a_rng.Unit()));
			if (amount <= 0)
				return std::nullopt;
			return Drop{ "gold", amount, {} };
		}
		return std::nullopt;
	}

	std::vector<Drop> LootRoller::Roll(std::string_view a_source, int a_areaLevel, Rng& a_rng, double a_rarityBonus) const
	{
		std::vector<Drop> out;
		const auto*       source = _content.lootSources.Find(a_source);
		if (!source || !a_rng.Chance(source->chance))
			return out;

		// The quantity setting scales the average exactly: 2.5 rolls means two, and a third half the time.
		const double exact = a_rng.Between(source->rollsMin, source->rollsMax) * _settings.Num("loot.quantity") / 100.0;
		int          rolls = static_cast<int>(exact);
		if (a_rng.Unit() < exact - rolls)
			++rolls;

		std::vector<double> weights;
		for (const auto& [category, weight] : source->weights)
			weights.push_back(weight * _settings.Num("loot.share." + category) / 100.0);
		for (int i = 0; i < rolls; ++i) {
			const int category = a_rng.Weighted(weights);
			if (category < 0)
				break;
			auto drop = RollCategory(source->weights[static_cast<std::size_t>(category)].first, a_areaLevel, source->rarityBonus + a_rarityBonus, a_rng);
			if (!drop)
				continue;
			const auto same = std::find_if(out.begin(), out.end(), [&](const Drop& d) { return !d.key.empty() && d.key == drop->key; });
			if (same != out.end())
				same->count += drop->count;
			else
				out.push_back(std::move(*drop));
		}
		return out;
	}
}
