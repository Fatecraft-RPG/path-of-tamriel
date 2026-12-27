#include "Mod.h"

#include <random>

namespace pot::game
{
	namespace
	{
		constexpr float kUnitsPerFoot = 21.33f;

		double Stat(const ResolvedSkill& a_skill, const char* a_stat)
		{
			const auto it = a_skill.stats.find(a_stat);
			return it == a_skill.stats.end() ? 0 : it->second;
		}

		bool Roll(double a_percent)
		{
			thread_local std::mt19937 rng{ std::random_device{}() };
			return a_percent > 0 && std::uniform_real_distribution<>(0, 100)(rng) < a_percent;
		}

		/// Skills without a spell are the weapon's own attack.
		bool IsPlain(const ResolvedSkill& a_skill) { return !a_skill.skill || a_skill.skill->form.empty(); }

		RE::ActorValue Resource(const Skill& a_skill) { return a_skill.resource == "stamina" ? RE::ActorValue::kStamina : RE::ActorValue::kMagicka; }

		void Restore(RE::ActorValue a_value, double a_amount)
		{
			if (a_amount > 0)
				RE::PlayerCharacter::GetSingleton()->AsActorValueOwner()->RestoreActorValue(a_value, static_cast<float>(a_amount));
		}
	}

	void Mod::RefreshSkills()
	{
		if (!_ready)
			return;
		const auto loadouts = _engine->GetLoadouts();
		for (const char* slot : kSlots) {
			auto skill = loadouts.Resolve(_engine->GetState().active, slot);
			if (!IsPlain(skill))
				_engine->ApplyStats(skill, _totals);
			_slots[slot] = std::move(skill);
		}
		ShowSkills();
	}

	bool Mod::Fire(std::string_view a_slot, bool a_first)
	{
		const auto it = _slots.find(a_slot);
		if (it == _slots.end() || IsPlain(it->second))
			return false;
		const auto& r = it->second;
		if (!r.problem.empty()) {
			if (a_first)
				Notify(_engine->GetContent().String("refuse." + r.problem), "#d98a7a");
			return true;
		}
		const auto& skill = *r.skill;
		const auto  spell = _spells.find(skill.id);
		if (spell == _spells.end() || _clock < _nextCast || _clock < _cooldowns[skill.id])
			return true;

		auto*       player = RE::PlayerCharacter::GetSingleton();
		const float cost = static_cast<float>(Stat(r, "cost"));
		if (player->AsActorValueOwner()->GetActorValue(Resource(skill)) < cost) {
			if (a_first)
				RE::HUDMenu::FlashMeter(Resource(skill));
			return true;
		}
		player->AsActorValueOwner()->DamageActorValue(Resource(skill), cost);
		_nextCast = _clock + static_cast<float>(std::max(0.05, Stat(r, "interval")));
		if (const auto cooldown = static_cast<float>(Stat(r, "cooldown")); cooldown > 0)
			_cooldowns[skill.id] = _clock + cooldown;

		// The spell is ours alone, so its strength can be set for this cast.
		if (auto* main = spell->second->GetCostliestEffectItem()) {
			main->effectItem.magnitude = static_cast<float>(Stat(r, "damage"));
			if (skill.area > 0)
				main->effectItem.area = static_cast<std::uint32_t>(std::lround(Stat(r, "area")));
		}
		_casts[skill.id] = r;
		if (const auto* main = spell->second->GetCostliestEffectItem(); main && main->baseEffect)
			_castOf[main->baseEffect->GetFormID()] = skill.id;
		const int projectiles = std::max(1, static_cast<int>(std::lround(Stat(r, "projectiles"))));
		Cast(skill, projectiles);
		if (Roll(Stat(r, "repeat")))
			After(0.15f, [this, &skill, projectiles, id = skill.id] {
				if (_engine->GetContent().skills.Find(id) == &skill)
					Cast(skill, projectiles);
			});
		ShowSkills();
		return true;
	}

