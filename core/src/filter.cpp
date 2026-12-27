#include "pot/filter.h"

#include <algorithm>

namespace pot
{
	namespace
	{
		const std::vector<std::string> kConditions{ "category", "rarity", "class", "group", "id", "tierOrBetter", "tierOrWorse", "tiersBelowYours",
			"modifiersAtLeast", "modifier", "modifierTierOrBetter", "socketsAtLeast", "countAtLeast", "levelAtLeast" };

		FilterStyle StyleFrom(const Json& a_json)
		{
			const auto style = a_json.value("style", Json::object());
			return { Get<std::string>(style, "color", ""), Get<std::string>(style, "size", "normal"), Get<std::string>(style, "particle", "none"), Get<std::string>(style, "sound", "none") };
		}

		bool ListHas(const Json& a_when, const char* a_key, const std::string& a_value)
		{
			const auto it = a_when.find(a_key);
			if (it == a_when.end())
				return true;
			if (it->is_string())
				return *it == a_value;
			if (it->is_array())
				return it->empty() || std::find(it->begin(), it->end(), Json(a_value)) != it->end();
			return false;
		}
	}

	Filter Filter::Parse(const Json& a_json, Problems& a_problems)
	{
		Filter     f;
		const auto name = Get<std::string>(a_json, "name", "filter");
		f._json = a_json.is_object() ? a_json : Json::object();
		int index = 0;
		for (const auto& r : f._json.value("rules", Json::array())) {
			++index;
			Rule rule;
			rule.enabled = Get(r, "enabled", true);
			rule.show = Get<std::string>(r, "action", "show") != "hide";
			rule.when = r.value("when", Json::object());
			rule.style = StyleFrom(r);
			const auto report = [&](const std::string& a_text) {
				a_problems.push_back({ name + ", rule " + std::to_string(index), a_text });
				rule.broken = true;
			};
			if (!rule.when.is_object()) {
				report("'when' must be a group of conditions");
			} else {
				for (const auto& [key, value] : rule.when.items()) {
					if (!Contains(kConditions, key))
						report("unknown condition '" + key + "'");
					else if ((key.find("At") != std::string::npos || key.find("Or") != std::string::npos || key == "tiersBelowYours") && !value.is_number())
						report("'" + key + "' must be a number");
				}
			}
			f._rules.push_back(std::move(rule));
		}
		const auto fallback = f._json.value("default", Json::object());
		f._defaultShow = Get<std::string>(fallback, "action", "show") != "hide";
		f._defaultStyle = StyleFrom(fallback);
		return f;
	}

	bool Filter::Matches(const Json& a_when, const Subject& a_subject, const Content& a_content, const Character& a_character)
	{
		if (!ListHas(a_when, "category", a_subject.category) || !ListHas(a_when, "class", a_subject.cls) || !ListHas(a_when, "group", a_subject.group))
			return false;
		if (!ListHas(a_when, "id", a_subject.id) && !ListHas(a_when, "id", a_subject.key))
			return false;
		const auto* item = a_subject.item;
		if (a_when.contains("rarity") && (!item || !ListHas(a_when, "rarity", ToString(item->rarity))))
			return false;
		const auto number = [&](const char* a_key) { return Get(a_when, a_key, 0); };
		const auto has = [&](const char* a_key) { return a_when.contains(a_key); };
		const int  tier = a_subject.tier;
		if (has("tierOrBetter") && (tier < 0 || tier > number("tierOrBetter")))
			return false;
		if (has("tierOrWorse") && (tier < 0 || tier < number("tierOrWorse")))
			return false;
		if (has("tiersBelowYours") && (tier < 0 || tier < a_content.TierForLevel(a_character.level) + number("tiersBelowYours")))
			return false;
		if (has("countAtLeast") && a_subject.count < number("countAtLeast"))
			return false;
		if (has("levelAtLeast") && (!item || item->level < number("levelAtLeast")))
			return false;
		if (has("modifiersAtLeast") && (!item || static_cast<int>(item->mods.size()) < number("modifiersAtLeast")))
			return false;
		if (has("socketsAtLeast") && (!item || static_cast<int>(item->sockets.size()) < number("socketsAtLeast")))
			return false;
		if (has("modifier") || has("modifierTierOrBetter")) {
			const int  best = has("modifierTierOrBetter") ? number("modifierTierOrBetter") : kWorstTier;
			const bool any = item && std::any_of(item->mods.begin(), item->mods.end(), [&](const ModRoll& m) { return m.tier <= best && ListHas(a_when, "modifier", m.id); });
			if (!any)
				return false;
		}
		return true;
	}

	FilterVerdict Filter::Run(const Subject& a_subject, const Content& a_content, const Character& a_character) const
	{
		for (std::size_t i = 0; i < _rules.size(); ++i) {
			const auto& rule = _rules[i];
			if (rule.enabled && !rule.broken && Matches(rule.when, a_subject, a_content, a_character))
				return { rule.show, rule.style, static_cast<int>(i), static_cast<int>(_rules.size() - i) };
		}
		return { _defaultShow, _defaultStyle, -1, 0 };
	}

	FilterVerdict Filter::Check(const Item& a_item, const Content& a_content, const Character& a_character) const
	{
		const auto* cls = a_content.classes.Find(a_item.cls);
		Subject     s;
		s.category = "gear";
		s.key = s.id = a_item.base;
		s.cls = a_item.cls;
		s.group = cls ? cls->group : "";
		s.item = &a_item;
		s.tier = a_item.tier;
		return Run(s, a_content, a_character);
	}

	FilterVerdict Filter::Check(std::string_view a_key, long long a_count, const Content& a_content, const Character& a_character) const
	{
		const auto key = ParseKey(a_key);
		Subject    s;
		s.category = key.kind;
		s.key = a_key;
		s.id = key.id;
		s.count = a_count;
		// A tome's level and a soul gem's grade aren't on the ten-tier ladder.
		s.tier = key.kind == "tome" || key.kind == "soulgem" ? -1 : key.tier;
		return Run(s, a_content, a_character);
	}

	Json Filter::Describe(const Content& a_content)
	{
		Json classes = Json::array();
		for (const auto& c : a_content.classes.All())
			classes.push_back({ { "id", c.id }, { "name", c.name }, { "group", c.group } });
		return { { "categories", { "gear", "currency", "shard", "scrap", "tome", "soulgem", "augment", "gold", "other" } }, { "rarities", { "normal", "magic", "rare", "unique" } },
			{ "groups", { "weapon", "offhand", "armour", "jewellery" } }, { "classes", classes }, { "conditions", kConditions },
			{ "sizes", { "small", "normal", "large" } }, { "particles", { "none", "glow", "sparks", "smoke", "beam" } }, { "sounds", { "none", "chime", "bell", "horn" } } };
	}
}
