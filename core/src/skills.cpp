#include "pot/skills.h"

#include <algorithm>
#include <cmath>

namespace pot
{
	bool Loadouts::Compatible(const Support& a_support, const Skill& a_skill)
	{
		const auto has = [&](const std::string& tag) { return Contains(a_skill.tags, tag); };
		if (!a_support.needs.empty() && std::none_of(a_support.needs.begin(), a_support.needs.end(), has))
			return false;
		return std::none_of(a_support.excludes.begin(), a_support.excludes.end(), has);
	}

	const Item* Loadouts::Holding(int a_loadout, std::string_view a_hand) const
	{
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return nullptr;
		const auto& l = _state.loadouts[static_cast<std::size_t>(a_loadout)];
		const auto  it = _state.items.find(a_hand == "off" ? l.off : l.main);
		return it == _state.items.end() ? nullptr : &it->second;
	}

	const Skill* Loadouts::HandSkill(const Item& a_item, const Setup& a_setup, bool a_off) const
	{
		if (const auto* skill = _content.skills.Find(a_off ? a_setup.offSkill : a_setup.skill))
			return skill;
		const auto* cls = ClassOf(&a_item);
		return cls && !a_off ? _content.skills.Find(cls->basic) : nullptr;
	}

	bool Loadouts::AnyCompatible(const Support& a_support, const Item& a_item, const Setup& a_setup) const
	{
		const auto* skill = HandSkill(a_item, a_setup, false);
		const auto* off = HandSkill(a_item, a_setup, true);
		return (skill && Compatible(a_support, *skill)) || (off && Compatible(a_support, *off));
	}

	Item* Loadouts::HoldingMutable(int a_loadout, std::string_view a_hand)
	{
		return const_cast<Item*>(Holding(a_loadout, a_hand));
	}

	bool Loadouts::TwoHanded(int a_loadout) const
	{
		const auto* cls = ClassOf(Holding(a_loadout, "main"));
		return cls && cls->hand == "both";
	}

	bool Loadouts::CanUse(const Skill& a_skill, std::string_view a_slot, const ItemClass* a_class) const
	{
		if (!a_skill.enabled || a_skill.trigger == "always")
			return false;
		// A shout-like skill only fits the powers key.
		if (a_skill.slot == "power" && a_slot != "power")
			return false;
		// Skills that ride on a swing, a shot or a block need the hand that does it.
		if (Contains({ "swing", "shot", "block" }, a_skill.trigger) && a_slot != "main" && a_slot != "off")
			return false;
		if (a_skill.weapons.empty())
			return true;
		if (!a_class)
			return Contains(a_skill.weapons, "unarmed");
		return std::any_of(a_skill.weapons.begin(), a_skill.weapons.end(), [&](const auto& w) { return w == a_class->id || Contains(a_class->tags, w); });
	}

	void Loadouts::Normalise()
	{
		const auto count = static_cast<std::size_t>(std::clamp(_settings.Int("loadouts.count"), 1, 8));
		_state.loadouts.resize(count);
		_state.active = std::clamp(_state.active, 0, static_cast<int>(count) - 1);
		for (auto& [uid, item] : _state.items) {
			const auto* cls = _content.classes.Find(item.cls);
			if (!cls || !cls->HoldsSkills()) {
				item.setups.clear();
				continue;
			}
			item.setups.resize(count);
			for (auto& setup : item.setups) {
				setup.supports.resize(item.sockets.size());
				std::vector<std::string> seen;
				for (std::size_t i = 0; i < setup.supports.size(); ++i) {
					auto&       id = setup.supports[i];
					const auto* support = _content.supports.Find(id);
					const bool  fits = support && support->enabled && _state.supports.contains(id) && item.sockets[i].augment.empty() && !Contains(seen, id) &&
					                  AnyCompatible(*support, item, setup);
					if (!fits)
						id.clear();
					else
						seen.push_back(id);
				}
			}
		}
		for (std::size_t i = 0; i < count; ++i) {
			auto& l = _state.loadouts[i];
			std::erase_if(l.always, [&](const auto& id) {
				const auto* skill = _content.skills.Find(id);
				return !skill || skill->trigger != "always" || !_state.skills.contains(id);
			});
			if (!_state.items.contains(l.main))
				l.main = 0;
			if (!_state.items.contains(l.off) || TwoHanded(static_cast<int>(i)) || l.off == l.main)
				l.off = 0;
		}
	}

	std::string Loadouts::SetWeapon(int a_loadout, std::string_view a_hand, std::uint64_t a_item)
	{
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return "no-loadout";
		auto& l = _state.loadouts[static_cast<std::size_t>(a_loadout)];
		auto& slot = a_hand == "off" ? l.off : l.main;
		if (a_item == 0) {
			slot = 0;
			l.bare = l.bare || a_hand != "off";
			return {};
		}
		const auto  it = _state.items.find(a_item);
		const auto* cls = it == _state.items.end() ? nullptr : _content.classes.Find(it->second.cls);
		if (!cls || !cls->HoldsSkills())
			return "not-a-weapon";
		if (a_hand == "off" && cls->hand == "both")
			return "two-handed";
		if (a_hand != "off" && cls->hand == "off")
			return "off-hand-only";
		if (a_hand == "off" && l.main == a_item)
			l.main = 0;
		if (a_hand != "off")
			l.bare = false;
		slot = a_item;
		if (cls->hand == "both")
			l.off = 0;
		else if (a_hand != "off" && l.off == a_item)
			l.off = 0;
		Normalise();
		return {};
	}

