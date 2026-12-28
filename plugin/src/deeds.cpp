// Carries out what skills do in the world. core/src/script.cpp lists every one of these steps and what it can say.
#include "Mod.h"
#include "space.h"

namespace pot::game
{
	namespace
	{
		using AV = RE::ActorValue;
		using Source = RE::MagicSystem::CastingSource;

		constexpr float kGravity = 32 * kUnitsPerFoot;

		RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }
		RE::ActorValueOwner* Values(RE::Actor* a_actor) { return a_actor->AsActorValueOwner(); }

		float Random(float a_from, float a_to) { return a_from + (a_to - a_from) * static_cast<float>(Mod::Self().Roll()); }

		/// A point somewhere in a flat circle.
		RE::NiPoint3 Near(const RE::NiPoint3& a_point, float a_radius)
		{
			const float turn = Random(0, 2 * std::numbers::pi_v<float>);
			return a_point + Forward(turn) * (a_radius * std::sqrt(Random(0, 1)));
		}

		RE::NiPoint3 HandAt()
		{
			auto* player = Player();
			if (auto* hand = player->GetMagicCaster(Source::kRightHand))
				if (const auto* node = hand->GetMagicNode(); node && node->world.translate.GetDistance(player->GetPosition()) < 300)
					return node->world.translate;
			auto at = player->GetPosition();
			at.z += player->GetHeight() * 0.7f;
			return at;
		}

		bool IsLoose(const RE::TESBoundObject* a_object)
		{
			if (!a_object)
				return false;
			switch (a_object->GetFormType()) {
			case RE::FormType::Misc:
			case RE::FormType::Weapon:
			case RE::FormType::Armor:
			case RE::FormType::Ingredient:
			case RE::FormType::AlchemyItem:
			case RE::FormType::Book:
			case RE::FormType::Ammo:
			case RE::FormType::KeyMaster:
			case RE::FormType::SoulGem:
			case RE::FormType::Scroll:
			case RE::FormType::MovableStatic:
				return true;
			default:
				return false;
			}
		}

		bool IsDragon(const RE::Actor* a_actor) { return a_actor->HasKeywordString("ActorTypeDragon") || (a_actor->GetRace() && a_actor->GetRace()->HasKeywordString("ActorTypeDragon")); }

