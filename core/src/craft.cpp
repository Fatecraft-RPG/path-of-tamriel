#include "pot/craft.h"

#include <algorithm>
#include <cmath>

namespace pot
{
	namespace
	{
		bool HasSpread(const Modifier& a_modifier, int a_tier)
		{
			const auto& range = a_modifier.tiers[a_tier];
			return range && range->max - range->min >= a_modifier.step - 1e-9;
		}
	}

	const Item* Crafter::ItemOf(const Json& a_action) const
	{
		const auto it = _state.items.find(Get<std::uint64_t>(a_action, "item", 0));
		return it == _state.items.end() ? nullptr : &it->second;
	}

	std::string Crafter::Untouchable(const Item& a_item) const
	{
		if (a_item.locked)
			return "locked";
		if (a_item.rarity == Rarity::Unique)
			return "unique";
		return {};
	}

	Window Crafter::WindowOf(const Currency& a_currency, int a_tier) const
	{
		if (!a_currency.tiered)
			return { 0, kWorstTier };
		const auto& tier = _content.tiers[a_tier];
		return { tier.windowBest, tier.windowWorst };
	}

	bool Crafter::InUse(std::uint64_t a_uid) const
	{
		return std::any_of(_state.loadouts.begin(), _state.loadouts.end(), [&](const Loadout& l) { return l.main == a_uid || l.off == a_uid; });
	}

	int Crafter::CombineRate(std::string_view a_key) const
	{
		const auto  key = ParseKey(a_key);
		std::string skill = "Enchanting";
		if (key.kind == "currency") {
			if (const auto* currency = _content.currencies.Find(key.id))
				skill = currency->craftSkill;
		}
		const int  base = _settings.Int("combine.rate");
		const int  skilled = _settings.Int("combine.skilledRate");
		const bool high = _character.Skill(skill) >= _settings.Num("combine.skillNeeded");
		return std::max(2, high ? std::min(base, skilled) : base);
	}

	int Crafter::QualifiedLevel(const Skill& a_skill) const
	{
		const int    max = _settings.Int("skills.maxLevel");
		const double perLevel = _settings.Num("skills.requirementPerLevel");
		if (a_skill.requirement.empty() || perLevel <= 0)
			return max;
		// Level 1 is always open, so a new character can use any first tome.
		return std::clamp(static_cast<int>(std::floor(_character.Skill(a_skill.requirement) / perLevel + 1e-9)), 1, max);
	}

	// ---- Planning: every check lives here -------------------------------------------------------

	CraftPlan Crafter::Plan(const Json& a_action) const
	{
		CraftPlan  plan;
		const auto type = Get<std::string>(a_action, "type", "");
		if (type == "currency")
			plan.refusal = PlanCurrency(a_action, plan);
		else if (type == "shard")
			plan.refusal = PlanShard(a_action, plan);
		else if (type == "augment")
			plan.refusal = PlanAugment(a_action, plan);
		else if (type == "combine")
			plan.refusal = PlanCombine(a_action, plan);
		else if (type == "temper")
			plan.refusal = PlanTemper(a_action, plan);
		else if (type == "reforge")
			plan.refusal = PlanReforge(a_action, plan);
		else if (type == "salvage")
			plan.refusal = PlanSalvage(a_action, plan);
		else if (type == "inscribe-skill")
			plan.refusal = PlanInscribeSkill(a_action, plan);
		else if (type == "inscribe-support")
			plan.refusal = PlanInscribeSupport(a_action, plan);
		else
			plan.refusal = "unknown-action";

		if (plan.refusal.empty()) {
			for (const auto& cost : plan.cost)
				if (_state.Count(cost.key) < cost.need)
					plan.refusal = "missing-materials";
		}
		return plan;
	}

