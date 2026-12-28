#include "pot/state.h"

#include <algorithm>
#include <charconv>

namespace pot
{
	long long State::Count(std::string_view a_key) const
	{
		const auto it = wallet.find(a_key);
		return it == wallet.end() ? 0 : it->second;
	}

	void State::Add(const std::string& a_key, long long a_count)
	{
		auto& count = wallet[a_key];
		count += a_count;
		if (count <= 0)
			wallet.erase(a_key);
	}

	Item& State::NewItem()
	{
		const auto uid = nextUid++;
		auto&      item = items[uid];
		item.uid = uid;
		return item;
	}

	Json State::ToJson() const
	{
		Json itemList = Json::array();
		for (const auto& [uid, item] : items)
			itemList.push_back(item);
		Json bundleList = Json::array();
		for (const auto& [uid, bundle] : bundles)
			bundleList.push_back({ uid, bundle.key, bundle.count });
		Json loadoutList = Json::array();
		for (const auto& l : loadouts)
			loadoutList.push_back({ { "main", l.main }, { "off", l.off }, { "power", l.power }, { "middle", l.middle }, { "always", l.always }, { "emptyMain", l.emptyMain }, { "emptyOff", l.emptyOff }, { "bare", l.bare } });
		return { { "version", kVersion }, { "nextUid", nextUid }, { "items", itemList }, { "bundles", bundleList }, { "wallet", wallet }, { "skills", skills },
			{ "supports", supports }, { "loadouts", loadoutList }, { "active", active }, { "craftRng", craftRng.State() }, { "lootRng", lootRng.State() } };
	}

	State State::FromJson(const Json& a_json)
	{
		State s;
		// Migrations from older versions go here, oldest first.
		s.nextUid = Get<std::uint64_t>(a_json, "nextUid", 1);
		for (const auto& entry : a_json.value("items", Json::array())) {
			Item item = entry.get<Item>();
			if (item.uid == 0)
				continue;
			s.nextUid = std::max(s.nextUid, item.uid + 1);
			s.items[item.uid] = std::move(item);
		}
		for (const auto& b : a_json.value("bundles", Json::array())) {
			if (!b.is_array() || b.size() != 3)
				continue;
			const auto uid = b[0].get<std::uint64_t>();
			s.nextUid = std::max(s.nextUid, uid + 1);
			s.bundles[uid] = { b[1].get<std::string>(), b[2].get<long long>() };
		}
		const auto wallet = a_json.value("wallet", Json::object());
		for (const auto& [key, count] : wallet.items())
			if (count.is_number() && count.get<long long>() > 0)
				s.wallet[key] = count.get<long long>();
		const auto skills = a_json.value("skills", Json::object());
		for (const auto& [id, level] : skills.items())
			if (level.is_number())
				s.skills[id] = level.get<int>();
		const auto supports = a_json.value("supports", Json::object());
		for (const auto& [id, grade] : supports.items())
			if (grade.is_number())
				s.supports[id] = grade.get<int>();
		for (const auto& l : a_json.value("loadouts", Json::array()))
			s.loadouts.push_back({ Get<std::uint64_t>(l, "main", 0), Get<std::uint64_t>(l, "off", 0), Get<std::string>(l, "power", ""), Get<std::string>(l, "middle", ""), Get(l, "always", std::vector<std::string>{}), Get<std::string>(l, "emptyMain", ""), Get<std::string>(l, "emptyOff", ""), Get(l, "bare", false) });
		s.active = Get(a_json, "active", 0);
		if (a_json.contains("craftRng"))
			s.craftRng.SetState(Get<std::uint64_t>(a_json, "craftRng", 0));
		if (a_json.contains("lootRng"))
			s.lootRng.SetState(Get<std::uint64_t>(a_json, "lootRng", 0));
		return s;
	}

	double Character::Skill(std::string_view a_id) const
	{
		// "OneHanded|TwoHanded" means the better of the two.
		if (const auto bar = a_id.find('|'); bar != std::string_view::npos)
			return std::max(Skill(a_id.substr(0, bar)), Skill(a_id.substr(bar + 1)));
		const auto it = skills.find(a_id);
		return it == skills.end() ? 0.0 : it->second;
	}

	void Catalogue::Set(std::vector<Base> a_bases)
	{
		_bases = std::move(a_bases);
		_index.clear();
		for (std::size_t i = 0; i < _bases.size(); ++i)
			_index[_bases[i].key] = i;
	}