	void Mod::Cast(const Skill& a_skill, int a_projectiles)
	{
		auto*       player = RE::PlayerCharacter::GetSingleton();
		auto*       spell = _spells.at(a_skill.id);
		const auto* effect = spell->GetAVEffect();
		const auto* projectile = effect ? effect->data.projectileBase : nullptr;
		auto*       hand = player->GetMagicCaster(RE::MagicSystem::CastingSource::kRightHand);
		if (projectile && hand && spell->GetDelivery() == RE::MagicSystem::Delivery::kAimed && (projectile->IsMissile() || projectile->IsArrow() || projectile->IsGrenade())) {
			RE::NiPoint3 origin = player->GetPosition();
			if (const auto* node = hand->GetMagicNode())
				origin = node->world.translate;
			else
				origin.z += player->GetHeight() * 0.7f;
			const float spread = static_cast<float>(_engine->GetSettings().Num("skills.spread")) * std::numbers::pi_v<float> / 180.0f;
			for (int i = 0; i < a_projectiles; ++i) {
				const float                   turn = (static_cast<float>(i) - static_cast<float>(a_projectiles - 1) / 2.0f) * spread;
				RE::Projectile::ProjectileRot angles{ player->GetAimAngle(), player->GetAimHeading() + turn };
				RE::ProjectileHandle          handle;
				RE::Projectile::LaunchSpell(&handle, player, spell, origin, angles);
			}
			return;
		}
		auto* caster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
		if (!caster)
			return;
		RE::TESObjectREFR* target = spell->GetDelivery() == RE::MagicSystem::Delivery::kSelf ? player : nullptr;
		for (int i = 0; i < a_projectiles; ++i)
			caster->CastSpellImmediate(spell, false, target, 1.0f, false, 0.0f, player);
	}

	void Mod::Strike(RE::Actor* a_target, std::string_view a_element, double a_damage)
	{
		const auto it = _hitSpells.find(a_element);
		auto*      caster = RE::PlayerCharacter::GetSingleton()->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
		if (a_damage < 0.5 || !caster || it == _hitSpells.end() || !it->second || it->second->effects.empty())
			return;
		it->second->effects[0]->effectItem.magnitude = static_cast<float>(a_damage);
		caster->CastSpellImmediate(it->second, false, a_target, 1.0f, false, 0.0f, RE::PlayerCharacter::GetSingleton());
	}

	Blow Mod::LastBlow(RE::TESObjectREFR* a_target)
	{
		const auto* actor = a_target ? a_target->As<RE::Actor>() : nullptr;
		const auto* process = actor ? actor->GetActorRuntimeData().currentProcess : nullptr;
		const auto* hit = process && process->middleHigh ? process->middleHigh->lastHitData : nullptr;
		if (!hit)
			return {};
		const Blow blow{ hit->totalDamage, hit->flags.any(RE::HitData::Flag::kLeftHand) || (hit->attackData && hit->attackData->IsLeftAttack()), hit->weapon || !hit->sourceRef };
		if (hit->weapon || hit->sourceRef)
			logs::debug("blow with {:08X}: damage {:.1f}, flags {:X}, attack {}, from {:08X}", hit->weapon ? hit->weapon->GetFormID() : 0, hit->totalDamage, hit->flags.underlying(),
				hit->attackData ? hit->attackData->event.c_str() : "unknown", hit->sourceRef.native_handle());
		return blow;
	}

	void Mod::EffectLanded(RE::Actor* a_target, RE::FormID a_effect)
	{
		if (const auto it = _castOf.find(a_effect); it != _castOf.end())
			if (const auto spell = _spells.find(it->second); spell != _spells.end())
				Hit(a_target, spell->second->GetFormID());
	}