	std::string Crafter::PlanCurrency(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto* currency = _content.currencies.Find(Get<std::string>(a_action, "currency", ""));
		if (!currency || !currency->enabled)
			return "unknown-material";
		const int tier = currency->tiered ? Get(a_action, "tier", -1) : -1;
		if (currency->tiered && (tier < 0 || tier > kWorstTier))
			return "unknown-material";
		a_plan.cost.push_back({ MakeKey("currency", currency->id, tier), 1 });
		a_plan.skill = currency->craftSkill;

		const auto* item = ItemOf(a_action);
		if (!item)
			return "no-item";
		const auto* cls = _content.classes.Find(item->cls);
		if (!cls)
			return "no-item";
		const auto& action = currency->action;

		if (item->locked)
			return "locked";
		if (item->rarity == Rarity::Unique && action != "socket" && action != "final")
			return "unique";
		if (currency->tiered && item->tier > tier && _settings.Flag("crafting.currencyNeedsItemTier"))
			return "above-station";

		const auto window = WindowOf(*currency, tier);
		// Works out the odds on a copy, so what is shown is exactly what the craft will roll from.
		const auto addTo = [&](Item a_after, int a_count) -> std::string {
			a_plan.adds = a_count;
			a_plan.odds = Candidates(a_after, window, _content, _settings);
			return a_plan.odds.empty() ? "nothing-fits" : "";
		};
		const auto hasAnyRoom = [&] { return HasRoom(*item, true, _content, _settings) || HasRoom(*item, false, _content, _settings); };

		if (action == "to-magic" || action == "normal-to-rare") {
			if (item->rarity != Rarity::Normal)
				return "needs-normal";
			Item after = *item;
			after.rarity = action == "to-magic" ? Rarity::Magic : Rarity::Rare;
			return addTo(std::move(after), _settings.Int(action == "to-magic" ? "crafting.modsWhenMagic" : "crafting.modsWhenRare"));
		}
		if (action == "add-magic" || action == "add-rare") {
			if (item->rarity != (action == "add-magic" ? Rarity::Magic : Rarity::Rare))
				return action == "add-magic" ? "needs-magic" : "needs-rare";
			if (!hasAnyRoom())
				return "no-room";
			return addTo(*item, 1);
		}
		if (action == "to-rare") {
			if (item->rarity != Rarity::Magic)
				return "needs-magic";
			Item after = *item;
			after.rarity = Rarity::Rare;
			return addTo(std::move(after), 1);
		}
		if (action == "reroll-magic") {
			if (item->rarity != Rarity::Magic)
				return "needs-magic";
			if (item->mods.empty())
				return "no-modifiers";
			Item after = *item;
			after.mods.clear();
			return addTo(std::move(after), static_cast<int>(item->mods.size()));
		}
		if (action == "swap") {
			if (item->rarity != Rarity::Rare)
				return "needs-rare";
			if (item->mods.empty())
				return "no-modifiers";
			// Which modifier goes is random, so the odds are averaged over each one that could.
			a_plan.adds = 1;
			std::vector<Candidate> all;
			const double           share = 1.0 / static_cast<double>(item->mods.size());
			for (std::size_t i = 0; i < item->mods.size(); ++i) {
				Item after = *item;
				after.mods.erase(after.mods.begin() + static_cast<std::ptrdiff_t>(i));
				for (auto candidate : Candidates(after, window, _content, _settings)) {
					candidate.percent *= share;
					const auto same = std::find_if(all.begin(), all.end(), [&](const Candidate& c) { return c.modifier == candidate.modifier && c.tier == candidate.tier; });
					if (same == all.end())
						all.push_back(candidate);
					else
						same->percent += candidate.percent;
				}
			}
			a_plan.odds = std::move(all);
			return a_plan.odds.empty() ? "nothing-fits" : "";
		}
		if (action == "remove") {
			if (item->rarity != Rarity::Magic && item->rarity != Rarity::Rare)
				return "needs-magic-or-rare";
			return item->mods.empty() ? "no-modifiers" : "";
		}
		if (action == "clear")
			return item->rarity == Rarity::Normal ? "needs-magic-or-rare" : "";
		if (action == "reroll-values") {
			if (item->mods.empty())
				return "no-modifiers";
			const bool any = std::any_of(item->mods.begin(), item->mods.end(), [&](const ModRoll& roll) {
				const auto* m = _content.modifiers.Find(roll.id);
				return m && HasSpread(*m, roll.tier);
			});
			return any ? "" : "nothing-to-reroll";
		}
		if (action == "socket") {
			const int max = MaxSockets(*cls, _settings);
			const int have = static_cast<int>(item->sockets.size());
			if (max <= 0)
				return "no-sockets-here";
			if (have >= max)
				return "sockets-full";
			a_plan.cost.front().need = std::max(1LL, std::llround(_settings.Num("sockets.firstCost") * std::pow(_settings.Num("sockets.costGrowth"), have)));
			return {};
		}
		if (action == "final") {
			double total = 0;
			for (const auto& outcome : _content.outcomes.All()) {
				const bool needsMods = outcome.effect == "empower" || outcome.effect == "wither" || outcome.effect == "weaken" || outcome.effect == "scramble";
				const bool rollsMods = outcome.effect == "extra-modifier" || outcome.effect == "scramble";
				if (outcome.weight <= 0 || (needsMods && item->mods.empty()))
					continue;
				if (item->rarity == Rarity::Unique && (!outcome.uniques || rollsMods))
					continue;
				if (outcome.effect == "extra-socket" && MaxSockets(*cls, _settings) <= 0)
					continue;
				total += outcome.weight;
				a_plan.outcomes.emplace_back(&outcome, outcome.weight);
			}
			for (auto& [outcome, percent] : a_plan.outcomes)
				percent = 100.0 * percent / total;
			return a_plan.outcomes.empty() ? "nothing-fits" : "";
		}
		return "unknown-action";
	}

