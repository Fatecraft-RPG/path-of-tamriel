#include "pot/item.h"

#include <algorithm>
#include <cmath>

namespace pot
{
	const char* ToString(Rarity a_rarity)
	{
		switch (a_rarity) {
		case Rarity::Magic:
			return "magic";
		case Rarity::Rare:
			return "rare";
		case Rarity::Unique:
			return "unique";
		default:
			return "normal";
		}
	}

	Rarity RarityFrom(std::string_view a_text)
	{
		if (a_text == "magic")
			return Rarity::Magic;
		if (a_text == "rare")
			return Rarity::Rare;
		if (a_text == "unique")
			return Rarity::Unique;
		return Rarity::Normal;
	}

	void to_json(Json& a_json, const Item& a_item)
	{
		Json mods = Json::array();
		for (const auto& m : a_item.mods) {
			Json mod{ { "id", m.id }, { "tier", m.tier }, { "value", m.value } };
			if (m.beyond)
				mod["beyond"] = true;
			mods.push_back(std::move(mod));
		}
		Json sockets = Json::array();
		for (const auto& s : a_item.sockets)
			sockets.push_back(s.augment.empty() ? Json::object() : Json{ { "augment", s.augment }, { "tier", s.tier } });
		Json setups = Json::array();
		for (const auto& s : a_item.setups)
			setups.push_back({ { "skill", s.skill }, { "offSkill", s.offSkill }, { "supports", s.supports } });
		a_json = { { "uid", a_item.uid }, { "base", a_item.base }, { "name", a_item.name }, { "class", a_item.cls }, { "title", a_item.title },
			{ "unique", a_item.unique }, { "fate", a_item.fate }, { "tier", a_item.tier }, { "level", a_item.level }, { "temper", a_item.temper },
			{ "rarity", ToString(a_item.rarity) }, { "locked", a_item.locked }, { "mods", mods }, { "sockets", sockets }, { "setups", setups } };
	}

	void from_json(const Json& a_json, Item& a_item)
	{
		a_item = {};
		a_item.uid = Get<std::uint64_t>(a_json, "uid", 0);
		a_item.base = Get<std::string>(a_json, "base", "");
		a_item.name = Get<std::string>(a_json, "name", "");
		a_item.cls = Get<std::string>(a_json, "class", "");
		a_item.title = Get<std::string>(a_json, "title", "");
		a_item.unique = Get<std::string>(a_json, "unique", "");
		a_item.fate = Get<std::string>(a_json, "fate", "");
		a_item.tier = std::clamp(Get(a_json, "tier", 9), 0, kWorstTier);
		a_item.level = Get(a_json, "level", 1);
		a_item.temper = Get(a_json, "temper", 0);
		a_item.rarity = RarityFrom(Get<std::string>(a_json, "rarity", "normal"));
		a_item.locked = Get(a_json, "locked", false);
		for (const auto& m : a_json.value("mods", Json::array()))
			a_item.mods.push_back({ Get<std::string>(m, "id", ""), std::clamp(Get(m, "tier", 9), 0, kWorstTier), Get(m, "value", 0.0), Get(m, "beyond", false) });
		for (const auto& s : a_json.value("sockets", Json::array()))
			a_item.sockets.push_back({ Get<std::string>(s, "augment", ""), std::clamp(Get(s, "tier", 9), 0, kWorstTier) });
		for (const auto& s : a_json.value("setups", Json::array()))
			a_item.setups.push_back({ Get<std::string>(s, "skill", ""), Get<std::string>(s, "offSkill", ""), Get(s, "supports", std::vector<std::string>{}) });
	}

	int SideLimit(const Item& a_item, const Settings& a_settings)
	{
		switch (a_item.rarity) {
		case Rarity::Magic:
			return a_settings.Int("items.magicPerSide");
		case Rarity::Rare:
			return a_settings.Int("items.rarePerSide");
		default:
			return 0;
		}
	}

	int SideCount(const Item& a_item, bool a_prefix, const Content& a_content)
	{
		int count = 0;
		for (const auto& roll : a_item.mods) {
			// A modifier that has since been removed from the content still takes its place, as a prefix.
			const auto* m = a_content.modifiers.Find(roll.id);
			if (!roll.beyond && (m ? m->prefix : true) == a_prefix)
				++count;
		}
		return count;
	}

	bool HasRoom(const Item& a_item, bool a_prefix, const Content& a_content, const Settings& a_settings)
	{
		return SideCount(a_item, a_prefix, a_content) < SideLimit(a_item, a_settings);
	}

	bool Fits(const Modifier& a_modifier, const ItemClass& a_class)
	{
		if (!Contains(a_modifier.classes, a_class.id) && !Contains(a_modifier.groups, a_class.group))
			return false;
		return a_modifier.tags.empty() || std::any_of(a_modifier.tags.begin(), a_modifier.tags.end(), [&](const auto& tag) { return Contains(a_class.tags, tag); });
	}

