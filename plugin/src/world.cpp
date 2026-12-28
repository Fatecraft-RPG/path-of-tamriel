// What skills can ask about the world: who is where, and how they are doing.
#include "Mod.h"
#include "space.h"

#include <random>

namespace pot::game
{
	namespace
	{
		using AV = RE::ActorValue;

		RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }

		double Value(RE::Actor* a_actor, AV a_value) { return a_actor->AsActorValueOwner()->GetActorValue(a_value); }
		double Most(RE::Actor* a_actor, AV a_value) { return a_actor->AsActorValueOwner()->GetPermanentActorValue(a_value) + a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, a_value); }

		double Part(RE::Actor* a_actor, AV a_value) { return std::clamp(100 * Value(a_actor, a_value) / std::max(1.0, Most(a_actor, a_value)), 0.0, 100.0); }

		bool HasType(const RE::Actor* a_actor, std::string_view a_keyword)
		{
			const auto* race = a_actor->GetRace();
			return a_actor->HasKeywordString(a_keyword) || (race && race->HasKeywordString(a_keyword));
		}

		bool HasEffect(RE::Actor* a_actor, std::string_view a_keyword)
		{
			auto* effects = a_actor->AsMagicTarget()->GetActiveEffectList();
			if (!effects)
				return false;
			for (const auto* effect : *effects)
				if (effect && !effect->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled) && effect->effect && effect->effect->baseEffect && effect->effect->baseEffect->HasKeywordString(a_keyword))
					return true;
			return false;
		}

		/// The angle between where someone looks and a point, in degrees.
		float Off(RE::Actor* a_actor, const RE::NiPoint3& a_point)
		{
			const auto  way = Flat(a_point - a_actor->GetPosition());
			const float dot = std::clamp(way.Dot(Forward(a_actor->GetAngleZ())), -1.0f, 1.0f);
			return std::acos(dot) * 180.0f / std::numbers::pi_v<float>;
		}

		double Carried(RE::PlayerCharacter* a_player, const std::function<bool(RE::TESBoundObject&)>& a_wanted)
		{
			double count = 0;
			for (const auto& [object, data] : a_player->GetInventory(a_wanted))
				count += data.first;
			return count;
		}

		bool IsArmoured(RE::Actor* a_actor)
		{
			const auto* body = a_actor->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody);
			return (body && !body->IsClothing()) || Value(a_actor, AV::kDamageResist) >= 80;
		}
	}

	RE::Actor* Mod::Body(Who a_who)
	{
		auto* actor = a_who ? RE::TESForm::LookupByID<RE::Actor>(a_who) : nullptr;
		return actor && actor->Is3DLoaded() && !actor->IsDisabled() ? actor : nullptr;
	}

	bool Mod::IsEnemy(RE::Actor* a_actor)
	{
		auto* player = Player();
		if (!a_actor || a_actor == player || a_actor->IsDead() || !a_actor->Is3DLoaded() || a_actor->IsPlayerTeammate() || a_actor->IsGhost())
			return false;
		if (const auto master = a_actor->GetCommandingActor(); master && master.get() == player)
			return false;
		return a_actor->IsHostileToActor(player);
	}

	std::vector<RE::Actor*> Mod::Enemies()
	{
		std::vector<RE::Actor*> out;
		if (auto* lists = RE::ProcessLists::GetSingleton())
			lists->ForEachHighActor([&](RE::Actor* a_actor) {
				if (IsEnemy(a_actor))
					out.push_back(a_actor);
				return RE::BSContainer::ForEachResult::kContinue;
			});
		return out;
	}

	Aimed Mod::Aim()
	{
		constexpr float kFar = 100 * kUnitsPerFoot;
		RE::NiPoint3    from, way;
		Sight(from, way);
		const auto wall = Ray(from, from + way * kFar);
		const auto end = wall.value_or(from + way * kFar);
		auto*      player = Player();

		// The enemy closest to the line of sight. Others only count when the player looks straight at them.
		RE::Actor* best = nullptr;
		float      least = 1;
		if (auto* lists = RE::ProcessLists::GetSingleton())
			lists->ForEachHighActor([&](RE::Actor* a_actor) {
				if (!a_actor || a_actor == player || a_actor->IsDead() || !a_actor->Is3DLoaded() || a_actor->IsPlayerTeammate())
					return RE::BSContainer::ForEachResult::kContinue;
				const auto  middle = Middle(*a_actor);
				const float along = (middle - from).Dot(way);
				if (along <= 0 || along > kFar)
					return RE::BSContainer::ForEachResult::kContinue;
				const float width = HalfWidth(*a_actor), height = a_actor->GetHeight() * 0.5f;
				const auto  off = from + way * along - middle;
				const bool  enemy = IsEnemy(a_actor);
				const float slack = enemy ? 10 + along * 0.06f : 0;
				float       score = std::max(std::hypot(off.x, off.y) / (width + slack), std::abs(off.z) / (height + slack));
				if (!enemy)
					score += 0.5f;
				bool seen = false;
				if (score < least && player->HasLineOfSight(a_actor, seen)) {
					least = score;
					best = a_actor;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		if (best)
			return { best->GetFormID(), best->GetPosition() };
		// In the sky there is nothing to hit, so the ground below it counts.
		return { 0, wall ? end : Floor(end, 0, 200) };
	}

	double Mod::Roll()
	{
		thread_local std::mt19937 rng{ std::random_device{}() };
		return std::uniform_real_distribution<>(0, 1)(rng);
	}

	Spot Mod::Where(Who a_who)
	{
		const auto* actor = Body(a_who);
		return actor ? ToSpot(actor->GetPosition()) : Spot{};
	}

	Spot Mod::Place(const Scene& a_scene, const std::string& a_where, double a_distance)
	{
		auto*       player = Player();
		const float distance = static_cast<float>(a_distance) * kUnitsPerFoot;
		const auto  here = player->GetPosition();
		if (a_where == "target") {
			auto* target = Body(a_scene.target);
			return target ? ToSpot(target->IsDead() || target->IsInRagdollState() ? Middle(*target) : target->GetPosition()) : a_scene.spot;
		}
		if (a_where == "aim")
			return ToSpot(Aim().spot);
		if (a_where == "ahead" || a_where == "behind") {
			const auto way = Forward(player->GetAngleZ()) * (a_where == "ahead" ? distance : -distance);
			auto       chest = here;
			chest.z += 3 * kUnitsPerFoot;
			const auto end = Ray(chest, chest + way).value_or(chest + way);
			return ToSpot(Floor(end, 1, 30));
		}
		if (a_where == "above") {
			auto spot = a_scene.spot;
			spot.z += distance;
			return spot;
		}
		return ToSpot(here);
	}

	std::vector<Who> Mod::Find(const Scene& a_scene, const std::string& a_what, double a_range)
	{
		auto*       player = Player();
		const float range = static_cast<float>(a_range) * kUnitsPerFoot;
		const auto  centre = a_what == "front" ? player->GetPosition() : ToPoint(a_scene.spot);
		std::vector<std::pair<float, Who>> found;
		if (a_what == "corpses") {
			RE::TES::GetSingleton()->ForEachReferenceInRange(player, range + centre.GetDistance(player->GetPosition()) + 200, [&](RE::TESObjectREFR* a_ref) {
				auto* body = a_ref ? a_ref->As<RE::Actor>() : nullptr;
				if (body && body->IsDead() && body->Is3DLoaded() && !body->IsDisabled())
					if (const float distance = Reach(centre, *body); distance <= range)
						found.emplace_back(distance, body->GetFormID());
				return RE::BSContainer::ForEachResult::kContinue;
			});
		} else {
			for (auto* enemy : Enemies()) {
				if ((a_what == "others" && enemy->GetFormID() == a_scene.target) || (a_what == "front" && Off(player, enemy->GetPosition()) > 55 && Reach(centre, *enemy) > 30))
					continue;
				if (const float distance = Reach(centre, *enemy); distance <= range)
					found.emplace_back(distance, enemy->GetFormID());
			}
		}
		std::sort(found.begin(), found.end());
		std::vector<Who> out;
		for (const auto& [distance, who] : found)
			out.push_back(who);
		return out;
	}

	double Mod::Trait(Who a_who, const std::string& a_name)
	{
		using Ask = double (*)(Mod&, RE::Actor*);
		static const std::map<std::string, Ask, std::less<>> all{
			{ "health", [](Mod&, RE::Actor* a) { return Value(a, AV::kHealth); } },
			{ "healthMax", [](Mod&, RE::Actor* a) { return Most(a, AV::kHealth); } },
			{ "healthPart", [](Mod&, RE::Actor* a) { return Part(a, AV::kHealth); } },
			{ "stamina", [](Mod&, RE::Actor* a) { return Value(a, AV::kStamina); } },
			{ "staminaMax", [](Mod&, RE::Actor* a) { return Most(a, AV::kStamina); } },
			{ "staminaPart", [](Mod&, RE::Actor* a) { return Part(a, AV::kStamina); } },
			{ "magicka", [](Mod&, RE::Actor* a) { return Value(a, AV::kMagicka); } },
			{ "magickaMax", [](Mod&, RE::Actor* a) { return Most(a, AV::kMagicka); } },
			{ "magickaPart", [](Mod&, RE::Actor* a) { return Part(a, AV::kMagicka); } },
			{ "level", [](Mod&, RE::Actor* a) { return static_cast<double>(a->GetLevel()); } },
			{ "armour", [](Mod&, RE::Actor* a) { return std::max(0.0, Value(a, AV::kDamageResist)); } },
			{ "weight", [](Mod&, RE::Actor* a) { return static_cast<double>(a->GetEquippedWeight()); } },
			{ "size", [](Mod&, RE::Actor* a) { return std::clamp(a->GetHeight() / 128.0, 0.2, 8.0); } },
			{ "speed", [](Mod& m, RE::Actor* a) {
				 if (a->IsPlayerRef())
					 return static_cast<double>(m._now.speed);
				 RE::NiPoint3 speed;
				 a->GetLinearVelocity(speed);
				 return static_cast<double>(speed.Length() / kUnitsPerFoot);
			 } },
			{ "distance", [](Mod&, RE::Actor* a) { return static_cast<double>(Reach(Player()->GetPosition(), *a) / kUnitsPerFoot); } },
			{ "above", [](Mod&, RE::Actor* a) { return static_cast<double>((Player()->GetPositionZ() - a->GetPositionZ()) / kUnitsPerFoot); } },
			{ "attacking", [](Mod&, RE::Actor* a) { return a->IsAttacking() ? 1.0 : 0.0; } },
			{ "heavyAttack", [](Mod&, RE::Actor* a) { return a->IsPowerAttacking() ? 1.0 : 0.0; } },
			{ "blocking", [](Mod&, RE::Actor* a) { return a->IsBlocking() ? 1.0 : 0.0; } },
			{ "casting", [](Mod&, RE::Actor* a) { return a->IsCasting(nullptr) ? 1.0 : 0.0; } },
			{ "sneaking", [](Mod&, RE::Actor* a) { return a->AsActorState()->IsSneaking() ? 1.0 : 0.0; } },
			{ "sprinting", [](Mod&, RE::Actor* a) { return a->AsActorState()->IsSprinting() ? 1.0 : 0.0; } },
			{ "air", [](Mod& m, RE::Actor* a) {
				 if (a->IsPlayerRef())
					 return m._now.air ? 1.0 : 0.0;
				 return a->IsInMidair() || std::any_of(m._flights.begin(), m._flights.end(), [&](const auto& f) { return f.actor && f.id == a->GetFormID(); }) ? 1.0 : 0.0;
			 } },
			{ "water", [](Mod&, RE::Actor* a) { return a->IsInWater() ? 1.0 : 0.0; } },
			{ "down", [](Mod&, RE::Actor* a) { return a->IsInRagdollState() || a->AsActorState()->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal || a->AsActorState()->IsBleedingOut() || Value(a, AV::kParalysis) > 0 ? 1.0 : 0.0; } },
			{ "staggered", [](Mod&, RE::Actor* a) { return a->IsStaggering() || a->AsActorState()->IsStaggered() ? 1.0 : 0.0; } },
			{ "dead", [](Mod&, RE::Actor* a) { return a->IsDead() ? 1.0 : 0.0; } },
			{ "combat", [](Mod&, RE::Actor* a) { return a->IsInCombat() ? 1.0 : 0.0; } },
			{ "human", [](Mod&, RE::Actor* a) { return HasType(a, "ActorTypeNPC") ? 1.0 : 0.0; } },
			{ "animal", [](Mod&, RE::Actor* a) { return HasType(a, "ActorTypeAnimal") ? 1.0 : 0.0; } },
			{ "undead", [](Mod&, RE::Actor* a) { return HasType(a, "ActorTypeUndead") ? 1.0 : 0.0; } },
			{ "daedra", [](Mod&, RE::Actor* a) { return HasType(a, "ActorTypeDaedra") ? 1.0 : 0.0; } },
			{ "dragon", [](Mod&, RE::Actor* a) { return HasType(a, "ActorTypeDragon") ? 1.0 : 0.0; } },
			{ "giant", [](Mod&, RE::Actor* a) { return HasType(a, "ActorTypeGiant") ? 1.0 : 0.0; } },
			{ "armoured", [](Mod&, RE::Actor* a) { return IsArmoured(a) ? 1.0 : 0.0; } },
			{ "burning", [](Mod&, RE::Actor* a) { return HasEffect(a, "MagicDamageFire") ? 1.0 : 0.0; } },
			{ "slowed", [](Mod&, RE::Actor* a) { return Value(a, AV::kSpeedMult) < a->AsActorValueOwner()->GetBaseActorValue(AV::kSpeedMult) - 0.5 ? 1.0 : 0.0; } },
			{ "behind", [](Mod&, RE::Actor* a) { return Off(a, Player()->GetPosition()) > 110 ? 1.0 : 0.0; } },
			{ "facing", [](Mod&, RE::Actor* a) { return Off(a, Player()->GetPosition()) < 60 ? 1.0 : 0.0; } },
			{ "burden", [](Mod&, RE::Actor* a) { return static_cast<double>(a->GetWeightInContainer()); } },
			{ "burdenPart", [](Mod&, RE::Actor* a) { return 100.0 * a->GetWeightInContainer() / std::max(1.0, Value(a, AV::kCarryWeight)); } },
			{ "gold", [](Mod&, RE::Actor*) { return Carried(Player(), [](const RE::TESBoundObject& o) { return o.GetFormID() == 0xF; }); } },
			{ "food", [](Mod&, RE::Actor*) {
				 return Carried(Player(), [](const RE::TESBoundObject& o) {
					 const auto* potion = o.As<RE::AlchemyItem>();
					 return potion && potion->IsFood();
				 });
			 } },
			{ "arrows", [](Mod&, RE::Actor*) {
				 const auto* ammo = Player()->GetCurrentAmmo();
				 return ammo ? Carried(Player(), [&](const RE::TESBoundObject& o) { return o.GetFormID() == ammo->GetFormID(); }) : 0.0;
			 } },
			{ "weapon", [](Mod& m, RE::Actor*) { return m.Power(false); } },
			{ "hidden", [](Mod&, RE::Actor* a) {
				 if (!a->AsActorState()->IsSneaking() && Value(a, AV::kInvisibility) <= 0)
					 return 0.0;
				 const auto enemies = Enemies();
				 return std::none_of(enemies.begin(), enemies.end(), [&](RE::Actor* e) { return e->RequestDetectionLevel(a) > 0; }) ? 1.0 : 0.0;
			 } },
			{ "enemies", [](Mod&, RE::Actor*) {
				 const auto enemies = Enemies();
				 return static_cast<double>(std::count_if(enemies.begin(), enemies.end(), [](RE::Actor* e) { return e->IsInCombat(); }));
			 } },
			{ "fall", [](Mod& m, RE::Actor* a) { return m._now.air ? std::max(0.0, static_cast<double>(m._now.top - a->GetPositionZ()) / kUnitsPerFoot) : 0.0; } },
			{ "sprint", [](Mod& m, RE::Actor*) { return m._now.sprint; } },
			{ "still", [](Mod& m, RE::Actor*) { return m._now.still; } },
			{ "drawn", [](Mod& m, RE::Actor*) { return m._now.out ? m._clock - m._now.drawn : 0.0; } },
			{ "sinceBlock", [](Mod& m, RE::Actor*) { return m._clock - m._now.guard; } },
			{ "sinceShot", [](Mod& m, RE::Actor*) { return m._clock - m._now.shot; } },
			{ "sinceHurt", [](Mod& m, RE::Actor*) { return m._clock - m._now.hurt; } },
		};
		// Bodies may be gone by the time a slow skill gets to them. A dead one still answers.
		auto*      actor = a_who == kPlayer ? Player() : a_who ? RE::TESForm::LookupByID<RE::Actor>(a_who) : nullptr;
		const auto it = all.find(a_name);
		if (!actor || it == all.end())
			return a_name == "dead" ? 1 : 0;
		return it->second(*this, actor);
	}
}