	std::string Crafter::PlanShard(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto* modifier = _content.modifiers.Find(Get<std::string>(a_action, "modifier", ""));
		const int   tier = Get(a_action, "tier", -1);
		if (!modifier || !modifier->HasShard() || tier < 0 || tier > kWorstTier || !modifier->tiers[tier])
			return "unknown-material";
		a_plan.cost.push_back({ MakeKey("shard", modifier->id, tier), 1 });
		a_plan.skill = "Enchanting";

		const auto* item = ItemOf(a_action);
		const auto* cls = item ? _content.classes.Find(item->cls) : nullptr;
		if (!cls)
			return "no-item";
		if (auto refusal = Untouchable(*item); !refusal.empty())
			return refusal;
		if (!Fits(*modifier, *cls))
			return "does-not-fit";
		if (tier < item->tier)
			return "above-item";
		if (item->rarity == Rarity::Normal)
			return "needs-magic-or-rare";
		const auto same = std::find_if(item->mods.begin(), item->mods.end(), [&](const ModRoll& roll) { return roll.id == modifier->id; });
		if (same != item->mods.end())
			return tier < same->tier ? "" : "not-better";
		for (const auto& roll : item->mods) {
			const auto* other = _content.modifiers.Find(roll.id);
			if (other && !modifier->exclusive.empty() && other->exclusive == modifier->exclusive)
				return "exclusive";
		}
		return HasRoom(*item, modifier->prefix, _content, _settings) ? "" : (modifier->prefix ? "no-prefix-room" : "no-suffix-room");
	}

	std::string Crafter::PlanAugment(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto* augment = _content.augments.Find(Get<std::string>(a_action, "augment", ""));
		const int   tier = Get(a_action, "tier", -1);
		if (!augment || !augment->enabled || tier < 0 || tier > kWorstTier)
			return "unknown-material";
		a_plan.cost.push_back({ MakeKey("augment", augment->id, tier), 1 });
		a_plan.skill = "Enchanting";
		const auto* item = ItemOf(a_action);
		const auto* cls = item ? _content.classes.Find(item->cls) : nullptr;
		if (!cls)
			return "no-item";
		if (item->locked && !_settings.Flag("crafting.augmentLocked"))
			return "locked";
		if (!augment->effects.contains(cls->group))
			return "does-not-fit";
		if (tier < item->tier)
			return "above-item";
		const int socket = Get(a_action, "socket", -1);
		if (socket < 0 || socket >= static_cast<int>(item->sockets.size()))
			return "no-socket";
		const auto& current = item->sockets[static_cast<std::size_t>(socket)];
		return current.augment == augment->id && current.tier <= tier ? "not-better" : "";
	}