	int MaxSockets(const ItemClass& a_class, const Settings& a_settings)
	{
		if (a_class.group == "weapon")
			return a_settings.Int("sockets.weapon");
		if (a_class.group == "offhand")
			return a_settings.Int("sockets.offhand");
		if (a_class.group == "armour")
			return a_settings.Int(Contains(a_class.tags, "body") ? "sockets.body" : "sockets.armour");
		return a_settings.Int("sockets.jewellery");
	}

	std::vector<Candidate> Candidates(const Item& a_item, Window a_window, const Content& a_content, const Settings& a_settings, bool a_ignoreRoom)
	{
		std::vector<Candidate> out;
		const auto*            cls = a_content.classes.Find(a_item.cls);
		if (!cls)
			return out;
		const int  best = std::max(a_window.best, a_item.tier);  // no modifier can beat the item's own tier
		const int  worst = std::max(a_window.worst, best);
		const bool room[2]{ a_ignoreRoom || HasRoom(a_item, false, a_content, a_settings), a_ignoreRoom || HasRoom(a_item, true, a_content, a_settings) };

		double total = 0;
		struct Entry
		{
			const Modifier*  modifier;
			std::vector<int> tiers;
		};
		std::vector<Entry> entries;
		for (const auto& m : a_content.modifiers.All()) {
			if (!m.enabled || m.weight <= 0 || !room[m.prefix ? 1 : 0] || !Fits(m, *cls))
				continue;
			const bool taken = std::any_of(a_item.mods.begin(), a_item.mods.end(), [&](const ModRoll& roll) {
				if (roll.id == m.id)
					return true;
				const auto* other = a_content.modifiers.Find(roll.id);
				return other && !m.exclusive.empty() && other->exclusive == m.exclusive;
			});
			if (taken)
				continue;
			Entry entry{ &m, {} };
			for (int tier = best; tier <= worst; ++tier)
				if (m.tiers[tier])
					entry.tiers.push_back(tier);
			if (entry.tiers.empty())
				continue;
			total += m.weight;
			entries.push_back(std::move(entry));
		}
		for (const auto& entry : entries)
			for (const int tier : entry.tiers)
				out.push_back({ entry.modifier, tier, 100.0 * entry.modifier->weight / total / static_cast<double>(entry.tiers.size()) });
		return out;
	}

	double RollValue(const Modifier& a_modifier, int a_tier, Rng& a_rng)
	{
		const auto& range = a_modifier.tiers[a_tier];
		if (!range)
			return 0;
		const int steps = static_cast<int>(std::floor((range->max - range->min) / a_modifier.step + 1e-9));
		return range->min + a_rng.Between(0, steps) * a_modifier.step;
	}

	bool AddRandom(Item& a_item, Window a_window, const Content& a_content, const Settings& a_settings, Rng& a_rng, bool a_ignoreRoom)
	{
		const auto candidates = Candidates(a_item, a_window, a_content, a_settings, a_ignoreRoom);
		if (candidates.empty())
			return false;
		std::vector<double> weights;
		weights.reserve(candidates.size());
		for (const auto& candidate : candidates)
			weights.push_back(candidate.percent);
		const auto& pick = candidates[static_cast<std::size_t>(a_rng.Weighted(weights))];
		a_item.mods.push_back({ pick.modifier->id, pick.tier, RollValue(*pick.modifier, pick.tier, a_rng), a_ignoreRoom });
		return true;
	}

	std::string RareTitle(const Content& a_content, const ItemClass& a_class, Rng& a_rng)
	{
		const auto pick = [&](const Json& a_words) -> std::string {
			if (!a_words.is_array() || a_words.empty())
				return "";
			const auto& word = a_words[a_rng.Below(static_cast<std::uint32_t>(a_words.size()))];
			return word.is_string() ? word.get<std::string>() : "";
		};
		const auto first = pick(a_content.names.value("first", Json::array()));
		const auto second = a_content.names.value("second", Json::object());
		for (const auto& key : { a_class.id, a_class.group, std::string("any") })
			if (second.contains(key))
				return first + " " + pick(second[key]);
		return first;
	}

	std::string DisplayName(const Item& a_item, const Content& a_content)
	{
		if (!a_item.title.empty() && a_item.rarity != Rarity::Normal && a_item.rarity != Rarity::Magic)
			return a_item.title;
		if (a_item.rarity != Rarity::Magic)
			return a_item.name;
		std::string prefix, suffix;
		for (const auto& roll : a_item.mods) {
			if (const auto* m = a_content.modifiers.Find(roll.id))
				(m->prefix ? prefix : suffix) = m->name;
		}
		return (prefix.empty() ? "" : prefix + " ") + a_item.name + (suffix.empty() ? "" : " " + suffix);
	}

	std::string ModText(const ModRoll& a_roll, const Content& a_content)
	{
		const auto* m = a_content.modifiers.Find(a_roll.id);
		const auto* stat = m ? a_content.stats.Find(m->stat) : nullptr;
		return stat ? Format(stat->text, { FormatNumber(a_roll.value) }) : a_content.String("item.inactiveModifier");
	}
}