	std::string Loadouts::SetSkill(int a_loadout, std::string_view a_slot, std::string_view a_skill)
	{
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return "no-loadout";
		auto&       l = _state.loadouts[static_cast<std::size_t>(a_loadout)];
		const auto* skill = a_skill.empty() ? nullptr : _content.skills.Find(a_skill);
		if (!a_skill.empty() && (!skill || !_state.skills.contains(a_skill)))
			return "not-owned";

		const bool hand = a_slot == "main" || a_slot == "off";
		const bool shared = a_slot == "off" && TwoHanded(a_loadout);
		auto*      item = hand ? HoldingMutable(a_loadout, shared ? "main" : a_slot) : nullptr;
		// An empty hand has no sockets, but it can still hold a spell or make a fist.
		if (hand && !item) {
			if (skill && !CanUse(*skill, a_slot, nullptr))
				return "no-weapon";
			(a_slot == "off" ? l.emptyOff : l.emptyMain) = a_skill;
			return {};
		}
		const auto* cls = hand ? ClassOf(item) : ClassOf(Holding(a_loadout, "main"));
		if (skill && !CanUse(*skill, a_slot, cls))
			return "wrong-weapon";

		if (hand) {
			auto& setup = item->setups[static_cast<std::size_t>(a_loadout)];
			(shared ? setup.offSkill : setup.skill) = a_skill;
		} else if (a_slot == "power") {
			l.power = a_skill;
		} else if (a_slot == "middle") {
			l.middle = a_skill;
		} else {
			return "no-slot";
		}
		Normalise();
		return {};
	}

	std::string Loadouts::SetSupport(int a_loadout, std::string_view a_hand, int a_socket, std::string_view a_support)
	{
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return "no-loadout";
		auto* item = HoldingMutable(a_loadout, a_hand);
		if (!item)
			return "no-weapon";
		if (a_socket < 0 || a_socket >= static_cast<int>(item->sockets.size()))
			return "no-socket";
		const auto index = static_cast<std::size_t>(a_socket);
		auto&      setup = item->setups[static_cast<std::size_t>(a_loadout)];
		if (a_support.empty()) {
			setup.supports[index].clear();
			return {};
		}
		if (!item->sockets[index].augment.empty())
			return "socket-has-augment";
		const auto* support = _content.supports.Find(a_support);
		if (!support || !support->enabled || !_state.supports.contains(a_support))
			return "not-owned";
		if (!HandSkill(*item, setup, false) && !HandSkill(*item, setup, true))
			return "no-skill";
		if (!AnyCompatible(*support, *item, setup))
			return "not-compatible";
		// Each support once per loadout, across both hands. Putting it in another socket moves it.
		for (const char* hand : { "main", "off" }) {
			auto* other = HoldingMutable(a_loadout, hand);
			if (!other)
				continue;
			for (auto& id : other->setups[static_cast<std::size_t>(a_loadout)].supports) {
				if (id != a_support)
					continue;
				if (other != item)
					return "already-used";
				id.clear();
			}
		}
		setup.supports[index] = a_support;
		return {};
	}

	std::string Loadouts::SetAlways(int a_loadout, std::string_view a_skill, bool a_on)
	{
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return "no-loadout";
		auto&       list = _state.loadouts[static_cast<std::size_t>(a_loadout)].always;
		const auto* skill = _content.skills.Find(a_skill);
		std::erase(list, a_skill);
		if (!a_on)
			return {};
		if (!skill || !skill->enabled || skill->trigger != "always" || !_state.skills.contains(a_skill))
			return "not-owned";
		if (Reserved(a_loadout, skill->resource) + skill->reserve > _settings.Num("skills.maxReserve"))
			return "too-much-reserved";
		list.emplace_back(a_skill);
		return {};
	}

	std::vector<ResolvedSkill> Loadouts::Always(int a_loadout) const
	{
		std::vector<ResolvedSkill> out;
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return out;
		for (const auto& id : _state.loadouts[static_cast<std::size_t>(a_loadout)].always)
			if (const auto* skill = _content.skills.Find(id); skill && skill->enabled) {
				const auto owned = _state.skills.find(id);
				out.push_back(Resolve(*skill, owned == _state.skills.end() ? 1 : owned->second, {}));
				out.back().stats["damage"] *= _settings.Num("skills.damage") / 100.0;
			}
		return out;
	}

	double Loadouts::Reserved(int a_loadout, std::string_view a_resource) const
	{
		double out = 0;
		for (const auto& r : Always(a_loadout))
			if (r.skill->resource == a_resource)
				out += r.Stat("reserve");
		return out;
	}

	std::string Loadouts::Activate(int a_loadout)
	{
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return "no-loadout";
		_state.active = a_loadout;
		return {};
	}