	void Mod::Hit(RE::Actor* a_target, RE::FormID a_source, Blow a_blow)
	{
		if (!_ready || !a_target)
			return;
		for (const auto& [element, spell] : _hitSpells)
			if (spell && spell->GetFormID() == a_source)
				return;  // our own added damage

		const ResolvedSkill* r = nullptr;
		double               damage = 0;
		bool                 left = false;
		std::string_view     element = "physical";
		if (const auto skill = _skillOf.find(a_source); skill != _skillOf.end()) {
			const auto cast = _casts.find(skill->second);
			if (cast == _casts.end() || Contains(cast->second.skill->tags, "healing"))
				return;
			r = &cast->second;
			damage = Stat(*r, "damage");
			for (const auto each : Forms::kElements)
				if (Contains(r->skill->tags, each))
					element = each;
		} else if (const auto* form = RE::TESForm::LookupByID(a_source); form && form->Is(RE::FormType::Weapon)) {
			auto* player = RE::PlayerCharacter::GetSingleton();
			left = a_blow.left || (player->GetEquippedObject(true) == form && player->GetEquippedObject(false) != form);
			damage = a_blow.damage;
			// Without a number from Skyrim, what the weapon says it does is close enough.
			if (auto* weapon = damage > 0 ? nullptr : player->GetEquippedEntryData(left))
				damage = player->GetDamage(weapon);
			const auto slot = _slots.find(left ? "off" : "main");
			if (slot != _slots.end() && slot->second.skill && IsPlain(slot->second))
				r = &slot->second;
		} else {
			return;
		}

		_seen = { _seen.hits + 1, damage, left };

		// What the gear adds to every hit.
		const auto total = [&](const std::string& a_stat) {
			const auto it = _totals.find(a_stat);
			return it == _totals.end() ? 0.0 : it->second;
		};
		std::map<std::string_view, double> extra;
		for (const auto& stat : _engine->GetContent().stats.All())
			if (stat.apply == "onHit")
				extra[stat.element] += total(stat.id) * stat.scale;
		Restore(RE::ActorValue::kHealth, total("healthOnHit"));
		Restore(RE::ActorValue::kMagicka, total("magickaOnHit"));
		Restore(RE::ActorValue::kStamina, total("staminaOnHit"));

		// What the skill's supports add.
		if (r) {
			auto*      values = a_target->AsActorValueOwner();
			const auto max = values->GetPermanentActorValue(RE::ActorValue::kHealth);
			if (IsPlain(*r)) {
				extra[element] += damage * (Stat(*r, "damage") / 100.0 - 1.0);
			}
			if (Stat(*r, "opener") > 0 && values->GetActorValue(RE::ActorValue::kHealth) + damage >= max * 0.99)
				extra[element] += damage * Stat(*r, "opener") / 100.0;
			if (Roll(Stat(*r, "critChance")))
				extra[element] += damage * (_engine->GetSettings().Num("skills.critMultiplier") / 100.0 - 1.0);
			for (const auto each : { "fire", "frost", "shock", "poison" })
				extra[each] += damage * Stat(*r, (std::string(each) + "Share").c_str()) / 100.0;
			Restore(RE::ActorValue::kHealth, Stat(*r, "healthOnHit"));
			Restore(Resource(*r->skill), Stat(*r, "resourceOnHit"));

			if (const double splash = damage * Stat(*r, "splash") / 100.0; splash > 0) {
				const float radius = static_cast<float>(_engine->GetSettings().Num("skills.splashRadius")) * kUnitsPerFoot;
				auto*       player = RE::PlayerCharacter::GetSingleton();
				RE::ProcessLists::GetSingleton()->ForEachHighActor([&](RE::Actor* a_other) {
					if (a_other && a_other != a_target && a_other != player && !a_other->IsDead() && a_other->IsHostileToActor(player) && a_other->GetPosition().GetDistance(a_target->GetPosition()) <= radius)
						Strike(a_other, element, splash);
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
		}
		if (a_target->IsDead())
			return;
		for (const auto& [each, amount] : extra) {
			if (amount != 0)
				logs::debug("hit {:08X} with {:08X} for {:.1f}: {:+.1f} {}", a_target->GetFormID(), a_source, damage, amount, each);
			Strike(a_target, each, amount);
		}
	}

	const char* Mod::Avoids()
	{
		if (!_ready)
			return nullptr;
		static const auto evaded = _engine->GetContent().String("hud.evaded"), blocked = _engine->GetContent().String("hud.blocked");
		return Roll(_evadeChance) ? evaded.c_str() : Roll(_blockChance) ? blocked.c_str() : nullptr;
	}

	bool Mod::AttackButton(const RE::ButtonEvent* a_event)
	{
		const auto* events = RE::UserEvents::GetSingleton();
		const auto& name = a_event->QUserEvent();
		const char* slot = name == events->rightAttack ? "main" : name == events->leftAttack ? "off" : nullptr;
		if (!slot || !InGameplay() || !RE::PlayerCharacter::GetSingleton()->AsActorState()->IsWeaponDrawn())
			return false;
		const auto it = _slots.find(slot);
		if (it == _slots.end() || IsPlain(it->second))
			return false;
		if (a_event->IsPressed())
			Fire(slot, a_event->IsDown());
		return true;
	}

	bool Mod::ShoutButton(const RE::ButtonEvent* a_event)
	{
		auto code = a_event->GetIDCode();
		if (a_event->GetDevice() == RE::INPUT_DEVICE::kGamepad)
			code = SKSE::InputMap::GamepadMaskToKeycode(code);
		const auto& settings = _engine->GetSettings();
		if (static_cast<int>(code) != settings.Int("keys.powerSkill") && static_cast<int>(code) != settings.Int("keys.padPower"))
			return false;
		const auto it = _slots.find("power");
		return _ready && it != _slots.end() && !IsPlain(it->second);
	}

	bool Mod::ReadyButton(const RE::ButtonEvent* a_event)
	{
		return _lootShown && a_event->GetDevice() == RE::INPUT_DEVICE::kKeyboard && static_cast<int>(a_event->GetIDCode()) == _engine->GetSettings().Int("keys.takeAll");
	}
}