	const Base* Catalogue::Find(std::string_view a_key) const
	{
		const auto it = _index.find(a_key);
		return it == _index.end() ? nullptr : &_bases[it->second];
	}

	const Base* Catalogue::InFamily(std::string_view a_family, int a_tier) const
	{
		if (a_family.empty())
			return nullptr;
		for (const auto& base : _bases)
			if (base.family == a_family && base.tier == a_tier && base.dropWeight > 0)
				return &base;
		return nullptr;
	}

	void FillTierGaps(std::vector<Base>& a_bases, const Content& a_content)
	{
		const auto names = a_content.classification.value("gapNames", std::vector<std::string>{});
		const auto worse = Get<std::string>(a_content.classification, "gapWorse", "{0}");
		for (const auto& cls : a_content.classes.All()) {
			if (cls.anyTier)
				continue;
			std::array<std::optional<Base>, kTierCount> first;
			for (const auto& base : a_bases)
				if (base.cls == cls.id && base.tier >= 0 && base.dropWeight > 0 && !first[static_cast<std::size_t>(base.tier)])
					first[static_cast<std::size_t>(base.tier)] = base;
			for (int tier = kWorstTier; tier >= 0; --tier) {
				if (first[static_cast<std::size_t>(tier)])
					continue;
				int from = tier + 1;
				while (from <= kWorstTier && !first[static_cast<std::size_t>(from)])
					++from;
				const bool raised = from <= kWorstTier;
				if (!raised)
					for (from = tier - 1; from >= 0 && !first[static_cast<std::size_t>(from)];)
						--from;
				if (from < 0)
					break;  // this class has no gear at all
				Base        base = *first[static_cast<std::size_t>(from)];
				std::string pattern = raised ? "{0}" : worse;
				if (raised && !names.empty())
					pattern = names[std::min(names.size() - 1, static_cast<std::size_t>(from - tier))];
				base.key += "@" + std::to_string(tier);
				base.name = Format(pattern, { base.name });
				base.tier = tier;
				base.family = cls.id;
				a_bases.push_back(std::move(base));
			}
		}
	}

	Key ParseKey(std::string_view a_key)
	{
		Key        key;
		const auto first = a_key.find(':');
		key.kind = a_key.substr(0, first);
		if (first == std::string_view::npos)
			return key;
		auto rest = a_key.substr(first + 1);
		// The number is whatever follows the last colon, if that is a number.
		const auto last = rest.rfind(':');
		const auto tail = last == std::string_view::npos ? rest : rest.substr(last + 1);
		int        number = 0;
		const auto [end, error] = std::from_chars(tail.data(), tail.data() + tail.size(), number);
		if (error == std::errc() && end == tail.data() + tail.size()) {
			key.tier = number;
			rest = last == std::string_view::npos ? std::string_view{} : rest.substr(0, last);
		}
		key.id = rest;
		return key;
	}

	std::string MakeKey(std::string_view a_kind, std::string_view a_id, int a_tier)
	{
		std::string key(a_kind);
		if (!a_id.empty())
			key += ":" + std::string(a_id);
		if (a_tier >= 0)
			key += ":" + std::to_string(a_tier);
		return key;
	}

	std::string KeyName(std::string_view a_key, const Content& a_content)
	{
		const auto key = ParseKey(a_key);
		const auto tier = key.tier >= 0 && key.tier <= kWorstTier ? a_content.tiers[key.tier].name : std::string();
		if (key.kind == "currency") {
			const auto* c = a_content.currencies.Find(key.id);
			if (!c)
				return std::string(a_key);
			return c->tiered && !tier.empty() ? Format(a_content.String("name.tiered"), { tier, c->name }) : c->name;
		}
		if (key.kind == "shard") {
			const auto* m = a_content.modifiers.Find(key.id);
			return Format(a_content.String(m && !m->prefix ? "name.shardSuffix" : "name.shard"), { tier, m ? m->name : key.id });
		}
		if (key.kind == "augment") {
			const auto* a = a_content.augments.Find(key.id);
			return Format(a_content.String("name.tiered"), { tier, a ? a->name : key.id });
		}
		if (key.kind == "scrap")
			return Format(a_content.String("name.scrap"), { tier });
		if (key.kind == "tome")
			return Format(a_content.String("name.tome"), { std::to_string(key.tier) });
		if (key.kind == "soulgem") {
			for (const auto& gem : a_content.soulGems.All())
				if (gem.grade == key.tier)
					return gem.name;
		}
		if (key.kind == "gold")
			return a_content.String("name.gold");
		return std::string(a_key);
	}
}