	void Loadouts::Cycle()
	{
		_state.active = (_state.active + 1) % static_cast<int>(_state.loadouts.size());
	}

	ResolvedSkill Loadouts::Resolve(const Skill& a_skill, int a_level, const std::vector<std::pair<const Support*, int>>& a_supports)
	{
		ResolvedSkill r;
		r.skill = &a_skill;
		r.level = std::max(1, a_level);
		const int steps = r.level - 1;
		r.stats["damage"] = a_skill.damage * std::pow(1.0 + a_skill.damageGrowth / 100.0, steps);
		r.stats["cost"] = a_skill.cost * std::pow(1.0 + a_skill.costGrowth / 100.0, steps);
		r.stats["cooldown"] = a_skill.cooldown;
		r.stats["area"] = a_skill.area;
		r.stats["projectiles"] = a_skill.projectiles;
		r.stats["reserve"] = a_skill.reserve;
		// Sets first, then adds, then multipliers, so the order of the sockets never matters.
		for (const char* op : { "set", "add", "more" }) {
			for (const auto& [support, grade] : a_supports) {
				for (const auto& effect : support->effects) {
					if (effect.op != op || effect.values.empty())
						continue;
					const auto   index = static_cast<std::size_t>(std::clamp(grade - 1, 0, static_cast<int>(effect.values.size()) - 1));
					const double value = effect.values[index];
					auto&        stat = r.stats[effect.stat];
					if (effect.op == "set")
						stat = value;
					else if (effect.op == "add")
						stat += value;
					else
						stat *= std::max(0.0, 1.0 + value / 100.0);
				}
			}
		}
		for (const auto& [support, grade] : a_supports) {
			r.supports.push_back(support->id);
			ResolvedSkill::Helper helper{ support, {} };
			for (const auto& [name, values] : support->values)
				if (!values.empty())
					helper.values[name] = values[static_cast<std::size_t>(std::clamp(grade - 1, 0, static_cast<int>(values.size()) - 1))];
			r.helpers.push_back(std::move(helper));
		}
		return r;
	}

	ResolvedSkill Loadouts::Resolve(int a_loadout, std::string_view a_slot) const
	{
		ResolvedSkill r;
		if (a_loadout < 0 || a_loadout >= static_cast<int>(_state.loadouts.size()))
			return r;
		const auto& l = _state.loadouts[static_cast<std::size_t>(a_loadout)];
		const bool  hand = a_slot == "main" || a_slot == "off";
		const bool  shared = a_slot == "off" && TwoHanded(a_loadout);
		const auto* item = Holding(a_loadout, hand && !shared ? a_slot : "main");
		const auto* setup = item && hand && static_cast<std::size_t>(a_loadout) < item->setups.size() ? &item->setups[static_cast<std::size_t>(a_loadout)] : nullptr;

		const Skill* skill = nullptr;
		if (hand)
			skill = setup ? HandSkill(*item, *setup, shared) : item ? nullptr : _content.skills.Find(a_slot == "off" ? l.emptyOff : l.emptyMain);
		else
			skill = _content.skills.Find(a_slot == "power" ? l.power : l.middle);
		if (!skill)
			return r;
		const auto* cls = ClassOf(item);
		const bool  basic = hand && cls && skill->id == cls->basic;
		const auto  owned = _state.skills.find(skill->id);
		const int   level = owned == _state.skills.end() ? 1 : owned->second;

		std::vector<std::pair<const Support*, int>> supports;
		if (setup) {
			for (const auto& name : setup->supports) {
				const auto* support = _content.supports.Find(name);
				const auto  grade = _state.supports.find(name);
				if (support && grade != _state.supports.end() && Compatible(*support, *skill))
					supports.emplace_back(support, grade->second);
			}
		}
		r = Resolve(*skill, level, supports);
		if (basic)
			return r;
		r.stats["damage"] *= _settings.Num("skills.damage") / 100.0;
		r.stats["cost"] *= _settings.Num("skills.cost") / 100.0;
		if (owned == _state.skills.end())
			r.problem = "not-owned";
		else if (!CanUse(*skill, a_slot, cls))
			r.problem = "wrong-weapon";
		return r;
	}

	std::map<std::string, double> SumStats(const std::vector<const Item*>& a_worn, const Content& a_content)
	{
		std::map<std::string, double> out;
		for (const auto* item : a_worn) {
			if (!item)
				continue;
			for (const auto& roll : item->mods)
				if (const auto* m = a_content.modifiers.Find(roll.id))
					out[m->stat] += roll.value;
			const auto* cls = a_content.classes.Find(item->cls);
			for (const auto& socket : item->sockets) {
				const auto* augment = a_content.augments.Find(socket.augment);
				if (!augment || !augment->enabled || !cls)
					continue;
				if (const auto it = augment->effects.find(cls->group); it != augment->effects.end())
					out[it->second.stat] += it->second.values[static_cast<std::size_t>(socket.tier)];
			}
		}
		return out;
	}

	double Requirement(const Item& a_item, const Settings& a_settings)
	{
		return (kWorstTier - a_item.tier) * a_settings.Num("items.requirementPerTier");
	}
}