		RE::TESObjectWEAP* HeldWeapon(bool a_left)
		{
			auto* form = Player()->GetEquippedObject(a_left);
			return form ? form->As<RE::TESObjectWEAP>() : nullptr;
		}
	}

	void Mod::Act(const Scene& a_scene, const Deed& a_deed)
	{
		using Work = void (Mod::*)(const Scene&, const Deed&);
		static const std::map<std::string, Work, std::less<>> all{
			{ "damage", &Mod::DoDamage }, { "restore", &Mod::DoRestore }, { "launch", &Mod::DoLaunch }, { "stagger", &Mod::DoStagger }, { "afflict", &Mod::DoAfflict }, { "sway", &Mod::DoSway },
			{ "dash", &Mod::DoDash }, { "blink", &Mod::DoBlink }, { "cast", &Mod::DoCast }, { "shoot", &Mod::DoShoot }, { "staff", &Mod::DoStaff }, { "burst", &Mod::DoBurst }, { "glow", &Mod::DoGlow },
			{ "sound", &Mod::DoSound }, { "clutter", &Mod::DoClutter }, { "body", &Mod::DoBody }, { "drop", &Mod::DoDrop }, { "summon", &Mod::DoSummon }, { "forget", &Mod::DoForget }, { "noise", &Mod::DoNoise },
			{ "disarm", &Mod::DoDisarm }, { "strip", &Mod::DoStrip }, { "gold", &Mod::DoGold }, { "eat", &Mod::DoEat }, { "remember", &Mod::DoRemember }, { "recall", &Mod::DoRecall }, { "resize", &Mod::DoResize },
			{ "slowtime", &Mod::DoSlowTime }, { "wear", &Mod::DoWear }, { "soul", &Mod::DoSoul }, { "slay", &Mod::DoSlay }, { "ready", &Mod::DoReady }, { "say", &Mod::DoSay }
		};
		const auto it = all.find(a_deed.step->verb);
		if (it == all.end()) {
			logs::error("skills can't '{}' yet", a_deed.step->verb);
			return;
		}
		logs::debug("{}: {} on {:08X}", a_scene.skill && a_scene.skill->skill ? a_scene.skill->skill->id : "?", a_deed.step->verb, a_scene.target);
		++_tags["do:" + a_deed.step->verb];
		(this->*it->second)(a_scene, a_deed);
	}

	// ---- Health, strength and minds -------------------------------------------------------------

	void Mod::DoDamage(const Scene& a_scene, const Deed& a_deed)
	{
		auto*        target = Body(a_scene.target);
		const double amount = a_deed.Num("amount");
		if (!target || target->IsPlayerRef() || target->IsDead() || amount <= 0)
			return;
		const auto element = a_deed.Word("element", "physical");
		// Only a skill's own blows count as hits, not what they set off or what burns on.
		if (!a_scene.echo && a_scene.skill && a_scene.skill->skill && a_scene.skill->skill->trigger != "always" && !a_deed.step->numbers.contains("times")) {
			Landed(a_scene, target, amount, element, 0);
			return;
		}
		Scene scene = a_scene;
		scene.numbers.try_emplace("hit", amount);
		_lastHit[a_scene.target] = { std::move(scene), _clock };
		Strike(target, element, amount);
	}

	void Mod::DoRestore(const Scene& a_scene, const Deed& a_deed)
	{
		auto*       actor = Body(a_scene.target);
		const auto  what = a_deed.Word("what", "health");
		const float amount = static_cast<float>(a_deed.Num("amount"));
		if (!actor || actor->IsDead() || amount == 0)
			return;
		const bool stamina = what == "stamina" || (what == "resource" && a_scene.skill && a_scene.skill->skill && a_scene.skill->skill->resource == "stamina");
		const auto value = what == "health" ? AV::kHealth : stamina ? AV::kStamina : AV::kMagicka;
		if (amount > 0) {
			Values(actor)->RestoreActorValue(value, amount);
			return;
		}
		// Paying with health hurts, but never kills.
		const float have = Values(actor)->GetActorValue(value), least = value == AV::kHealth ? 1.0f : 0.0f;
		if (const float take = std::min(-amount, have - least); take > 0)
			Values(actor)->DamageActorValue(value, take);
	}

	void Mod::Stagger(RE::Actor* a_actor, double a_strength)
	{
		if (!a_actor || a_actor->IsDead() || a_actor->IsInRagdollState() || a_strength <= 0)
			return;
		const auto  way = Player()->GetPosition() - a_actor->GetPosition();
		const float off = std::atan2(way.x, way.y) - a_actor->GetAngleZ();
		const float turn = off / (2 * std::numbers::pi_v<float>);
		a_actor->SetGraphVariableFloat("staggerDirection", turn - std::floor(turn));
		a_actor->SetGraphVariableFloat("staggerMagnitude", static_cast<float>(std::clamp(a_strength, 0.0, 1.0)));
		a_actor->NotifyAnimationGraph("staggerStart");
	}

	void Mod::DoStagger(const Scene& a_scene, const Deed& a_deed)
	{
		if (auto* target = Body(a_scene.target); target && !target->IsPlayerRef())
			Stagger(target, a_deed.Num("strength", 0.5));
	}

	namespace
	{
		void Lay(RE::FormID a_spell, RE::Actor* a_target, double a_strength, double a_seconds)
		{
			auto* spell = Mod::OwnForm<RE::SpellItem>(a_spell);
			auto* caster = Player()->GetMagicCaster(Source::kInstant);
			if (!spell || spell->effects.empty() || !caster || a_seconds <= 0)
				return;
			spell->effects[0]->effectItem.magnitude = static_cast<float>(a_strength);
			spell->effects[0]->effectItem.duration = static_cast<std::uint32_t>(std::max(1.0, std::round(a_seconds)));
			caster->CastSpellImmediate(spell, true, a_target, 1.0f, false, 0.0f, Player());
		}
	}

	void Mod::DoAfflict(const Scene& a_scene, const Deed& a_deed)
	{
		auto*      target = Body(a_scene.target);
		const auto what = a_deed.Word("what");
		const auto it = std::find(Forms::kAfflictions.begin(), Forms::kAfflictions.end(), what);
		if (!target || target->IsPlayerRef() || target->IsDead() || it == Forms::kAfflictions.end())
			return;
		double amount = a_deed.Num("amount");
		if (what == "damage" || what == "attackSpeed")
			amount /= 100;
		Lay(Forms::kAffliction + static_cast<RE::FormID>(it - Forms::kAfflictions.begin()), target, amount, a_deed.Num("seconds"));
	}

	void Mod::DoSway(const Scene& a_scene, const Deed& a_deed)
	{
		auto*      target = Body(a_scene.target);
		const auto it = std::find(Forms::kMinds.begin(), Forms::kMinds.end(), a_deed.Word("what"));
		if (!target || target->IsPlayerRef() || target->IsDead() || it == Forms::kMinds.end())
			return;
		// For minds, the strength is the highest level that gives in.
		Lay(Forms::kMind + static_cast<RE::FormID>(it - Forms::kMinds.begin()), target, *it == "paralysis" ? 1 : 1000, a_deed.Num("seconds"));
	}

	void Mod::DoForget(const Scene&, const Deed&)
	{
		auto* lists = RE::ProcessLists::GetSingleton();
		for (auto* enemy : Enemies())
			enemy->StopCombat();
		if (lists)
			lists->StopCombatAndAlarmOnActor(Player(), false);
	}

	void Mod::DoNoise(const Scene& a_scene, const Deed& a_deed)
	{
		// Skyrim hears with an actor, so each of them hears it at the spot.
		for (auto* enemy : Enemies())
			if (auto* process = enemy->GetActorRuntimeData().currentProcess; process && enemy->GetPosition().GetDistance(ToPoint(a_scene.spot)) < 150 * kUnitsPerFoot)
				process->SetActorsDetectionEvent(Player(), ToPoint(a_scene.spot), static_cast<std::int32_t>(std::clamp(a_deed.Num("loudness", 40), 0.0, 1000.0)), nullptr);
	}

	void Mod::DoSlay(const Scene& a_scene, const Deed&)
	{
		auto* target = Body(a_scene.target);
		if (!target || target->IsPlayerRef() || target->IsDead() || target->IsEssential())
			return;
		Scene scene = a_scene;
		scene.numbers.try_emplace("hit", Values(target)->GetActorValue(AV::kHealth));
		_lastHit[a_scene.target] = { std::move(scene), _clock };
		target->KillImpl(Player(), Values(target)->GetActorValue(AV::kHealth) + 1, true, false);
	}

	void Mod::DoSoul(const Scene& a_scene, const Deed& a_deed)
	{
		const auto* target = a_scene.target ? RE::TESForm::LookupByID<RE::Actor>(a_scene.target) : nullptr;
		if (!target)
			return;
		const int size = std::max(1, static_cast<int>(target->GetSoulSize())), grade = std::clamp(size + static_cast<int>(std::lround(a_deed.Num("bonus"))), 1, 6);
		const auto key = MakeKey("soulgem", "", grade);
		_engine->GetState().Add(key, 1);
		for (const auto& gem : _engine->GetContent().soulGems.All())
			if (gem.grade == grade)
				Notify("+1 " + gem.name, "#b58ad9");
	}

	// ---- Throwing -------------------------------------------------------------------------------

	void Mod::Throw(RE::Actor* a_actor, const RE::NiPoint3& a_push, const Scene& a_scene, Steps a_landing)
	{
		if (!a_actor || a_actor->IsPlayerRef())
			return;
		// Dragons and whoever is mounted keep their feet, or have none.
		if (!a_actor->IsDead() && (IsDragon(a_actor) || a_actor->IsOnMount())) {
			Stagger(a_actor, 1);
			return;
		}
		if (!a_actor->IsDead() && !a_actor->IsInRagdollState())
			if (auto* process = a_actor->GetActorRuntimeData().currentProcess)
				process->KnockExplosion(a_actor, a_actor->GetPosition() - Flat(a_push) * 50.0f, 0.5f);
		std::erase_if(_flights, [&](const auto& f) { return f.id == a_actor->GetFormID() && !f.struck; });
		Flight flight;
		flight.ref = a_actor->GetHandle();
		flight.id = a_actor->GetFormID();
		flight.scene = a_scene;
		flight.landing = std::move(a_landing);
		flight.push = a_push;
		flight.began = _clock;
		flight.actor = true;
		flight.weight = 100 * std::pow(std::clamp(a_actor->GetHeight() / 128.0f, 0.3f, 5.0f), 2.0f);
		flight.scene.target = flight.id;
		_flights.push_back(std::move(flight));
	}

	void Mod::DoLaunch(const Scene& a_scene, const Deed& a_deed)
	{
		auto* target = a_scene.target ? RE::TESForm::LookupByID<RE::Actor>(a_scene.target) : nullptr;
		if (!target || !target->Is3DLoaded())
			return;
		const auto at = target->GetPosition();
		auto       way = at - ToPoint(a_scene.spot);
		way.z = 0;
		if (way.Length() < kUnitsPerFoot)
			way = at - Player()->GetPosition();
		const auto push = Flat(way) * static_cast<float>(a_deed.Num("away") - a_deed.Num("toward")) + RE::NiPoint3{ 0, 0, static_cast<float>(a_deed.Num("up")) };
		Throw(target, push * kUnitsPerFoot, a_scene, a_deed.Then("landing"));
	}

	void Mod::MoveFlights(float a_seconds)
	{
		if (_flights.empty())
			return;
		auto flights = std::exchange(_flights, {});
		std::vector<std::function<void()>> after;
		const auto enemies = Enemies();
		std::erase_if(flights, [&](Flight& f) {
			const auto ref = f.ref.get();
			if (!ref || ref->IsDisabled() || ref->IsMarkedForDeletion())
				return true;
			auto* actor = f.actor ? ref->As<RE::Actor>() : nullptr;
			if (f.waiting) {
				const double waited = _clock - f.began;
				if (waited > 5)
					return true;
				if (!ref->Is3DLoaded())
					return false;
				if (f.kill && !f.fits) {
					// Only now is it known how big it is. Stuck in a ceiling, the game would throw it across the room.
					f.fits = true;
					const auto  spot = ToPoint(f.scene.spot);
					const float tall = actor->GetHeight();
					auto        start = ref->GetPosition();
					if (const auto roof = Ray(spot + RE::NiPoint3{ 0, 0, 60 }, start + RE::NiPoint3{ 0, 0, tall })) {
						start.z = std::max(spot.z + 10, std::min(start.z, roof->z - tall - 20));
						ref->SetPosition(start);
					}
					_notes.push_back(std::format("{:08X} is {:.0f} ft tall and starts {:.0f} ft up", f.id, tall / kUnitsPerFoot, (start.z - spot.z) / kUnitsPerFoot));
					return false;
				}
				if (f.kill) {
					f.kill = false;
					actor->KillImpl(nullptr, 0, false, true);
					ref->SetActivationBlocked(true);
					f.began = _clock;
					return false;
				}
				if (actor && !actor->IsInRagdollState() && !(actor->IsDead() && waited > 0.15)) {
					if (waited < 0.6)
						return false;
					// Whoever can't be knocked over is at least shoved.
					actor->ApplyCurrent(0.3f, RE::hkVector4(f.push * RE::bhkWorld::GetWorldScale()));
					Stagger(actor, 1);
					_notes.push_back(std::format("{:08X} kept its feet", f.id));
					return true;
				}
				if (!actor && ref->Get3D())
					ref->Get3D()->SetMotionType(RE::hkpMotion::MotionType::kDynamic, true, false, true);
				if (!Push(*ref, f.push)) {
					if (waited > 1)
						_notes.push_back(std::format("{:08X} can't be moved", f.id));
					return waited > 1;
				}
				f.waiting = false;
				f.moved = _clock;
				f.last = Middle(*ref);
				f.top = f.last.z;
				f.speed = f.push;
				return false;
			}
			const double age = _clock - f.moved;
			RE::NiPoint3 at, speed;
			if (!Drift(*ref, at, speed))
				return true;
			// The first moment still belongs to whatever knocked it over.
			if (age < 0.05) {
				Push(*ref, f.push);
				return false;
			}
			f.top = std::max(f.top, at.z);
			const float before = std::hypot(f.speed.x, f.speed.y), now = std::hypot(speed.x, speed.y);
			const bool  slam = before > 14 * kUnitsPerFoot && now < before * 0.45f;
			const bool  down = f.speed.z < -4 * kUnitsPerFoot && speed.z > f.speed.z * 0.4f;
			f.last = at;
			f.speed = speed;

			if (f.struck && speed.Length() > 8 * kUnitsPerFoot)
				for (auto* enemy : enemies) {
					if (enemy->GetFormID() == f.id || f.touched.contains(enemy->GetFormID()) || Reach(at, *enemy) > 2.5f * kUnitsPerFoot)
						continue;
					f.touched.insert(enemy->GetFormID());
					Scene scene = f.scene;
					scene.target = enemy->GetFormID();
					scene.spot = ToSpot(enemy->GetPosition());
					scene.numbers["weight"] = f.weight;
					after.emplace_back([this, scene, steps = f.struck] { _runner.Run(steps, scene); });
				}
			if (!(age > 0.2 && (slam || down || (speed.Length() < 2 * kUnitsPerFoot && age > 0.5))) && age < 8)
				return false;
			if (f.landing) {
				Scene scene = f.scene;
				scene.spot = ToSpot(Floor(at, 2, 6));
				scene.numbers["fall"] = std::max(0.0f, f.top - at.z) / kUnitsPerFoot;
				scene.numbers["slam"] = slam ? 1 : 0;
				scene.numbers["weight"] = f.weight;
				after.emplace_back([this, scene, steps = f.landing] { _runner.Run(steps, scene); });
			}
			_notes.push_back(std::format("{:08X} flew {:.1f} s, fell {:.1f} ft{}, now {:.0f} ft from you", f.id, age, (f.top - at.z) / kUnitsPerFoot, slam ? ", into something" : "", at.GetDistance(Player()->GetPosition()) / kUnitsPerFoot));
			return true;
		});
		_flights.insert(_flights.begin(), std::make_move_iterator(flights.begin()), std::make_move_iterator(flights.end()));
		for (const auto& work : after)
			work();
		static_cast<void>(a_seconds);
	}

	RE::NiPointer<RE::TESObjectREFR> Mod::Create(RE::TESBoundObject* a_base, const RE::NiPoint3& a_at, double a_seconds, const RE::NiPoint3& a_turn)
	{
		auto* player = Player();
		auto* cell = player->GetParentCell();
		if (!a_base || !cell)
			return nullptr;
		if (cell->IsExteriorCell())
			if (auto* there = RE::TES::GetSingleton()->GetCell(a_at))
				cell = there;
		const auto handle = RE::TESDataHandler::GetSingleton()->CreateReferenceAtLocation(a_base, a_at, a_turn, cell, player->GetWorldspace(), nullptr, nullptr, RE::ObjectRefHandle(), false, true);
		if (a_seconds > 0 && handle)
			_litter.push_back({ _clock + a_seconds, handle });
		return handle.get();
	}

	void Mod::DoClutter(const Scene& a_scene, const Deed& a_deed)
	{
		const auto  centre = ToPoint(a_scene.spot);
		const float range = static_cast<float>(a_deed.Num("range", 15)) * kUnitsPerFoot;
		const auto  most = static_cast<std::size_t>(std::max(0, _engine->GetSettings().Int("skills.clutter")));
		std::vector<std::pair<float, RE::TESObjectREFR*>> found;
		RE::TES::GetSingleton()->ForEachReferenceInRange(Player(), range + centre.GetDistance(Player()->GetPosition()), [&](RE::TESObjectREFR* a_ref) {
			if (a_ref && !a_ref->IsDisabled() && a_ref->Is3DLoaded() && IsLoose(a_ref->GetBaseObject()) && std::none_of(_flights.begin(), _flights.end(), [&](const auto& f) { return f.id == a_ref->GetFormID(); }))
				if (const float distance = a_ref->GetPosition().GetDistance(centre); distance <= range)
					found.emplace_back(distance, a_ref);
			return RE::BSContainer::ForEachResult::kContinue;
		});
		std::sort(found.begin(), found.end());
		if (found.size() > most)
			found.resize(most);

		const auto  aim = ToPoint(a_scene.spot).GetDistance(Player()->GetPosition()) < 1 ? Aim() : Aimed{ a_scene.target, ToPoint(a_scene.spot) };
		const float speed = static_cast<float>(a_deed.Num("speed")) * kUnitsPerFoot, up = static_cast<float>(a_deed.Num("up")) * kUnitsPerFoot;
		const bool  aimed = a_deed.Word("way", "forward") == "aim";
		const auto  send = [&](RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_from) {
			Flight flight;
			flight.ref = a_ref->GetHandle();
			flight.id = a_ref->GetFormID();
			flight.scene = a_scene;
			flight.struck = a_deed.Then("struck");
			const auto  way = aimed ? Flat(aim.spot - a_from) : Forward(Player()->GetAngleZ() + Random(-0.15f, 0.15f));
			const float distance = aimed ? std::hypot(aim.spot.x - a_from.x, aim.spot.y - a_from.y) : 0;
			flight.push = way * (speed * Random(0.85f, 1.1f));
			// Aimed things rise just enough to come down where they are meant to.
			flight.push.z = up + (aimed && speed > 0 ? std::clamp((aim.spot.z - a_from.z) / std::max(distance, 50.0f) * speed + distance / speed * kGravity / 2 - up, 0.0f, speed) : 0);
			flight.began = _clock;
			flight.weight = std::max(1.0f, a_ref->GetBaseObject()->GetWeight());
			_flights.push_back(std::move(flight));
		};
		for (const auto& [distance, ref] : found)
			send(ref, ref->GetPosition());

		// In an empty room, the skill brings its own.
		const auto list = _engine->GetContent().classification.value("clutter", Json::array());
		const int  spare = std::min(static_cast<int>(most), static_cast<int>(std::lround(a_deed.Num("spare")))) - static_cast<int>(found.size());
		for (int i = 0; i < spare && !list.empty(); ++i) {
			auto* form = FindForm(list[static_cast<std::size_t>(Roll() * static_cast<double>(list.size())) % list.size()].get<std::string>());
			auto* base = form ? form->As<RE::TESBoundObject>() : nullptr;
			auto  at = Player()->GetPosition() + Forward(Player()->GetAngleZ() + Random(-1.2f, 1.2f)) * Random(40, 90);
			at.z += Random(50, 120);
			if (const auto ref = Create(base, at, 20))
				send(ref.get(), at);
		}
		_notes.push_back(std::format("threw {} things and {} of its own", found.size(), std::max(0, spare)));
	}

	void Mod::DoBody(const Scene& a_scene, const Deed& a_deed)
	{
		const auto bodies = Find(a_scene, "corpses", a_deed.Num("range", 15));
		auto*      body = bodies.empty() ? nullptr : RE::TESForm::LookupByID<RE::Actor>(bodies.front());
		if (!body) {
			_runner.Run(a_deed.Then("none"), a_scene);
			return;
		}
		const auto aim = Aim();
		auto       way = aim.spot - body->GetPosition();
		way.z = 0;
		const auto  flat = way.Length() < 4 * kUnitsPerFoot || aim.who == body->GetFormID() ? Flat(body->GetPosition() - Player()->GetPosition()) : Flat(way);
		Scene       scene = a_scene;
		auto        push = flat * static_cast<float>(a_deed.Num("speed")) + RE::NiPoint3{ 0, 0, static_cast<float>(a_deed.Num("up")) };
		Throw(body, push * kUnitsPerFoot, scene, a_deed.Then("landing"));
		if (!_flights.empty() && _flights.back().id == body->GetFormID()) {
			_flights.back().struck = a_deed.Then("struck");
			_flights.back().scene.target = 0;
		}
	}

	void Mod::DoDrop(const Scene& a_scene, const Deed& a_deed)
	{
		auto* form = FindForm(a_deed.Word("form"));
		auto* base = form ? form->As<RE::TESBoundObject>() : nullptr;
		if (!base)
			return;
		const int    count = std::clamp(static_cast<int>(std::lround(a_deed.Num("count", 1))), 1, 40);
		const auto   spot = ToPoint(a_scene.spot);
		const float  spread = static_cast<float>(a_deed.Num("spread")) * kUnitsPerFoot;
		const double seconds = std::clamp(a_deed.Num("seconds", 20), 2.0, 600.0);
		for (int i = 0; i < count; ++i) {
			auto at = spread > 0 ? Near(spot, spread) : spot;
			at.z += (static_cast<float>(a_deed.Num("height", 30)) + (count > 1 ? Random(0, 8) : 0)) * kUnitsPerFoot;
			// Below a low ceiling, it starts right under that.
			const float tall = std::clamp(static_cast<float>(base->boundData.boundMax.z), 40.0f, 500.0f);
			if (const auto roof = Ray(spot + RE::NiPoint3{ 0, 0, 60 }, at + RE::NiPoint3{ 0, 0, tall }))
				at.z = std::max(spot.z + 20, roof->z - tall);
			const auto ref = Create(base, at, seconds, { 0, 0, Random(0, 6.28f) });
			if (!ref)
				continue;
			Flight flight;
			flight.ref = ref->GetHandle();
			flight.id = ref->GetFormID();
			flight.scene = a_scene;
			flight.landing = a_deed.Then("landing");
			flight.push = { 0, 0, -static_cast<float>(a_deed.Num("speed", 25)) * kUnitsPerFoot };
			flight.began = _clock;
			flight.actor = flight.kill = base->Is(RE::FormType::NPC);
			flight.weight = std::max(1.0f, base->GetWeight());
			if (flight.actor)
				_filled.insert(flight.id);  // no loot from the sky
			_flights.push_back(std::move(flight));
		}
	}

	// ---- Moving the player ----------------------------------------------------------------------

	void Mod::DoDash(const Scene& a_scene, const Deed& a_deed)
	{
		auto* player = Player();
		if (player->IsOnMount() || !player->GetCharController())
			return;
		const auto  way = a_deed.Word("way", "forward");
		const auto  here = player->GetPosition();
		const float speed = static_cast<float>(a_deed.Num("speed")) * kUnitsPerFoot, up = static_cast<float>(a_deed.Num("up")) * kUnitsPerFoot;
		Dash        dash;
		dash.scene = a_scene;
		dash.landing = a_deed.Then("landing");
		dash.began = _clock;
		dash.from = dash.last = here;
		dash.top = here.z;
		double seconds = std::clamp(a_deed.Num("seconds", 0.35), 0.05, 5.0);
		auto   direction = Forward(player->GetAngleZ());
		if (way == "back")
			direction = -direction;
		if (way == "move")
			if (const auto* controls = RE::PlayerControls::GetSingleton()) {
				const auto& move = controls->data.moveInputVec;
				const float turn = player->GetAngleZ();
				direction = std::hypot(move.x, move.y) > 0.1f ? Flat(Forward(turn) * move.y + Forward(turn + std::numbers::pi_v<float> / 2) * move.x) : -direction;
			}
		if (way == "target" || way == "spot" || way == "aim") {
			const auto* target = Body(a_scene.target);
			const auto  goal = way == "target" && target ? target->GetPosition() : ToPoint(a_scene.spot);
			const auto  line = goal - here;
			direction = way == "aim" ? Flat(line) : line / std::max(1.0f, line.Length());
			if (way != "aim")
				seconds = std::min(4.0, static_cast<double>(line.Length() / std::max(1.0f, speed)) + 0.15);
			dash.target = way == "target" && target ? a_scene.target : 0;
			dash.scene.spot = ToSpot(goal);
		}
		dash.speed = direction * (way == "up" ? 0.0f : speed);
		dash.speed.z += up;
		dash.until = _clock + seconds;
		dash.rising = up != 0;
		if (_engine->GetSettings().Flag("skills.playerFall"))
			_softUntil = _clock + 12;
		_dash = std::move(dash);
	}

	void Mod::MoveDash(float a_seconds)
	{
		if (!_dash || a_seconds <= 0)
			return;
		auto&       d = *_dash;
		auto*       player = Player();
		auto*       controller = player->GetCharController();
		const auto  at = player->GetPosition();
		const double age = _clock - d.began;
		const float flat = std::hypot(d.speed.x, d.speed.y);
		d.top = std::max(d.top, at.z);
		d.gone = std::hypot(at.x - d.from.x, at.y - d.from.y);
		const bool guided = d.speed.z != 0 && !d.rising;  // along a line through the air
		const auto goal = ToPoint(d.scene.spot);
		const auto* target = Body(d.target);
		if (d.target || guided)
			d.over = d.over || (target ? Reach(at, *const_cast<RE::Actor*>(target)) < 4 * kUnitsPerFoot : at.GetDistance(goal) < 5 * kUnitsPerFoot);
		if (!d.rising && _clock >= d.until)
			d.over = true;
		if (d.rising && ((age > 0.5 && !_now.air) || age > 6))
			d.over = true;

		// Skyrim ignores a push that comes from outside, so the player is carried, a little further every frame.
		if (!d.over && (_clock < d.until || (d.rising && _now.air))) {
			auto step = d.speed * a_seconds;
			if (flat > 0) {
				const auto chest = at + RE::NiPoint3{ 0, 0, 70 };
				if (Ray(chest, chest + RE::NiPoint3{ step.x, step.y, 0 } + Flat(d.speed) * 30.0f)) {
					d.over = !d.rising;
					step.x = step.y = 0;
				}
			}
			d.meant += flat * a_seconds;
			auto next = at + step;
			if (d.rising) {
				d.speed.z -= kGravity * a_seconds;
				if (const auto ground = Ray(at + RE::NiPoint3{ 0, 0, 60 }, next); ground && d.speed.z < 0) {
					next = *ground;
					d.over = true;
				}
			} else if (!guided) {
				next = Floor(next, 3, 5);
			}
			player->SetPosition(next, true);
			if (controller)
				controller->SetLinearVelocityImpl(RE::hkVector4(0.0f, 0.0f, 0.0f, 0.0f));
		}
		d.last = at;
		if (!d.over)
			return;

		const Dash done = std::move(*_dash);
		_dash.reset();
		_notes.push_back(std::format("dash: {:.0f} ft of {:.0f} in {:.2f} s, {:.0f} ft up", done.gone / kUnitsPerFoot, done.meant / kUnitsPerFoot, age, (done.top - done.from.z) / kUnitsPerFoot));
		_softUntil = std::min(_softUntil, _clock + 1);
		if (done.landing) {
			Scene scene = done.scene;
			scene.spot = ToSpot(at);
			scene.numbers["fall"] = std::max(0.0f, done.top - at.z) / kUnitsPerFoot;
			_runner.Run(done.landing, scene);
		}
	}

	void Mod::DoBlink(const Scene& a_scene, const Deed& a_deed)
	{
		auto*      player = Player();
		auto*      target = Body(a_scene.target);
		const auto to = a_deed.Word("to");
		const auto here = player->GetPosition();
		const auto lift = RE::NiPoint3{ 0, 0, 60 };
		const auto face = [&](const RE::NiPoint3& a_point) {
			const auto way = a_point - player->GetPosition();
			player->SetHeading(std::atan2(way.x, way.y));
		};
		if (to == "ahead") {
			const auto  way = Forward(player->GetAngleZ());
			const float reach = static_cast<float>(a_deed.Num("distance", 15)) * kUnitsPerFoot;
			if (a_deed.Num("through") == 0) {
				const auto end = Ray(here + lift, here + lift + way * reach);
				player->SetPosition(Floor(end ? *end - way * 30.0f : here + way * reach, 3, 10), true);
				return;
			}
			// The far side only counts if someone could stand there.
			for (float distance = reach; distance > 5 * kUnitsPerFoot; distance -= kUnitsPerFoot) {
				auto point = here + way * distance;
				if (!Walkable(point, 10 * kUnitsPerFoot))
					continue;
				player->SetPosition(Floor(point, 2, 4), true);
				return;
			}
			Notify(_engine->GetContent().String("skill.no-room"), "#d98a7a");
			if (a_scene.skill && a_scene.skill->skill) {
				_cooldowns.erase(a_scene.skill->skill->id);
				Values(player)->RestoreActorValue(a_scene.skill->skill->resource == "stamina" ? AV::kStamina : AV::kMagicka, static_cast<float>(a_scene.skill->Stat("cost")));
				ShowSkills();
			}
			return;
		}
		if (!target || target == player)
			return;
		const auto  there = target->GetPosition();
		const float gap = HalfWidth(*target) + 3 * kUnitsPerFoot;
		if (to == "swap") {
			target->SetPosition(here, true);
			player->SetPosition(there, true);
			face(here);
			return;
		}
		auto side = to == "behind" ? -Forward(target->GetAngleZ()) : Flat(here - there);
		// With its back to a wall, there is only room beside it or in front.
		for (const float turn : { 0.0f, 0.8f, -0.8f, 1.6f, -1.6f, 3.1f }) {
			const float heading = std::atan2(side.x, side.y) + turn;
			const auto  way = Forward(heading);
			if (Ray(there + lift, there + lift + way * (gap + 20)))
				continue;
			player->SetPosition(Floor(there + way * gap, 3, 6), true);
			face(there);
			return;
		}
	}

	void Mod::DoRemember(const Scene&, const Deed&)
	{
		auto* player = Player();
		_memory = { player->GetPosition(), player->GetAngle(), player->GetParentCell() && player->GetParentCell()->IsInteriorCell() ? player->GetParentCell()->GetFormID() : 0, player->GetWorldspace() ? player->GetWorldspace()->GetFormID() : 0,
			Values(player)->GetActorValue(AV::kHealth), Values(player)->GetActorValue(AV::kMagicka), Values(player)->GetActorValue(AV::kStamina), true };
	}

	void Mod::DoRecall(const Scene& a_scene, const Deed& a_deed)
	{
		auto*      player = Player();
		const auto cell = player->GetParentCell() && player->GetParentCell()->IsInteriorCell() ? player->GetParentCell()->GetFormID() : 0;
		const auto world = player->GetWorldspace() ? player->GetWorldspace()->GetFormID() : 0;
		if (!_memory.set || _memory.cell != cell || _memory.world != world || _memory.at.GetDistance(player->GetPosition()) > 500 * kUnitsPerFoot) {
			_runner.Run(a_deed.Then("none"), a_scene);
			return;
		}
		player->SetPosition(_memory.at, true);
		player->SetHeading(_memory.angle.z);
		for (const auto& [value, had] : { std::pair{ AV::kHealth, _memory.health }, std::pair{ AV::kMagicka, _memory.magicka }, std::pair{ AV::kStamina, _memory.stamina } })
			if (const float missing = had - Values(player)->GetActorValue(value); missing > 0)
				Values(player)->RestoreActorValue(value, missing);
		_now.top = _memory.at.z;
	}

	// ---- Spells, arrows and staffs --------------------------------------------------------------

	std::vector<Lane> Mod::Lanes(const Scene& a_scene, const Deed& a_deed, int a_count, double a_fan) const
	{
		const auto  from = a_deed.Word("from", "self"), to = a_deed.Word("to", "aim");
		auto*       target = Body(a_scene.target);
		const auto  spot = ToPoint(a_scene.spot);
		const float height = static_cast<float>(a_deed.Num("height", 30)) * kUnitsPerFoot;
		const float spread = a_deed.numbers.contains("spread") ? static_cast<float>(a_deed.Num("spread")) : 0;
		const bool  above = from == "above";
		std::vector<RE::Actor*> crowd;
		if (to == "near")
			crowd = Enemies();
		if (!crowd.empty()) {
			const auto here = Player()->GetPosition();
			std::sort(crowd.begin(), crowd.end(), [&](RE::Actor* a, RE::Actor* b) { return Reach(here, *a) < Reach(here, *b); });
			std::erase_if(crowd, [&](RE::Actor* a) { return Reach(here, *a) > 100 * kUnitsPerFoot; });
		}

		std::vector<Lane> out;
		for (int i = 0; i < a_count; ++i) {
			auto* who = crowd.empty() ? target : crowd[static_cast<std::size_t>(i) % crowd.size()];
			Lane  lane;
			lane.hand = from == "self";
			lane.target = who && !who->IsPlayerRef() ? who->GetFormID() : 0;
			const auto body = who ? Middle(*who) : spot;
			lane.from = lane.hand ? HandAt() : from == "target" || from == "behind" ? body : spot;
			if (from == "spot")
				lane.from.z += 0.7f * kUnitsPerFoot;
			const auto line = Flat(body - Player()->GetPosition());
			if (from == "behind")
				lane.from += line * (who ? HalfWidth(*who) + 2 * kUnitsPerFoot : 0.0f);
			lane.to = to == "away" ? lane.from + line * 2000.0f : to == "spot" || !who ? spot : body;
			if (above) {
				const auto goal = to == "target" && who ? body : spot;
				const auto off = spread > 0 ? Near({}, spread * kUnitsPerFoot) : RE::NiPoint3{};
				lane.to = goal + off;
				lane.from = goal + off + RE::NiPoint3{ 0, 0, height };
				if (const auto roof = Ray(goal + RE::NiPoint3{ 0, 0, 60 }, lane.from))
					lane.from.z = roof->z - 20;
			} else if (const float fan = static_cast<float>(spread > 0 ? spread : a_fan) * std::numbers::pi_v<float> / 180; fan > 0 && a_count > 1 && crowd.empty()) {
				// Side by side for a few, and a loose cloud for steps that ask for a spread.
				const float turn = spread > 0 ? Random(-fan, fan) : (static_cast<float>(i) - static_cast<float>(a_count - 1) / 2) * fan;
				const float rise = spread > 0 ? Random(-fan, fan) / 3 : 0;
				const auto  way = lane.to - lane.from;
				const float length = std::max(300.0f, way.Length()), heading = std::atan2(way.x, way.y) + turn;
				lane.to = lane.from + Forward(heading) * std::hypot(way.x, way.y) + RE::NiPoint3{ 0, 0, way.z + length * rise };
				if (std::abs(turn) > 0.01f)
					lane.target = 0;
			}
			out.push_back(lane);
		}
		return out;
	}

	void Mod::CastAlong(RE::SpellItem* a_spell, const std::vector<Lane>& a_lanes)
	{
		auto*       player = Player();
		const auto* effect = a_spell->GetAVEffect();
		const auto* projectile = effect ? effect->data.projectileBase : nullptr;
		const auto  delivery = a_spell->GetDelivery();
		const bool  flies = projectile && delivery == RE::MagicSystem::Delivery::kAimed && (projectile->IsMissile() || projectile->IsArrow() || projectile->IsGrenade());
		for (const auto& lane : a_lanes) {
			if (flies) {
				RE::ProjectileHandle handle;
				RE::Projectile::LaunchSpell(&handle, player, a_spell, lane.from, Angles(lane.from, lane.to));
				continue;
			}
			RE::TESObjectREFR* target = delivery == RE::MagicSystem::Delivery::kSelf ? static_cast<RE::TESObjectREFR*>(player) : Body(lane.target);
			if (lane.hand || delivery == RE::MagicSystem::Delivery::kSelf) {
				if (auto* caster = player->GetMagicCaster(Source::kInstant))
					caster->CastSpellImmediate(a_spell, false, target, 1.0f, false, 0.0f, player);
				continue;
			}
			// Beams start at whoever casts them, so something invisible does.
			const auto marker = Create(RE::TESForm::LookupByID<RE::TESBoundObject>(0x3B), lane.from, 3, { Angles(lane.from, lane.to).x, 0, Angles(lane.from, lane.to).z });
			if (auto* caster = marker ? marker->GetMagicCaster(Source::kInstant) : nullptr) {
				_markers.insert(marker->GetFormID());
				caster->CastSpellImmediate(a_spell, false, target, 1.0f, false, 0.0f, player);
			}
		}
	}

	void Mod::DoCast(const Scene& a_scene, const Deed& a_deed)
	{
		const auto id = a_scene.skill && a_scene.skill->skill ? a_scene.skill->skill->id : "";
		auto       it = _verbSpells.find({ id, a_deed.Word("form") });
		if (it == _verbSpells.end())
			it = _verbSpells.find({ "", a_deed.Word("form") });
		if (it == _verbSpells.end())
			return;
		auto* spell = it->second;
		auto* main = spell->GetCostliestEffectItem();
		if (!main || !main->baseEffect)
			return;
		if (a_deed.numbers.contains("amount"))
			main->effectItem.magnitude = static_cast<float>(a_deed.Num("amount"));
		if (a_deed.numbers.contains("area"))
			main->effectItem.area = static_cast<std::uint32_t>(std::lround(a_deed.Num("area")));
		if (a_deed.numbers.contains("seconds"))
			main->effectItem.duration = static_cast<std::uint32_t>(std::lround(a_deed.Num("seconds")));
		_castOf[main->baseEffect->GetFormID()] = spell->GetFormID();
		_casts[spell->GetFormID()] = { a_scene, main->effectItem.magnitude };
		CastAlong(spell, Lanes(a_scene, a_deed, std::clamp(static_cast<int>(std::lround(a_deed.Num("count", 1))), 1, 50), _engine->GetSettings().Num("skills.spread")));
	}

	void Mod::DoStaff(const Scene& a_scene, const Deed& a_deed)
	{
		const auto id = a_scene.skill && a_scene.skill->skill ? a_scene.skill->skill->id : "";
		auto       it = _verbSpells.find({ id, "staff" });
		if (it == _verbSpells.end())
			it = _verbSpells.find({ "", "staff" });
		if (it == _verbSpells.end())
			return;
		auto*       spell = it->second;
		const bool  left = a_scene.left || !HeldWeapon(false) || !HeldWeapon(false)->IsStaff();
		const auto* weapon = HeldWeapon(left);
		const auto* entry = Player()->GetEquippedEntryData(left);
		const RE::MagicItem* source = entry ? entry->GetEnchantment() : nullptr;
		if (!source && weapon)
			source = weapon->formEnchanting;
		// A staff left standing goes on as the one it was.
		if (weapon && weapon->IsStaff() && source && _staffs[spell] != source) {
			Copy(spell, source, weapon->GetName());
			_staffs[spell] = source;
		}
		source = _staffs[spell];
		if (!source || spell->effects.empty())
			return;
		const float part = a_scene.skill ? static_cast<float>(a_scene.skill->Stat("damage")) / 100 : 1;
		for (std::uint32_t i = 0; i < spell->effects.size() && i < source->effects.size(); ++i)
			spell->effects[i]->effectItem.magnitude = source->effects[i]->effectItem.magnitude * part;
		if (const auto* main = spell->GetCostliestEffectItem(); main && main->baseEffect) {
			_castOf[main->baseEffect->GetFormID()] = spell->GetFormID();
			_casts[spell->GetFormID()] = { a_scene, main->baseEffect->data.primaryAV == AV::kHealth ? main->effectItem.magnitude : 0 };
		}
		CastAlong(spell, Lanes(a_scene, a_deed, std::clamp(static_cast<int>(std::lround(a_deed.Num("count", 1))), 1, 50), _engine->GetSettings().Num("skills.spread")));
	}

	void Mod::ShootAlong(const std::vector<Lane>& a_lanes, const Scene& a_scene, double a_part, bool a_same)
	{
		auto* player = Player();
		auto* weapon = HeldWeapon(false);
		auto* ammo = player->GetCurrentAmmo();
		if (!weapon || !ammo || !(weapon->IsBow() || weapon->IsCrossbow()))
			return;
		for (const auto& lane : a_lanes) {
			RE::ProjectileHandle handle;
			RE::Projectile::LaunchArrow(&handle, player, ammo, weapon, lane.from, Angles(lane.from, lane.to));
			const auto projectile = handle.get();
			if (!projectile)
				continue;
			projectile->GetProjectileRuntimeData().power = 1;
			Scene scene = a_scene;
			scene.echo = !a_same;
			_arrows[handle.native_handle()] = { std::move(scene), a_part, !a_same, _clock };
		}
	}

	void Mod::DoShoot(const Scene& a_scene, const Deed& a_deed)
	{
		// An arrow that goes on behind whoever it hit is still the same arrow.
		const bool same = a_deed.Word("from") == "behind" && a_deed.Word("to") == "away";
		ShootAlong(Lanes(a_scene, a_deed, std::clamp(static_cast<int>(std::lround(a_deed.Num("count", 1))), 1, 50), 4), a_scene, a_deed.Num("part", 100), same);
	}

	void Mod::DoSummon(const Scene&, const Deed& a_deed)
	{
		const auto it = _summons.find(a_deed.Word("form"));
		auto*      caster = Player()->GetMagicCaster(Source::kInstant);
		if (it == _summons.end() || it->second->effects.empty() || !caster)
			return;
		const double seconds = std::max(1.0, a_deed.Num("seconds", 30));
		it->second->effects[0]->effectItem.duration = static_cast<std::uint32_t>(std::lround(seconds));
		it->second->effects[0]->effectItem.magnitude = 1;
		if (auto* room = OwnForm<RE::BGSPerk>(Forms::kCrowd); room && !Player()->HasPerk(room))
			Player()->AddPerk(room, 1);
		_crowdUntil = std::max(_crowdUntil, _clock + seconds + 1);
		const int count = std::clamp(static_cast<int>(std::lround(a_deed.Num("count", 1))), 1, 20);
		for (int i = 0; i < count; ++i)
			After(i * 0.12, [spell = it->second] {
				if (auto* hand = Player()->GetMagicCaster(Source::kInstant))
					hand->CastSpellImmediate(spell, false, nullptr, 1.0f, false, 0.0f, Player());
			});
	}

	// ---- What the player sees and hears ---------------------------------------------------------

	void Mod::DoBurst(const Scene& a_scene, const Deed& a_deed)
	{
		const auto it = _bursts.find(a_deed.Word("form"));
		if (it == _bursts.end())
			return;
		auto at = ToPoint(a_scene.spot);
		at.z += 10;
		const float size = static_cast<float>(std::clamp(a_deed.Num("size", 100), 5.0, 500.0));
		if (const auto ref = Create(it->second, at, 0))
			ref->SetScale(size / 100);
		if (const float shake = static_cast<float>(_engine->GetSettings().Num("skills.shake")) / 100; shake > 0 && size >= 70)
			RE::ShakeCamera(std::min(1.0f, size / 250) * shake, at, 0.5f);
	}

	void Mod::DoGlow(const Scene& a_scene, const Deed& a_deed)
	{
		auto* actor = a_scene.target ? RE::TESForm::LookupByID<RE::Actor>(a_scene.target) : nullptr;
		auto* form = FindForm(a_deed.Word("form"));
		if (!actor || !actor->Is3DLoaded() || !form)
			return;
		const auto seconds = static_cast<float>(std::max(0.1, a_deed.Num("seconds")));
		if (auto* shader = form->As<RE::TESEffectShader>())
			actor->ApplyEffectShader(shader, seconds);
		else if (auto* art = form->As<RE::BGSArtObject>())
			actor->ApplyArtObject(art, seconds);
	}

	void Mod::DoSound(const Scene& a_scene, const Deed& a_deed)
	{
		auto* form = FindForm(a_deed.Word("form"));
		auto* sound = form ? form->As<RE::BGSSoundDescriptorForm>() : nullptr;
		auto* audio = RE::BSAudioManager::GetSingleton();
		if (!sound || !audio)
			return;
		RE::BSSoundHandle handle;
		audio->GetSoundHandle(handle, sound);
		if (!handle.IsValid())
			return;
		handle.SetPosition(ToPoint(a_scene.spot));
		handle.Play();
	}

	void Mod::DoSay(const Scene&, const Deed& a_deed)
	{
		Notify(_engine->GetContent().String(a_deed.Word("text")));
	}

	void Mod::DoWear(const Scene& a_scene, const Deed& a_deed)
	{
		auto*       actor = Body(a_scene.target);
		const auto* form = FindForm(a_deed.Word("form"));
		const auto* model = form ? skyrim_cast<const RE::TESModel*>(form) : nullptr;
		if (!actor || !model || !model->GetModel() || _hats.contains(a_scene.target))
			return;
		auto*       head = actor->GetNodeByName("NPC Head [Head]");
		auto*       node = head ? head->AsNode() : nullptr;
		RE::NiPointer<RE::NiNode> loaded;
		if (!node || RE::BSModelDB::Demand(model->GetModel(), loaded, {}) != RE::BSResource::ErrorCode::kNone || !loaded)
			return;
		auto* copy = loaded->Clone();
		auto* hat = copy ? copy->AsNode() : nullptr;
		if (!hat)
			return;
		RE::NiPointer<RE::NiAVObject> keep(hat);
		// It is only for show, so nothing of it may be solid.
		RE::BSVisit::TraverseScenegraphObjects(hat, [](RE::NiAVObject* a_part) {
			a_part->collisionObject.reset();
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		hat->local.translate = { 0, 0, 14 };
		hat->local.rotate = RE::NiMatrix3();
		hat->local.rotate.entry[1][1] = hat->local.rotate.entry[2][2] = -1;  // upside down
		node->AttachChild(hat, true);
		RE::NiUpdateData update;
		node->Update(update);
		_hats[a_scene.target] = { std::move(keep), _clock + a_deed.Num("seconds") };
	}

	void Mod::DoResize(const Scene& a_scene, const Deed& a_deed)
	{
		auto* actor = Body(a_scene.target);
		if (!actor || actor->IsPlayerRef())
			return;
		const auto [it, fresh] = _sizes.try_emplace(a_scene.target, static_cast<float>(actor->GetReferenceRuntimeData().refScale) / 100, 0.0);
		it->second.second = _clock + a_deed.Num("seconds");
		actor->SetScale(it->second.first * static_cast<float>(std::clamp(a_deed.Num("size"), 10.0, 400.0)) / 100);
	}

	void Mod::DoSlowTime(const Scene&, const Deed& a_deed)
	{
		const float speed = static_cast<float>(std::clamp(a_deed.Num("speed"), 1.0, 100.0)) / 100;
		RE::BSTimer::GetSingleton()->SetGlobalTimeMultiplier(speed, true);
		_slowUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<int>(a_deed.Num("seconds") * 1000));
	}

	// ---- Belongings -----------------------------------------------------------------------------

	void Mod::DoDisarm(const Scene& a_scene, const Deed& a_deed)
	{
		auto* target = Body(a_scene.target);
		auto* form = target && !target->IsPlayerRef() ? target->GetEquippedObject(false) : nullptr;
		auto* weapon = form ? form->As<RE::TESObjectWEAP>() : nullptr;
		if (!weapon || weapon->IsHandToHandMelee() || weapon->IsBound())
			return;
		auto at = Middle(*target);
		at.z += 20;
		auto*      entry = target->GetEquippedEntryData(false);
		auto*      list = entry && entry->extraLists && !entry->extraLists->empty() ? entry->extraLists->front() : nullptr;
		const auto handle = target->DropObject(weapon, list, 1, &at);
		const auto ref = handle.get();
		if (!ref)
			return;
		Flight flight;
		flight.ref = handle;
		flight.id = ref->GetFormID();
		flight.scene = a_scene;
		flight.push = (Flat(target->GetPosition() - Player()->GetPosition()) + RE::NiPoint3{ 0, 0, 0.7f }) * (static_cast<float>(a_deed.Num("speed", 18)) * kUnitsPerFoot);
		flight.began = _clock;
		_flights.push_back(std::move(flight));
	}

	void Mod::DoStrip(const Scene& a_scene, const Deed&)
	{
		using Slot = RE::BGSBipedObjectForm::BipedObjectSlot;
		auto* target = Body(a_scene.target);
		if (!target || target->IsPlayerRef())
			return;
		std::vector<RE::TESObjectARMO*> worn;
		for (const auto slot : { Slot::kBody, Slot::kHands, Slot::kFeet, Slot::kHair, Slot::kHead, Slot::kShield })
			if (auto* piece = target->GetWornArmor(slot); piece && piece->GetPlayable() && std::find(worn.begin(), worn.end(), piece) == worn.end())
				worn.push_back(piece);
		if (worn.empty())
			return;
		auto*      piece = worn[static_cast<std::size_t>(Roll() * static_cast<double>(worn.size())) % worn.size()];
		const auto at = Middle(*target) + Forward(Random(0, 6.28f)) * 25.0f;
		RE::ActorEquipManager::GetSingleton()->UnequipObject(target, piece, nullptr, 1, nullptr, false, true, false, true);
		target->DropObject(piece, nullptr, 1, &at);
	}

	void Mod::DoGold(const Scene& a_scene, const Deed& a_deed)
	{
		auto* player = Player();
		auto* gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
		auto  amount = static_cast<std::int32_t>(std::lround(std::clamp(a_deed.Num("amount"), -1e6, 1e6)));
		if (amount < 0) {
			amount = -std::min(-amount, static_cast<std::int32_t>(Trait(kPlayer, "gold")));
			if (amount < 0)
				player->RemoveItem(gold, -amount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		} else if (amount > 0) {
			player->AddObjectToContainer(gold, nullptr, amount, nullptr);
			player->PlayPickUpSound(gold, true, false);
		}
		if (amount == 0)
			return;
		SyncSoon();
		Scene scene = a_scene;
		scene.numbers["gold"] = std::abs(amount);
		_runner.Run(a_deed.Then("paid"), scene);
	}

	void Mod::DoEat(const Scene& a_scene, const Deed& a_deed)
	{
		auto* player = Player();
		std::vector<std::pair<std::int32_t, RE::AlchemyItem*>> meals;
		for (const auto& [object, data] : player->GetInventory([](const RE::TESBoundObject& a_object) {
				 const auto* potion = a_object.As<RE::AlchemyItem>();
				 return potion && potion->IsFood();
			 }))
			for (int i = 0; i < std::min(data.first, 50); ++i)
				meals.emplace_back(object->GetGoldValue(), object->As<RE::AlchemyItem>());
		if (meals.empty()) {
			if (a_scene.skill && a_scene.skill->skill && a_scene.skill->skill->trigger == "cast")
				Notify(_engine->GetContent().String("skill.no-food"), "#d98a7a");
			return;
		}
		std::sort(meals.begin(), meals.end());
		meals.resize(std::min(meals.size(), static_cast<std::size_t>(std::max(1.0, std::round(a_deed.Num("meals", 1))))));
		for (const auto& [value, meal] : meals)
			player->RemoveItem(meal, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		player->PlayPickUpSound(meals.front().second, false, true);
		Scene scene = a_scene;
		scene.numbers["food"] = static_cast<double>(meals.size());
		_runner.Run(a_deed.Then("eaten"), scene);
		Ate();
	}

	void Mod::DoReady(const Scene& a_scene, const Deed&)
	{
		if (a_scene.skill && a_scene.skill->skill && _cooldowns.erase(a_scene.skill->skill->id))
			ShowSkills();
	}

	// ---- Cleaning up ----------------------------------------------------------------------------

	void Mod::TidyUp(bool a_all)
	{
		std::vector<Litter> kept;
		for (auto thing : _litter) {
			const auto ref = thing.ref.get();
			if (!ref)
				continue;
			if (_clock < thing.until && (!a_all || thing.hidden)) {
				kept.push_back(thing);
				continue;
			}
			_markers.erase(ref->GetFormID());
			// A body only goes for good once it has been out of sight for a while: until then the game may still be moving it.
			const bool wait = !thing.hidden && ref->Is(RE::FormType::ActorCharacter);
			SKSE::GetTaskInterface()->AddTask([handle = thing.ref, wait] {
				const auto gone = handle.get();
				if (gone && !gone->IsDisabled())
					gone->Disable();
				if (gone && !wait)
					gone->SetDelete(true);
			});
			if (wait)
				kept.push_back({ _clock + 5, thing.ref, true });
		}
		_litter = std::move(kept);
		std::erase_if(_sizes, [&](const auto& a_size) {
			if (!a_all && _clock < a_size.second.second)
				return false;
			if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_size.first))
				actor->SetScale(a_size.second.first);
			return true;
		});
		std::erase_if(_hats, [&](const auto& a_hat) {
			if (!a_all && _clock < a_hat.second.second)
				return false;
			if (const auto& hat = a_hat.second.first; hat && hat->parent)
				hat->parent->DetachChild(hat.get());
			return true;
		});
		if (_slowUntil != std::chrono::steady_clock::time_point{} && (a_all || std::chrono::steady_clock::now() >= _slowUntil)) {
			_slowUntil = {};
			RE::BSTimer::GetSingleton()->SetGlobalTimeMultiplier(1, true);
		}
		if (_crowdUntil > 0 && (a_all || _clock >= _crowdUntil)) {
			_crowdUntil = 0;
			if (auto* room = OwnForm<RE::BGSPerk>(Forms::kCrowd))
				Player()->RemovePerk(room);
		}
		if (_notes.size() > 500)
			_notes.erase(_notes.begin(), _notes.begin() + 250);
	}
}