	std::string Crafter::PlanCombine(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto keyText = Get<std::string>(a_action, "key", "");
		const auto key = ParseKey(keyText);
		const int  count = std::clamp(Get(a_action, "count", 1), 1, 1'000'000);
		if (key.tier < 0 || key.tier > kWorstTier)
			return "cannot-combine";
		if (key.kind == "currency") {
			const auto* currency = _content.currencies.Find(key.id);
			if (!currency || !currency->tiered)
				return "cannot-combine";
			a_plan.skill = currency->craftSkill;
		} else if (key.kind == "shard") {
			const auto* modifier = _content.modifiers.Find(key.id);
			if (!modifier)
				return "cannot-combine";
			if (key.tier > 0 && !modifier->tiers[key.tier - 1])
				return "best-tier";
			a_plan.skill = "Enchanting";
		} else {
			return "cannot-combine";
		}
		if (key.tier == 0)
			return "best-tier";
		a_plan.cost.push_back({ keyText, static_cast<long long>(CombineRate(keyText)) * count });
		if (const auto gold = static_cast<long long>(_settings.Int("combine.gold")); gold > 0)
			a_plan.cost.push_back({ "gold", gold * count });
		a_plan.gives.push_back({ MakeKey(key.kind, key.id, key.tier - 1), count });
		return {};
	}

	std::string Crafter::PlanTemper(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto* item = ItemOf(a_action);
		const auto* cls = item ? _content.classes.Find(item->cls) : nullptr;
		if (!cls)
			return "no-item";
		if (item->locked)
			return "locked";
		if (!Contains(cls->tags, "temper"))
			return "cannot-temper";
		if (item->temper >= _settings.Int("temper.steps"))
			return "fully-tempered";
		a_plan.skill = "Smithing";
		a_plan.cost.push_back({ MakeKey("scrap", "", item->tier), std::max(1LL, std::llround(_settings.Num("temper.scrapPerStep") * (item->temper + 1))) });
		return {};
	}

	std::string Crafter::PlanReforge(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto* item = ItemOf(a_action);
		const auto* cls = item ? _content.classes.Find(item->cls) : nullptr;
		if (!cls)
			return "no-item";
		if (auto refusal = Untouchable(*item); !refusal.empty())
			return refusal;
		if (item->tier == 0)
			return "best-tier";
		const int target = item->tier - 1;
		if (!cls->anyTier) {
			const auto* base = _catalogue.Find(item->base);
			if (!base || !_catalogue.InFamily(base->family, target))
				return "no-next-material";
		}
		a_plan.skill = cls->craftSkill;
		a_plan.cost.push_back({ MakeKey("scrap", "", target), std::max(1LL, std::llround(_settings.Num("reforge.scrap") * std::pow(_settings.Num("reforge.scrapGrowth"), kWorstTier - 1 - target))) });
		return {};
	}

	std::string Crafter::PlanSalvage(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto uids = Get(a_action, "items", std::vector<std::uint64_t>{});
		if (uids.empty())
			return "no-item";
		a_plan.skill = "Smithing";
		std::map<std::string, long long> gives;
		for (const auto uid : uids) {
			const auto it = _state.items.find(uid);
			if (it == _state.items.end())
				return "no-item";
			if (InUse(uid))
				return "in-use";
			const auto& item = it->second;
			gives[MakeKey("scrap", "", item.tier)] += _settings.Int(std::string("salvage.") + ToString(item.rarity));
		}
		for (const auto& [key, count] : gives)
			if (count > 0)
				a_plan.gives.push_back({ key, count });
		return {};
	}

	std::string Crafter::PlanInscribeSkill(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto* skill = _content.skills.Find(Get<std::string>(a_action, "skill", ""));
		const int   tome = Get(a_action, "tome", 0);
		if (!skill || !skill->enabled || tome < 1)
			return "unknown-material";
		a_plan.cost.push_back({ MakeKey("tome", "", tome), 1 });
		a_plan.skill = skill->requirement;
		const int  level = std::min(tome, QualifiedLevel(*skill));
		const auto owned = _state.skills.find(skill->id);
		if (owned != _state.skills.end() && owned->second >= level)
			return level < tome ? "skill-too-low" : "not-better";
		a_plan.gives.push_back({ MakeKey("skill", skill->id, level), 1 });
		return {};
	}

