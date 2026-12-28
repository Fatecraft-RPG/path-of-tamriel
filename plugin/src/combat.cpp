// What sets skills off, and everything that comes with a hit.
#include "Mod.h"
#include "space.h"

namespace pot::game
{
	namespace
	{
		using AV = RE::ActorValue;

		RE::PlayerCharacter*  Player() { return RE::PlayerCharacter::GetSingleton(); }
		RE::ActorValueOwner* Values(RE::Actor* a_actor) { return a_actor->AsActorValueOwner(); }

		AV Resource(const Skill& a_skill) { return a_skill.resource == "stamina" ? AV::kStamina : AV::kMagicka; }

		void Restore(AV a_value, double a_amount)
		{
			if (a_amount > 0)
				Values(Player())->RestoreActorValue(a_value, static_cast<float>(a_amount));
		}

		bool Has(const ResolvedSkill& a_skill, const std::string& a_moment)
		{
			return a_skill.skill && (a_skill.skill->moments.contains(a_moment) || std::any_of(a_skill.helpers.begin(), a_skill.helpers.end(), [&](const auto& h) { return h.support->moments.contains(a_moment); }));
		}

		/// Whether the mod sets this skill off itself, instead of waiting for a swing, a shot or a block.
		bool IsCast(const Skilled& a_skill) { return a_skill && a_skill->skill && Contains({ "cast", "hold" }, a_skill->skill->trigger); }
		bool Is(const Skilled& a_skill, std::string_view a_trigger) { return a_skill && a_skill->skill && a_skill->skill->trigger == a_trigger; }

		std::string_view Element(const Skill& a_skill)
		{
			for (const auto each : Forms::kElements)
				if (Contains(a_skill.tags, each))
					return each;
			return "physical";
		}

		/// An attack without a skill, which has neither a cost nor a place on the skill bar.
		bool IsPlain(const ResolvedSkill& a_skill) { return a_skill.skill->status == "basic"; }

		bool Mentions(const Moments& a_moments, const std::string& a_name)
		{
			bool found = false;
			Walk(a_moments, [&](const Step& a_step) { found = found || std::any_of(a_step.numbers.begin(), a_step.numbers.end(), [&](const auto& n) { return Contains(n.second.Names(), a_name); }); });
			return found;
		}

		bool IsBow(const RE::TESForm* a_form)
		{
			const auto* weapon = a_form ? a_form->As<RE::TESObjectWEAP>() : nullptr;
			return weapon && (weapon->IsBow() || weapon->IsCrossbow());
		}
	}

	float Difficulty()
	{
		constexpr std::array kNames{ "VE", "E", "N", "H", "VH", "L" };
		const auto           level = static_cast<std::size_t>(std::clamp(Player()->GetGameStatsData().difficulty, 0, 5));
		const auto*          setting = RE::GameSettingCollection::GetSingleton()->GetSetting(std::format("fDiffMultHPByPC{}", kNames[level]).c_str());
		return setting ? setting->GetFloat() : 1.0f;
	}

	// ---- What the skills are worth --------------------------------------------------------------

	Skilled Mod::In(std::string_view a_slot) const
	{
		const auto it = _slots.find(a_slot);
		return it == _slots.end() ? nullptr : it->second;
	}

	void Mod::RefreshSkills()
	{
		if (!_ready)
			return;
		_stale = false;
		_nextFresh = _clock + 0.1;
		_totals = _gear;
		for (const auto& [stat, amount] : _runner.Stats())
			_totals[stat] += amount;
		const auto total = [&](const char* a_stat) {
			const auto it = _totals.find(a_stat);
			return it == _totals.end() ? 0.0f : static_cast<float>(it->second);
		};
		_blockChance = total("blockChance");
		_evadeChance = total("evadeChance");

		const auto loadouts = _engine->GetLoadouts();
		const int  active = _engine->GetState().active;
		const auto ready = [&](ResolvedSkill a_skill) -> Skilled {
			if (!a_skill.skill)
				return nullptr;
			_engine->ApplyStats(a_skill, _totals);
			return std::make_shared<const ResolvedSkill>(std::move(a_skill));
		};
		for (const char* slot : kSlots)
			_slots[slot] = ready(loadouts.Resolve(active, slot));
		_always.clear();
		for (auto& skill : loadouts.Always(active))
			if (auto r = ready(std::move(skill)))
				_always.push_back(std::move(r));
		Lend();
		ShowSkills();
	}