	std::string Crafter::PlanInscribeSupport(const Json& a_action, CraftPlan& a_plan) const
	{
		const auto* support = _content.supports.Find(Get<std::string>(a_action, "support", ""));
		const int   grade = Get(a_action, "grade", 0);
		if (!support || !support->enabled || grade < 1)
			return "unknown-material";
		a_plan.cost.push_back({ MakeKey("soulgem", "", grade), 1 });
		a_plan.skill = "Enchanting";
		if (grade < support->minGrade)
			return "soul-gem-too-weak";
		const auto owned = _state.supports.find(support->id);
		if (owned != _state.supports.end() && owned->second >= grade)
			return "not-better";
		a_plan.gives.push_back({ MakeKey("support", support->id, grade), 1 });
		return {};
	}

	// ---- Doing it -------------------------------------------------------------------------------

	void Crafter::Gain(CraftResult& a_result, const std::string& a_key, long long a_count)
	{
		if (a_count <= 0)
			return;
		_state.Add(a_key, a_count);
		a_result.gained.push_back({ a_key, a_count });
	}

	CraftResult Crafter::Craft(const Json& a_action)
	{
		CraftResult result;
		const auto  plan = Plan(a_action);
		result.refusal = plan.refusal;
		if (!plan.refusal.empty())
			return result;

		for (const auto& cost : plan.cost) {
			_state.Add(cost.key, -cost.need);
			result.spent.push_back(cost);
		}
		result.skill = plan.skill;

		const auto type = Get<std::string>(a_action, "type", "");
		const auto uid = Get<std::uint64_t>(a_action, "item", 0);
		const auto found = _state.items.find(uid);
		auto*      item = found == _state.items.end() ? nullptr : &found->second;
		auto&      rng = _state.craftRng;

		if (type == "currency") {
			ApplyCurrency(*_content.currencies.Find(Get<std::string>(a_action, "currency", "")), Get(a_action, "tier", -1), *item, plan, result);
		} else if (type == "shard") {
			const auto& modifier = *_content.modifiers.Find(Get<std::string>(a_action, "modifier", ""));
			const int   tier = Get(a_action, "tier", 9);
			const auto  same = std::find_if(item->mods.begin(), item->mods.end(), [&](const ModRoll& roll) { return roll.id == modifier.id; });
			const auto  value = RollValue(modifier, tier, rng);
			if (same != item->mods.end()) {
				same->tier = tier;
				same->value = value;
			} else {
				item->mods.push_back({ modifier.id, tier, value, false });
			}
		} else if (type == "augment") {
			const auto socket = static_cast<std::size_t>(Get(a_action, "socket", 0));
			item->sockets[socket] = { Get<std::string>(a_action, "augment", ""), Get(a_action, "tier", 9) };
			for (auto& setup : item->setups)
				if (socket < setup.supports.size())
					setup.supports[socket].clear();
		} else if (type == "temper") {
			++item->temper;
		} else if (type == "reforge") {
			--item->tier;
			if (const auto* base = _catalogue.Find(item->base); base && !_content.classes.Find(item->cls)->anyTier) {
				const auto* next = _catalogue.InFamily(base->family, item->tier);
				item->base = next->key;
				item->name = next->name;
			}
		} else if (type == "salvage") {
			for (const auto id : Get(a_action, "items", std::vector<std::uint64_t>{})) {
				const auto it = _state.items.find(id);
				if (it == _state.items.end())
					continue;
				for (const auto& roll : it->second.mods) {
					const auto* m = _content.modifiers.Find(roll.id);
					if (m && m->HasShard() && m->tiers[roll.tier] && rng.Chance(_settings.Num("salvage.shardChance")))
						Gain(result, MakeKey("shard", roll.id, roll.tier), 1);
				}
				result.removed.push_back(id);
				_state.items.erase(it);
			}
		}

		for (const auto& gain : plan.gives) {
			const auto key = ParseKey(gain.key);
			if (key.kind == "skill") {
				_state.skills[key.id] = key.tier;
				result.gained.push_back(gain);
			} else if (key.kind == "support") {
				_state.supports[key.id] = key.tier;
				result.gained.push_back(gain);
			} else {
				Gain(result, gain.key, gain.need);
			}
		}
		if (item && type != "salvage")
			result.changed.push_back(uid);
		return result;
	}

	void Crafter::ApplyCurrency(const Currency& a_currency, int a_tier, Item& a_item, const CraftPlan& a_plan, CraftResult& a_result)
	{
		auto&       rng = _state.craftRng;
		const auto  window = WindowOf(a_currency, std::max(0, a_tier));
		const auto& cls = *_content.classes.Find(a_item.cls);
		const auto& action = a_currency.action;
		const auto  add = [&](int a_count) {
			for (int i = 0; i < a_count; ++i)
				AddRandom(a_item, window, _content, _settings, rng);
		};
		const auto removeOne = [&] {
			a_item.mods.erase(a_item.mods.begin() + rng.Between(0, static_cast<int>(a_item.mods.size()) - 1));
		};

		if (action == "to-magic") {
			a_item.rarity = Rarity::Magic;
			add(a_plan.adds);
		} else if (action == "normal-to-rare" || action == "to-rare") {
			a_item.rarity = Rarity::Rare;
			a_item.title = RareTitle(_content, cls, rng);
			add(a_plan.adds);
		} else if (action == "add-magic" || action == "add-rare") {
			add(1);
		} else if (action == "reroll-magic") {
			a_item.mods.clear();
			add(a_plan.adds);
		} else if (action == "swap") {
			removeOne();
			add(1);
		} else if (action == "remove") {
			removeOne();
		} else if (action == "clear") {
			a_item.mods.clear();
			a_item.rarity = Rarity::Normal;
			a_item.title.clear();
		} else if (action == "reroll-values") {
			for (auto& roll : a_item.mods)
				if (const auto* m = _content.modifiers.Find(roll.id); m && m->tiers[roll.tier])
					roll.value = RollValue(*m, roll.tier, rng);
		} else if (action == "socket") {
			a_item.sockets.push_back({});
		} else if (action == "final") {
			std::vector<double> weights;
			for (const auto& [outcome, percent] : a_plan.outcomes)
				weights.push_back(percent);
			const auto& outcome = *a_plan.outcomes[static_cast<std::size_t>(rng.Weighted(weights))].first;
			ApplyOutcome(outcome, a_item);
			a_item.fate = outcome.id;
			a_item.locked = true;
			a_result.outcome = outcome.id;
		}
	}

	void Crafter::ApplyOutcome(const Outcome& a_outcome, Item& a_item)
	{
		auto&        rng = _state.craftRng;
		const Window window{ _content.tiers[a_item.tier].windowBest, _content.tiers[a_item.tier].windowWorst };
		const auto   scale = [&](double a_percent) {
			for (auto& roll : a_item.mods) {
				const auto*  m = _content.modifiers.Find(roll.id);
				const double step = m ? m->step : 1;
				// Always moves at least one step, or small values such as 1 would never change.
				const double change = std::max(step, std::round(std::abs(roll.value * a_percent / 100.0) / step) * step);
				roll.value = std::max(0.0, roll.value + (a_percent < 0 ? -change : change));
			}
		};
		if (a_outcome.effect == "empower") {
			scale(a_outcome.amount);
		} else if (a_outcome.effect == "weaken") {
			scale(-a_outcome.amount);
		} else if (a_outcome.effect == "extra-modifier") {
			for (int i = 0; i < std::max(1, static_cast<int>(a_outcome.amount)); ++i)
				AddRandom(a_item, window, _content, _settings, rng, true);
			if (a_item.rarity == Rarity::Normal)
				a_item.rarity = Rarity::Magic;
		} else if (a_outcome.effect == "extra-socket") {
			for (int i = 0; i < std::max(1, static_cast<int>(a_outcome.amount)); ++i)
				a_item.sockets.push_back({});
		} else if (a_outcome.effect == "scramble") {
			const auto count = a_item.mods.size();
			a_item.mods.clear();
			for (std::size_t i = 0; i < count; ++i)
				AddRandom(a_item, window, _content, _settings, rng);
		} else if (a_outcome.effect == "wither") {
			for (int i = 0; i < std::max(1, static_cast<int>(a_outcome.amount)) && !a_item.mods.empty(); ++i)
				a_item.mods.erase(a_item.mods.begin() + rng.Between(0, static_cast<int>(a_item.mods.size()) - 1));
		}
	}
}