	void Mod::Lend()
	{
		auto*               player = Player();
		std::map<AV, float> want;
		const auto          boons = _runner.Stats();
		for (const auto& stat : _engine->GetContent().stats.All())
			if (stat.apply == "actorValue")
				if (const auto it = boons.find(stat.id); it != boons.end())
					want[ActorValueFrom(stat.actorValue)] += static_cast<float>(it->second * stat.scale);
		for (const auto& [name, value] : { std::pair{ "magicka", AV::kMagicka }, std::pair{ "stamina", AV::kStamina } })
			if (const double part = _engine->GetLoadouts().Reserved(_engine->GetState().active, name); part > 0)
				want[value] -= static_cast<float>((Values(player)->GetPermanentActorValue(value) + player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, value) - _lent[value]) * part / 100);
		for (const auto& [value, amount] : _lent)
			want.try_emplace(value, 0.0f);
		for (const auto& [value, amount] : want) {
			const float change = amount - _lent[value];
			if (value == AV::kNone || std::abs(change) < 0.001f)
				continue;
			// Losing a health bonus must not kill.
			if (value == AV::kHealth && change < 0)
				if (const float left = Values(player)->GetActorValue(AV::kHealth) + change; left < 1)
					Values(player)->RestoreActorValue(AV::kHealth, 1 - left);
			Values(player)->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, value, change);
			_lent[value] = amount;
			// Skyrim only looks at the movement speed again when something about the burden changes.
			if (value == AV::kSpeedMult) {
				Values(player)->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, AV::kCarryWeight, 0.1f);
				Values(player)->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, AV::kCarryWeight, -0.1f);
			}
		}
		std::erase_if(_lent, [](const auto& l) { return l.second == 0; });
	}

	double Mod::Power(bool a_left) const
	{
		auto* player = Player();
		if (auto* weapon = player->GetEquippedEntryData(a_left); weapon && weapon->object && weapon->object->Is(RE::FormType::Weapon) && !weapon->object->As<RE::TESObjectWEAP>()->IsStaff())
			return player->GetDamage(weapon);
		// A bow or a two-handed weapon is only held by the right hand.
		if (a_left)
			if (auto* weapon = player->GetEquippedEntryData(false); weapon && weapon->object && weapon->object->Is(RE::FormType::Weapon) && !player->GetEquippedObject(true))
				return player->GetDamage(weapon);
		return std::max(1.0, static_cast<double>(player->CalcUnarmedDamage()));
	}

	Scene Mod::Begin(const Skilled& a_skill, bool a_left)
	{
		Scene      scene{ a_skill };
		const auto aim = Aim();
		scene.target = aim.who;
		scene.spot = ToSpot(aim.spot);
		scene.left = a_left;
		scene.numbers = { { "left", a_left ? 1 : 0 }, { "heavy", Player()->IsPowerAttacking() ? 1 : 0 }, { "blow", Power(a_left) * a_skill->Stat("damage") / 100 } };
		return scene;
	}

	void Mod::Everyone(const std::string& a_moment, const std::function<void(Scene&)>& a_fill)
	{
		std::vector<Skilled>  who;
		std::set<std::string> done;
		for (const auto& [slot, skill] : _slots)
			if (skill && done.insert(skill->skill->id).second)
				who.push_back(skill);
		who.insert(who.end(), _always.begin(), _always.end());
		for (const auto& skill : who) {
			if (!skill->problem.empty() || !Has(*skill, a_moment))
				continue;
			Scene scene{ skill };
			scene.spot = ToSpot(Player()->GetPosition());
			scene.echo = true;
			if (a_fill)
				a_fill(scene);
			_runner.Moment(a_moment, scene);
		}
	}

	// ---- Buttons --------------------------------------------------------------------------------

	bool Mod::Pay(const ResolvedSkill& a_skill, bool a_loud)
	{
		const auto& skill = *a_skill.skill;
		for (const auto& [id, amount] : skill.spend) {
			if (_runner.GetGauge(id) + 0.001 >= amount)
				continue;
			const auto* gauge = _engine->GetContent().gauges.Find(id);
			if (a_loud)
				Notify(Format(_engine->GetContent().String("hud.needs-gauge"), { gauge ? gauge->name : id }), "#d98a7a");
			return false;
		}
		const auto cost = static_cast<float>(a_skill.Stat("cost"));
		if (cost > 0 && Values(Player())->GetActorValue(Resource(skill)) < cost) {
			if (a_loud)
				RE::HUDMenu::FlashMeter(Resource(skill));
			return false;
		}
		if (cost > 0)
			Values(Player())->DamageActorValue(Resource(skill), cost);
		for (const auto& [id, amount] : skill.spend)
			_runner.AddGauge(id, -amount);
		if (const double cooldown = a_skill.Stat("cooldown"); cooldown > 0)
			_cooldowns[skill.id] = _clock + cooldown;
		return true;
	}

	bool Mod::Fire(std::string_view a_slot, bool a_first)
	{
		const auto r = In(a_slot);
		if (!IsCast(r))
			return false;
		if (!r->problem.empty()) {
			if (a_first)
				Notify(_engine->GetContent().String("refuse." + r->problem), "#d98a7a");
			return true;
		}
		const auto& skill = *r->skill;
		if (_clock < _nextCast || _clock < _cooldowns[skill.id])
			return true;

		// A skill that would do nothing without a target costs nothing without one.
		if (const auto use = skill.moments.find("use"); use != skill.moments.end() && skill.form.empty()) {
			Scene scene = Begin(r, a_slot == "off");
			scene.values = &skill.values;
			const bool idle = !_runner.Rehearsing() && std::none_of(use->second->begin(), use->second->end(), [&](const Step& a_step) {
				const auto condition = a_step.numbers.find("if");
				return a_step.verb != "let" && (condition == a_step.numbers.end() || a_step.words.contains("each") || _runner.Work(condition->second, scene) != 0);
			});
			if (idle) {
				if (a_first)
					Notify(_engine->GetContent().String("skill.no-target"), "#d98a7a");
				return true;
			}
		}
		if (!Pay(*r, a_first))
			return true;
		_nextCast = _clock + std::max(0.05, r->Stat("interval"));
		_going.insert(std::string(a_slot));
		Use(r, a_slot == "off");
		if (Roll() * 100 < r->Stat("repeat"))
			After(0.15, [this, r, left = a_slot == "off"] { Use(r, left); });
		ShowSkills();
		return true;
	}

	void Mod::Use(const Skilled& a_skill, bool a_left)
	{
		const auto& skill = *a_skill->skill;
		const Scene scene = Begin(a_skill, a_left);
		for (const auto& always : std::vector(_always)) {
			Scene theirs = scene;
			theirs.skill = always;
			theirs.echo = true;
			if (always->problem.empty())
				_runner.Moment("use", theirs);
		}
		if (const auto it = _spells.find(skill.id); it != _spells.end() && !skill.moments.contains("use")) {
			// The spell is ours alone, so its strength can be set for this cast.
			auto* spell = it->second;
			if (auto* main = spell->GetCostliestEffectItem()) {
				main->effectItem.magnitude = static_cast<float>(a_skill->Stat("damage"));
				if (skill.area > 0)
					main->effectItem.area = static_cast<std::uint32_t>(std::lround(a_skill->Stat("area")));
				if (main->baseEffect)
					_castOf[main->baseEffect->GetFormID()] = spell->GetFormID();
			}
			_casts[spell->GetFormID()] = { scene, Contains(skill.tags, "healing") ? 0 : a_skill->Stat("damage") };
			static const Step plain{};
			const int         count = std::clamp(static_cast<int>(std::lround(a_skill->Stat("projectiles"))), 1, 50);
			CastAlong(spell, Lanes(scene, Deed{ &plain, {} }, count, _engine->GetSettings().Num("skills.spread")));
		}
		_runner.Moment("use", scene);
	}

	void Mod::LetGo(std::string_view a_slot)
	{
		if (const auto it = _held.find(a_slot); it != _held.end())
			_held.erase(it);
		const auto it = _going.find(a_slot);
		if (it == _going.end())
			return;
		_going.erase(it);
		if (const auto r = In(a_slot); Is(r, "hold"))
			_runner.Moment("release", Begin(r, a_slot == "off"));
	}

	Mod::Press Mod::AttackButton(const RE::ButtonEvent* a_event)
	{
		const auto* events = RE::UserEvents::GetSingleton();
		const auto& name = a_event->QUserEvent();
		const char* slot = name == events->rightAttack ? "main" : name == events->leftAttack ? "off" : nullptr;
		if (!slot)
			return Press::kPass;
		if (a_event->IsUp())
			LetGo(slot);
		if (!InGameplay() || !Player()->AsActorState()->IsWeaponDrawn())
			return Press::kPass;
		const auto r = In(slot);
		if (IsCast(r)) {
			if (a_event->IsPressed())
				Fire(slot, a_event->IsDown());
			return Press::kTaken;
		}
		if (slot == "main"sv) {
			if (a_event->IsDown())
				_offAsRight = false;
			return Press::kPass;
		}
		// With both hands on one weapon, the skill of the other button uses that weapon too.
		const auto* right = Player()->GetEquippedObject(false);
		const auto* weapon = right ? right->As<RE::TESObjectWEAP>() : nullptr;
		if ((Is(r, "swing") || Is(r, "shot")) && !IsPlain(*r) && weapon && !Player()->GetEquippedObject(true)) {
			if (a_event->IsDown())
				_offAsRight = true;
			return Press::kRight;
		}
		return Press::kPass;
	}

	Mod::Press Mod::ShoutButton(const RE::ButtonEvent* a_event)
	{
		auto code = a_event->GetIDCode();
		if (a_event->GetDevice() == RE::INPUT_DEVICE::kGamepad)
			code = SKSE::InputMap::GamepadMaskToKeycode(code);
		const auto& settings = _engine->GetSettings();
		if (static_cast<int>(code) != settings.Int("keys.powerSkill") && static_cast<int>(code) != settings.Int("keys.padPower"))
			return Press::kPass;
		return _ready && IsCast(In("power")) ? Press::kTaken : Press::kPass;
	}

	Mod::Press Mod::ReadyButton(const RE::ButtonEvent* a_event)
	{
		return _lootShown && a_event->GetDevice() == RE::INPUT_DEVICE::kKeyboard && static_cast<int>(a_event->GetIDCode()) == _engine->GetSettings().Int("keys.takeAll") ? Press::kTaken : Press::kPass;
	}

	// ---- Swings and shots -----------------------------------------------------------------------

	void Mod::Animated(std::string_view a_tag)
	{
		if (!_ready)
			return;
		++_tags[std::string(a_tag)];
		if (a_tag == "weaponSwing")
			Swung(false);
		else if (a_tag == "weaponLeftSwing")
			Swung(true);
	}

	void Mod::Swung(bool a_left)
	{
		auto& armed = _armed[a_left ? 1 : 0];
		armed.reset();
		const bool off = a_left || _offAsRight;
		const auto r = In(off ? "off" : "main");
		if (!Is(r, "swing") || !r->problem.empty() || _clock < _cooldowns[r->skill->id] || !Pay(*r, !IsPlain(*r)))
			return;
		const Scene scene = Begin(r, a_left);
		armed = std::make_shared<Scene>(scene);
		for (const auto& always : std::vector(_always)) {
			Scene theirs = scene;
			theirs.skill = always;
			theirs.echo = true;
			if (always->problem.empty() && !IsPlain(*r))
				_runner.Moment("use", theirs);
		}
		_runner.Moment("swing", scene);
		if (r->Stat("cooldown") > 0)
			ShowSkills();
	}

	void Mod::WatchArrows()
	{
		auto* manager = RE::Projectile::Manager::GetSingleton();
		if (!manager)
			return;
		std::vector<RE::NiPointer<RE::Projectile>> flying;
		{
			const RE::BSSpinLockGuard lock(manager->projectileLock);
			for (const auto* list : { &manager->unlimited, &manager->limited, &manager->pending })
				for (const auto& handle : *list)
					if (auto projectile = handle.get(); projectile && projectile->Is(RE::FormType::ProjectileArrow))
						flying.push_back(std::move(projectile));
		}
		const auto me = Player()->GetHandle();
		for (const auto& projectile : flying) {
			const auto handle = projectile->GetHandle().native_handle();
			auto&      data = projectile->GetProjectileRuntimeData();
			if (data.shooter != me)
				continue;
			if (!_arrows.contains(handle)) {
				if (data.livingTime > 1)
					continue;  // from before the mod was watching
				Loosed(handle, *projectile);
			}
			auto& arrow = _arrows[handle];
			arrow.seen = _clock;
			if (arrow.landed || data.impacts.empty())
				continue;
			for (const auto* impact : data.impacts) {
				if (!impact || arrow.landed)
					continue;
				arrow.landed = true;
				if (const auto what = impact->collidee.get(); what && what->Is(RE::FormType::ActorCharacter))
					continue;
				if (!arrow.scene.skill || arrow.scene.echo)
					continue;
				Scene scene = arrow.scene;
				scene.target = 0;
				scene.spot = ToSpot(impact->desiredTargetLoc);
				_runner.Moment("land", scene);
				break;
			}
		}
		// The hit itself is reported a moment after the arrow is gone.
		std::erase_if(_arrows, [&](const auto& a) { return _clock - a.second.seen > 2; });
	}

	void Mod::Loosed(std::uint32_t a_arrow, RE::Projectile& a_projectile)
	{
		auto&      arrow = _arrows[a_arrow];
		const bool off = _offAsRight;
		const auto r = In(off ? "off" : "main");
		arrow = { {}, 0, false, _clock };
		if (!Is(r, "shot") || !r->problem.empty() || _clock < _cooldowns[r->skill->id] || !Pay(*r, !IsPlain(*r))) {
			_now.shot = _clock;
			return;
		}
		Scene scene = Begin(r, false);
		arrow = { scene, r->Stat("damage"), false, _clock };
		for (const auto& always : std::vector(_always)) {
			Scene theirs = scene;
			theirs.skill = always;
			theirs.echo = true;
			if (always->problem.empty() && !IsPlain(*r))
				_runner.Moment("use", theirs);
		}
		_runner.Moment("swing", scene);
		_now.shot = _clock;

		// Skills that don't say what more arrows are for simply shoot more of them.
		const int more = static_cast<int>(std::lround(r->Stat("projectiles") - std::max(1.0, r->skill->projectiles)));
		if (more > 0 && !Mentions(r->skill->moments, "projectiles")) {
			const float       spread = static_cast<float>(_engine->GetSettings().Num("skills.spread")) * std::numbers::pi_v<float> / 180;
			const auto        from = a_projectile.GetPosition();
			std::vector<Lane> lanes;
			for (int i = 0; i < more; ++i) {
				const float heading = a_projectile.GetAngleZ() + (i % 2 ? -1.0f : 1.0f) * static_cast<float>(i / 2 + 1) * spread;
				const float pitch = a_projectile.GetAngleX();
				lanes.push_back({ from, from + (Forward(heading) * std::cos(pitch) + RE::NiPoint3{ 0, 0, -std::sin(pitch) }) * 2000, 0, true });
			}
			ShootAlong(lanes, scene, r->Stat("damage"), true);
		}
		if (r->Stat("cooldown") > 0)
			ShowSkills();
	}

	// ---- Hits -----------------------------------------------------------------------------------

	Blow Mod::ReadBlow(const RE::TESHitEvent& a_event)
	{
		using Flag = RE::HitData::Flag;
		Blow blow;
		blow.heavy = a_event.flags.any(RE::TESHitEvent::Flag::kPowerAttack);
		blow.bash = a_event.flags.any(RE::TESHitEvent::Flag::kBashAttack);
		blow.blocked = a_event.flags.any(RE::TESHitEvent::Flag::kHitBlocked);
		const auto* actor = a_event.target ? a_event.target->As<RE::Actor>() : nullptr;
		const auto* process = actor ? actor->GetActorRuntimeData().currentProcess : nullptr;
		const auto* hit = process && process->middleHigh ? process->middleHigh->lastHitData : nullptr;
		if (!hit)
			return blow;
		blow.damage = hit->totalDamage;
		blow.held = std::clamp(hit->percentBlocked, 0.0f, 1.0f);
		blow.left = hit->flags.any(Flag::kLeftHand) || (hit->attackData && hit->attackData->IsLeftAttack());
		blow.weapon = hit->weapon || !hit->sourceRef;
		// The event itself never names an arrow. A blow by hand comes from nothing.
		blow.projectile = hit->sourceRef.native_handle();
		if (hit->weapon || hit->sourceRef)
			logs::debug("blow with {:08X}: damage {:.1f}, flags {:X}, attack {}, from {:08X}", hit->weapon ? hit->weapon->GetFormID() : 0, hit->totalDamage, hit->flags.underlying(),
				hit->attackData ? hit->attackData->event.c_str() : "unknown", hit->sourceRef.native_handle());
		return blow;
	}

	void Mod::Strike(RE::Actor* a_target, std::string_view a_element, double a_damage)
	{
		const auto it = _hitSpells.find(a_element);
		auto*      caster = Player()->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
		if (!a_target || a_target->IsDead() || a_damage < 0.5 || !caster || it == _hitSpells.end() || !it->second || it->second->effects.empty())
			return;
		it->second->effects[0]->effectItem.magnitude = static_cast<float>(a_damage);
		caster->CastSpellImmediate(it->second, false, a_target, 1.0f, false, 0.0f, Player());
	}

	void Mod::EffectLanded(RE::Actor* a_target, RE::FormID a_effect)
	{
		const auto last = _castOf.find(a_effect);
		if (!_ready || last == _castOf.end() || !a_target)
			return;
		// Several skills can borrow the same effect. The hit that came with it tells them apart.
		auto spell = last->second;
		if (const auto struck = _struck.find(a_target->GetFormID()); struck != _struck.end() && _clock - struck->second.second < 0.5 && _casts.contains(struck->second.first))
			spell = struck->second.first;
		const auto cast = _casts.find(spell);
		if (cast == _casts.end() || cast->second.amount <= 0)
			return;
		Landed(cast->second.scene, a_target, cast->second.amount, Element(*cast->second.scene.skill->skill), cast->second.amount);
	}

	void Mod::Hit(RE::Actor* a_target, RE::FormID a_source, const Blow& a_blow)
	{
		if (!_ready || !a_target)
			return;
		if (std::any_of(_hitSpells.begin(), _hitSpells.end(), [&](const auto& s) { return s.second && s.second->GetFormID() == a_source; }))
			return;  // our own added damage
		if (_ownSpells.contains(a_source)) {
			_struck[a_target->GetFormID()] = { a_source, _clock };
			return;
		}
		if (a_blow.bash) {
			Scene  scene;
			scene.target = a_target->GetFormID();
			scene.spot = ToSpot(a_target->GetPosition());
			for (const char* slot : { "main", "off" }) {
				const auto r = In(slot);
				if (!Is(r, "block") || !r->problem.empty() || !Has(*r, "bash") || _clock < _cooldowns[r->skill->id] || !Pay(*r, true))
					continue;
				auto mine = Begin(r, true);
				mine.target = scene.target;
				mine.spot = scene.spot;
				_runner.Moment("bash", mine);
			}
			return;
		}
		const auto* form = RE::TESForm::LookupByID(a_source);
		if (!a_blow.weapon || !form || !form->Is(RE::FormType::Weapon))
			return;

		auto*  player = Player();
		Scene  scene;
		double part = 100, damage = a_blow.damage;
		const bool left = a_blow.left || (player->GetEquippedObject(true) == form && player->GetEquippedObject(false) != form);
		// Without a number from Skyrim, what the weapon says it does is close enough.
		if (damage <= 0)
			damage = Power(left);
		if (const auto arrow = _arrows.find(a_blow.projectile); a_blow.projectile && arrow != _arrows.end()) {
			if (arrow->second.scene.skill) {
				scene = arrow->second.scene;
				part = arrow->second.part;
			}
		} else if (IsBow(form)) {
			logs::debug("nobody knows arrow {:08X}, out of {}", a_blow.projectile, _arrows.size());
		} else {
			if (const auto& armed = _armed[left ? 1 : 0]) {
				scene = *armed;
				part = scene.skill->Stat("damage");
			}
		}
		scene.left = left;
		scene.numbers["left"] = left ? 1 : 0;
		scene.numbers["heavy"] = a_blow.heavy ? 1 : 0;
		Landed(std::move(scene), a_target, damage * part / 100, "physical", damage);
	}

	void Mod::Landed(Scene a_scene, RE::Actor* a_target, double a_amount, std::string_view a_element, double a_already)
	{
		_seen = { _seen.hits + 1, a_already > 0 ? a_already : a_amount, a_scene.left };
		const auto who = a_target->GetFormID();
		a_scene.target = who;
		a_scene.spot = ToSpot(a_target->GetPosition());

		// What the gear adds to every hit.
		const auto total = [&](const std::string& a_stat) {
			const auto it = _totals.find(a_stat);
			return it == _totals.end() ? 0.0 : it->second;
		};
		std::map<std::string_view, double> extra;
		for (const auto& stat : _engine->GetContent().stats.All())
			if (stat.apply == "onHit")
				extra[stat.element] += total(stat.id) * stat.scale;
		Restore(AV::kHealth, total("healthOnHit"));
		Restore(AV::kMagicka, total("magickaOnHit"));
		Restore(AV::kStamina, total("staminaOnHit"));

		// What the skill and its supports add.
		double amount = a_amount;
		if (const auto* r = a_scene.skill.get()) {
			auto*      values = Values(a_target);
			const auto max = values->GetPermanentActorValue(AV::kHealth);
			if (r->Stat("opener") > 0 && values->GetActorValue(AV::kHealth) + a_already * Difficulty() >= max * 0.99)
				amount += a_amount * r->Stat("opener") / 100;
			if (Roll() * 100 < r->Stat("critChance"))
				amount += a_amount * (_engine->GetSettings().Num("skills.critMultiplier") / 100 - 1);
			for (const auto each : { "fire", "frost", "shock", "poison" })
				extra[each] += amount * r->Stat(std::string(each) + "Share") / 100;
			Restore(AV::kHealth, r->Stat("healthOnHit"));
			Restore(Resource(*r->skill), r->Stat("resourceOnHit"));
			if (const double splash = amount * r->Stat("splash") / 100; splash > 0)
				for (const auto other : Find(a_scene, "others", _engine->GetSettings().Num("skills.splashRadius")))
					Strike(Body(other), a_element, splash);
		}
		a_scene.numbers["hit"] = amount;
		_lastHit[who] = { a_scene, _clock };

		if (const double missing = amount - a_already; missing < 0 && !a_target->IsDead())
			Values(a_target)->RestoreActorValue(AV::kHealth, static_cast<float>(-missing) * Difficulty());
		else
			extra[a_element] += missing;
		for (const auto& [each, more] : extra) {
			if (more > 0)
				logs::debug("hit {:08X} for {:.1f}: {:+.1f} {}", who, a_already, more, each);
			Strike(a_target, each, more);
		}

		// Steps that answer a hit cause no more hits themselves, or one swing would never end.
		const bool echo = std::exchange(a_scene.echo, true);
		if (a_scene.skill && !echo)
			_runner.Moment("hit", a_scene);
		for (const auto& always : std::vector(_always)) {
			Scene theirs = a_scene;
			theirs.skill = always;
			if (always->problem.empty())
				_runner.Moment("hit", theirs);
		}
	}

	void Mod::Killed(RE::Actor* a_target)
	{
		const auto who = a_target->GetFormID();
		const auto spot = ToSpot(a_target->GetPosition());
		if (const auto it = _lastHit.find(who); it != _lastHit.end()) {
			Scene scene = it->second.first;
			_lastHit.erase(it);
			scene.target = who;
			scene.spot = spot;
			scene.echo = true;
			_runner.Moment("kill", scene);
		}
		Everyone("slain", [&](Scene& a_scene) {
			a_scene.target = who;
			a_scene.spot = spot;
		});
	}

	// ---- What happens to the player -------------------------------------------------------------

	void Mod::GotHit(RE::Actor* a_by, RE::FormID a_source, const Blow& a_blow)
	{
		if (!_ready || !a_by)
			return;
		const auto* form = RE::TESForm::LookupByID(a_source);
		const bool  magic = form && form->As<RE::MagicItem>(), melee = !magic && !a_blow.projectile && !IsBow(form);
		auto&       wound = _wounds[a_by->GetFormID()];
		wound.magic = magic;
		wound.melee = melee;
		if (!a_blow.blocked)
			return;
		_now.guard = _clock;
		// What the blow would have done without the guard.
		const double taken = a_blow.held > 0.02f && a_blow.held < 0.98f ? a_blow.damage / (1 - a_blow.held) : std::max(1.0f, a_blow.damage);
		const auto   fill = [&](Scene& a_scene) {
			a_scene.target = a_by->GetFormID();
			a_scene.spot = ToSpot(a_by->GetPosition());
			a_scene.numbers["taken"] = taken;
			a_scene.numbers["melee"] = melee ? 1 : 0;
			a_scene.numbers["magic"] = magic ? 1 : 0;
		};
		for (const char* slot : { "main", "off" }) {
			const auto r = In(slot);
			if (!Is(r, "block") || !r->problem.empty() || !Has(*r, "block") || _clock < _cooldowns[r->skill->id] || !Pay(*r, false))
				continue;
			Scene scene{ r };
			fill(scene);
			_runner.Moment("block", scene);
			ShowSkills();
		}
		for (const auto& always : std::vector(_always)) {
			Scene scene{ always };
			scene.echo = true;
			fill(scene);
			if (always->problem.empty())
				_runner.Moment("block", scene);
		}
	}

	float Mod::Wounded(RE::Actor* a_by, float a_damage)
	{
		const float taken = std::abs(a_damage);
		// The whole game waits here, so a busy mod lets the blow through.
		const std::unique_lock lock(_lock, 10ms);
		if (!lock || !_ready || taken == 0)
			return a_damage;
		auto*       player = Player();
		float       back = 0;
		const char* text = nullptr;
		static const auto evaded = _engine->GetContent().String("hud.evaded"), blocked = _engine->GetContent().String("hud.blocked");
		if (_clock < _safeUntil) {
			back = taken;
		} else if (a_by && a_by != player && Roll() * 100 < _evadeChance) {
			back = taken;
			text = evaded.c_str();
		} else if (a_by && a_by != player && Roll() * 100 < _blockChance) {
			back = taken;
			text = blocked.c_str();
		} else {
			if (a_by && a_by != player)
				_wounds[a_by->GetFormID()].taken += taken;
			_now.hurt = _clock;
			if (const auto guard = _totals.find("guard"); guard != _totals.end())
				back = taken * static_cast<float>(std::clamp(guard->second, 0.0, 100.0)) / 100;
			back += static_cast<float>(_runner.UseBarrier(taken - back));
		}
		// Skyrim has taken the health already.
		if (back > 0)
			Values(player)->RestoreActorValue(AV::kHealth, back);
		if (text)
			RE::SendHUDMessage::ShowHUDMessage(text);
		if (Values(player)->GetActorValue(AV::kHealth) <= 0 && CheatDeath())
			return 0;
		return a_damage < 0 ? -(taken - back) : taken - back;
	}

	bool Mod::CheatDeath()
	{
		std::vector<Skilled> who = _always;
		for (const auto& [slot, skill] : _slots)
			if (skill)
				who.push_back(skill);
		for (const auto& skill : who) {
			if (!skill->problem.empty() || !Has(*skill, "death") || _clock < _cooldowns[skill->skill->id])
				continue;
			_cooldowns[skill->skill->id] = _clock + skill->Stat("cooldown");
			_safeUntil = _clock + 0.5;
			Values(Player())->RestoreActorValue(AV::kHealth, 1 - Values(Player())->GetActorValue(AV::kHealth));
			Later([this, skill] {
				if (!_ready)
					return;
				Scene scene{ skill };
				scene.spot = ToSpot(Player()->GetPosition());
				scene.echo = true;
				_runner.Moment("death", scene);
				ShowSkills();
			});
			return true;
		}
		return false;
	}

	void Mod::Ate()
	{
		if (_ready)
			Everyone("eat");
	}

	void Mod::Sense(float a_seconds)
	{
		auto*      player = Player();
		const auto at = player->GetPosition();
		const auto state = player->AsActorState();
		if (std::exchange(_now.fresh, false)) {
			_now.last = at;
			_now.top = at.z;
			_now.drawn = _clock;
		}
		const float moved = at.GetDistance(_now.last) / kUnitsPerFoot;
		_now.last = at;
		// A step through a door isn't speed.
		_now.speed = a_seconds > 0 && moved < 40 ? _now.speed * 0.6f + 0.4f * moved / a_seconds : 0;
		_now.still = _now.speed < 0.5f ? _now.still + a_seconds : 0;
		if (state->IsSprinting()) {
			_now.sprint += a_seconds;
			_now.ran = _clock;
		} else if (_clock - _now.ran > 0.4) {
			_now.sprint = 0;  // an attack ends the sprint a moment before it asks about it
		}
		if (player->IsBlocking())
			_now.guard = _clock;
		if (const bool out = state->IsWeaponDrawn(); out != _now.out) {
			_now.out = out;
			_now.drawn = _clock;
		}
		if (const bool sneaking = state->IsSneaking(); sneaking != std::exchange(_now.sneaking, sneaking) && sneaking)
			Everyone("sneak");

		const auto* controller = player->GetCharController();
		const auto  mode = controller ? controller->context.currentState : RE::hkpCharacterStateType::kOnGround;
		const bool  jumping = mode == RE::hkpCharacterStateType::kJumping;
		const bool  air = jumping || mode == RE::hkpCharacterStateType::kInAir;
		if (jumping && !_now.jumping && !_now.air)
			Everyone("jump");
		_now.jumping = jumping;
		if (air) {
			_now.top = _now.air ? std::max(_now.top, at.z) : at.z;
		} else if (_now.air) {
			const float fall = std::max(0.0f, _now.top - at.z) / kUnitsPerFoot;
			_now.air = false;
			if (_dash)
				_dash->over = _dash->over || _dash->rising;
			Everyone("landing", [&](Scene& a_scene) { a_scene.numbers["fall"] = fall; });
			_softUntil = std::min(_softUntil, _clock + 0.5);
		}
		_now.air = air;

		// Skyrim reckons with the height of a fall only when it ends, so the limit is lifted until then.
		const bool soft = _clock < _softUntil || (_totals.contains("safeFall") && _totals.at("safeFall") > 0);
		if (auto* setting = RE::GameSettingCollection::GetSingleton()->GetSetting("fJumpFallHeightMin")) {
			if (soft && _fallHeight == 0) {
				_fallHeight = setting->GetFloat();
				setting->data.f = 1000000.0f;
			} else if (!soft && _fallHeight != 0) {
				setting->data.f = std::exchange(_fallHeight, 0.0f);
			}
		}

		for (auto& [who, wound] : std::map(_wounds)) {
			if (wound.taken <= 0 || _clock < wound.next)
				continue;
			const auto* by = Body(who);
			Everyone("hurt", [&](Scene& a_scene) {
				a_scene.target = who;
				if (by)
					a_scene.spot = ToSpot(by->GetPosition());
				a_scene.numbers["taken"] = wound.taken;
				a_scene.numbers["melee"] = wound.melee ? 1 : 0;
				a_scene.numbers["magic"] = wound.magic ? 1 : 0;
			});
			_wounds[who].taken = std::max(0.0, _wounds[who].taken - wound.taken);
			_wounds[who].next = _clock + 0.25;
		}
	}
}
