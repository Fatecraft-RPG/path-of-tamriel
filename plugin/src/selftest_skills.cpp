#include "selftest_kit.h"
#include "space.h"

namespace pot::game
{
	using namespace selftest;

	namespace
	{
		using AV = RE::ActorValue;

		/// One skill, alone or with a support in it.
		struct Case
		{
			const Skill*   skill;
			const Support* support{ nullptr };
		};

		const std::set<std::string>& Deeds()
		{
			static const std::set<std::string> deeds{ "damage", "restore", "launch", "stagger", "afflict", "sway", "dash", "blink", "cast", "shoot", "staff", "burst", "glow", "sound", "clutter", "body", "drop", "summon", "forget",
				"noise", "disarm", "strip", "gold", "eat", "remember", "recall", "resize", "slowtime", "wear", "soul", "slay", "ready", "say" };
			return deeds;
		}

		/// Whether any of its formulas asks for this, or any of its steps goes through this group.
		bool Asks(const Moments& a_moments, const std::string& a_what)
		{
			bool found = false;
			Walk(a_moments, [&](const Step& a_step) {
				for (const auto& [name, formula] : a_step.numbers)
					found = found || Contains(formula.Names(), a_what);
				const auto each = a_step.words.find("each");
				found = found || a_step.verb == a_what || (each != a_step.words.end() && each->second == a_what);
			});
			return found;
		}

		struct Watched
		{
			RE::Actor*   actor{ nullptr };
			RE::NiPoint3 from;
			float        health{ 0 }, far{ 0 }, high{ 0 };

			explicit Watched(RE::Actor* a_actor) : actor(a_actor)
			{
				if (actor) {
					from = Middle(*actor);
					health = Now(actor, AV::kHealth);
				}
			}
			void Look()
			{
				if (!actor || !actor->Is3DLoaded())
					return;
				const auto at = Middle(*actor);
				far = std::max(far, std::hypot(at.x - from.x, at.y - from.y) / kUnitsPerFoot);
				high = std::max(high, (at.z - from.z) / kUnitsPerFoot);
			}
			[[nodiscard]] std::string Text() const
			{
				return actor ? std::format("{:.0f}>{:.0f}{} moved {:.0f} up {:.0f}", health, Now(actor, AV::kHealth), actor->IsDead() ? " dead" : "", far, high) : "gone";
			}
		};
	}

	SelfTest::Task SelfTest::Traits(Mod& m, std::function<void()> a_then)
	{
		auto* const player = RE::PlayerCharacter::GetSingleton();
		const auto* events = RE::UserEvents::GetSingleton();
		const auto  is = [&](const char* a_when, RE::Actor* a_who, const char* a_trait, double a_least, double a_most) {
			const auto   lock = m.Lock();
			const double value = m.Trait(a_who ? a_who->GetFormID() : 0, a_trait);
			Check(std::format("{}, {} {}", a_when, a_who == player ? "your" : "its", a_trait), value >= a_least && value <= a_most, std::format("{:.2f}", value));
		};
		const auto key = [&](const RE::BSFixedString& a_event) { Press(RE::INPUT_DEVICE::kKeyboard, RE::ControlMap::GetSingleton()->GetMappedKey(a_event, RE::INPUT_DEVICE::kKeyboard)); };
		constexpr double kMuch = 1e9;

		Console("tcai");
		for (const auto& [id, count] : std::map<const char*, int>{ { "Skyrim.esm|0x01397D", 50 }, { "Skyrim.esm|0x064B33", 20 }, { "Skyrim.esm|0x00000F", 500 } })
			if (auto* form = Mod::FindForm(id))
				player->AddObjectToContainer(form->As<RE::TESBoundObject>(), nullptr, count, nullptr);
		if (auto* arrow = Mod::FindForm("Skyrim.esm|0x01397D"))
			RE::ActorEquipManager::GetSingleton()->EquipObject(player, arrow->As<RE::TESBoundObject>());
		player->DrawWeaponMagicHands(true);
		const auto ref = Fight(300, 1000);
		auto*      enemy = ref ? ref->As<RE::Actor>() : nullptr;
		co_await Until{ [&] { return enemy && enemy->Is3DLoaded(); }, 5 };
		if (enemy) {
			enemy->SetHeading(player->GetAngleZ() + std::numbers::pi_v<float>);
			co_await Wait{ 2 };
			Unpause();
			for (const auto& [trait, least, most] : { std::tuple{ "health", 999.0, 1001.0 }, { "healthMax", 999.0, 1001.0 }, { "healthPart", 99.0, 100.1 }, { "stamina", 1.0, kMuch }, { "staminaMax", 1.0, kMuch }, { "staminaPart", 99.0, 100.1 },
					 { "magicka", 0.0, kMuch }, { "magickaMax", 0.0, kMuch }, { "level", 1.0, 100.0 }, { "armour", 1.0, 1000.0 }, { "weight", 1.0, 300.0 }, { "size", 0.8, 1.3 }, { "speed", 0.0, 1.0 }, { "distance", 11.0, 15.0 }, { "above", -1.0, 1.0 },
					 { "human", 1.0, 1.0 }, { "armoured", 1.0, 1.0 }, { "facing", 1.0, 1.0 }, { "behind", 0.0, 0.0 }, { "attacking", 0.0, 0.0 }, { "heavyAttack", 0.0, 0.0 }, { "blocking", 0.0, 0.0 }, { "casting", 0.0, 0.0 }, { "sneaking", 0.0, 0.0 },
					 { "sprinting", 0.0, 0.0 }, { "air", 0.0, 0.0 }, { "water", 0.0, 0.0 }, { "down", 0.0, 0.0 }, { "staggered", 0.0, 0.0 }, { "dead", 0.0, 0.0 }, { "animal", 0.0, 0.0 }, { "undead", 0.0, 0.0 }, { "daedra", 0.0, 0.0 },
					 { "dragon", 0.0, 0.0 }, { "giant", 0.0, 0.0 }, { "burning", 0.0, 0.0 }, { "slowed", 0.0, 0.0 } })
				is("standing there", enemy, trait, least, most);
			for (const auto& [trait, least, most] : { std::tuple{ "gold", 500.0, kMuch }, { "food", 20.0, kMuch }, { "arrows", 50.0, kMuch }, { "burden", 1.0, kMuch }, { "burdenPart", 0.1, 100.0 }, { "weapon", 1.0, 100.0 }, { "still", 1.0, 60.0 },
					 { "drawn", 0.5, 60.0 }, { "air", 0.0, 0.0 }, { "speed", 0.0, 0.5 }, { "sprint", 0.0, 0.0 }, { "sneaking", 0.0, 0.0 }, { "hidden", 0.0, 0.0 }, { "fall", 0.0, 0.0 }, { "sinceHurt", 3.0, kMuch }, { "sinceBlock", 3.0, kMuch }, { "sinceShot", 3.0, kMuch } })
				is("doing nothing", player, trait, least, most);

			is("standing in plain sight", player, "hidden", 0, 0);
			enemy->SetHeading(player->GetAngleZ());
			key(events->sneak);
			co_await Wait{ 1.5f };
			Unpause();
			is("crouching", player, "sneaking", 1, 1);
			Note(std::format("crouching behind it, Skyrim says it notices {}", enemy->RequestDetectionLevel(player)));
			is("crouching behind it", player, "hidden", 1, 1);
			enemy->SetHeading(player->GetAngleZ() + std::numbers::pi_v<float>);
			key(events->sneak);
			co_await Wait{ 0.7f };
			key(events->jump);
			bool  flew = co_await Until{ [&] { return m._now.air; }, 1.5f };
			co_await Wait{ 0.15f };
			is("jumping", player, "air", 1, 1);
			Check("a jump is noticed", flew);
			co_await Wait{ 1.2f };
			is("after the jump", player, "air", 0, 0);
			{
				const auto lock = m.Lock();
				Blow       blow;
				blow.damage = 10;
				blow.held = 0.5f;
				blow.blocked = true;
				m.GotHit(enemy, 0x012EB7, blow);
			}
			is("just after a blocked blow", player, "sinceBlock", 0, 0.3);
			player->DoDamage(5, enemy, true);
			co_await Wait{ 0.2f };
			is("just after a wound", player, "sinceHurt", 0, 0.6);

			enemy->SetHeading(player->GetAngleZ());
			co_await Wait{ 0.3f };
			is("turned away", enemy, "behind", 1, 1);
			is("turned away", enemy, "facing", 0, 0);
			enemy->AsActorValueOwner()->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, AV::kSpeedMult, -30);
			is("with lead in its boots", enemy, "slowed", 1, 1);
			enemy->DoDamage(500, player, true);
			co_await Wait{ 0.2f };
			is("after a blow", enemy, "healthPart", 40, 85);
			{
				const auto lock = m.Lock();
				m.Stagger(enemy, 1);
			}
			Check("a stagger is noticed", co_await Until{ [&] { const auto lock = m.Lock(); return m.Trait(enemy->GetFormID(), "staggered") > 0; }, 1 });
			if (auto* fire = Mod::FindForm("Skyrim.esm|0x012FD0"); auto* caster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant))
				caster->CastSpellImmediate(fire->As<RE::SpellItem>(), false, enemy, 1, false, 0, player);
			Check("fire is noticed", co_await Until{ [&] { const auto lock = m.Lock(); return m.Trait(enemy->GetFormID(), "burning") > 0; }, 1.5f });
			{
				const auto lock = m.Lock();
				m.Throw(enemy, { 0, 0, 500 }, {}, nullptr);
			}
			co_await Wait{ 0.6f };
			is("thrown up", enemy, "air", 1, 1);
			is("thrown up", enemy, "down", 1, 1);
			is("thrown up", enemy, "above", -40, -3);
			co_await Wait{ 2 };
			is("back on the floor", enemy, "air", 0, 0);
			enemy->KillImmediate();
			co_await Wait{ 0.2f };
			is("killed", enemy, "dead", 1, 1);
			ref->Disable();
		}
		Console("tcai");
		co_await Wait{ 0.5f };
		a_then();
	}

	SelfTest::Task SelfTest::Skills(Mod& m, std::string a_part)
	{
		auto* const player = RE::PlayerCharacter::GetSingleton();
		auto* const equip = RE::ActorEquipManager::GetSingleton();
		auto&       state = m._engine->GetState();
		const auto& content = m._engine->GetContent();
		const auto  home = player->GetPosition();
		const float heading = player->GetAngleZ();

		std::vector<Case> cases;
		for (const auto& skill : content.skills.All())
			if (skill.enabled)
				cases.push_back({ &skill });
		for (const auto& support : content.supports.All()) {
			if (!support.enabled)
				continue;
			const auto fits = std::find_if(content.skills.All().begin(), content.skills.All().end(), [&](const Skill& s) { return s.enabled && s.trigger != "always" && s.trigger != "block" && s.slot.empty() && Loadouts::Compatible(support, s); });
			if (fits != content.skills.All().end())
				cases.push_back({ &*fits, &support });
			else
				Note(std::format("no skill in the test takes {}", support.id));
		}
		std::set<std::string> only;
		std::size_t           part = 1, parts = 1;
		if (a_part.starts_with("only:")) {
			for (std::size_t at = 4; at != std::string::npos;) {
				const auto next = a_part.find(',', at + 1);
				only.insert(a_part.substr(at + 1, next == std::string::npos ? next : next - at - 1));
				at = next;
			}
		} else {
			parts = std::max(1, std::atoi(a_part.c_str() + a_part.find('/') + 1));
			part = std::clamp<std::size_t>(std::atoi(a_part.c_str()), 1, parts);
		}
		std::vector<Case> mine;
		// A blow that should kill comes last, in case it does.
		for (const bool deadly : { false, true })
			for (std::size_t i = cases.size() * (part - 1) / parts; i < cases.size() * part / parts; ++i)
				if (cases[i].skill->moments.contains("death") == deadly && (only.empty() || only.contains(cases[i].support ? cases[i].support->id : cases[i].skill->id)))
					mine.push_back(cases[i]);
		Note(std::format("part {}: {} of {} skills and supports", a_part, mine.size(), cases.size()));

		Console("tcai");  // nobody fights back
		for (const auto value : { AV::kHealth, AV::kMagicka, AV::kStamina }) {
			player->AsActorValueOwner()->SetBaseActorValue(value, value == AV::kHealth ? 600.0f : 1000.0f);
			player->AsActorValueOwner()->RestoreActorValue(value, 2000);
		}
		for (const auto& [id, count] : std::map<const char*, int>{ { "Skyrim.esm|0x01397D", 200 }, { "Dawnguard.esm|0x000BB3", 200 }, { "Skyrim.esm|0x064B33", 100 }, { "Skyrim.esm|0x00000F", 100000 } })
			if (auto* form = Mod::FindForm(id))
				player->AddObjectToContainer(form->As<RE::TESBoundObject>(), nullptr, count, nullptr);

		std::map<std::string, Uid> gear;  // by item class
		const auto                 gearFor = [&](const ItemClass& a_class) -> Uid {
			if (const auto it = gear.find(a_class.id); it != gear.end())
				return it->second;
			const Base* best = nullptr;
			for (const auto& base : m._engine->GetCatalogue().All())
				if (base.cls == a_class.id && base.dropWeight > 0 && (!best || base.tier > best->tier || a_class.id == "staff"))
					if (a_class.id != "staff" || base.key == "Skyrim.esm|0x04C6CA" || !best)
						best = &base;
			const auto uid = best ? Make(m, best->key, Rarity::Rare) : 0;
			if (uid) {
				auto& item = state.items.at(uid);
				item.mods.clear();
				item.sockets.resize(1);
			}
			return gear[a_class.id] = uid;
		};
		Uid main = 0, off = 0;
		bool wide = false;  // the weapon in the right hand needs both
		for (const auto& [skill, support] : mine) {
			const auto  lifted = std::chrono::steady_clock::now();
			const auto  label = support ? std::format("support {} in {}", support->id, skill->id) : "skill " + skill->id;
			const bool  always = skill->trigger == "always";
			auto        moments = skill->moments;
			if (support)
				moments = support->moments;

			// ---- The right weapon in the right hand -------------------------------------------------
			std::string slot = always ? "" : "none", with = "anything", refusal;
			auto        loadouts = m._engine->GetLoadouts();
			for (const char* each : kSlots) {
				if (always || slot != "none" || (support && each != "main"sv && each != "off"sv))
					break;
				if (skill->weapons.empty() && loadouts.CanUse(*skill, each, nullptr) && !Contains({ "swing", "shot", "block" }, skill->trigger) && !support) {
					slot = each;
					break;
				}
				const bool hands = std::string_view(each) != "off";
				for (const auto& cls : content.classes.All()) {
					if (cls.group != (hands ? "weapon" : "offhand") || !loadouts.CanUse(*skill, each, &cls))
						continue;
					const auto uid = gearFor(cls);
					if (!uid)
						continue;
					slot = each;
					with = cls.id;
					if (hands ? main != uid : off != uid) {
						loadouts.SetWeapon(state.active, "off", 0);
						off = hands ? 0 : uid;
						if (hands || !main || wide) {
							const auto blade = hands ? uid : gearFor(*content.classes.Find("sword"));
							refusal = loadouts.SetWeapon(state.active, "main", blade);
							main = blade;
							wide = hands && cls.hand == "both";
						}
						if (!hands)
							refusal = loadouts.SetWeapon(state.active, "off", uid);
						m.EquipLoadout();
						co_await Wait{ 1.6f };
					}
					break;
				}
				if (slot == "none" && loadouts.CanUse(*skill, each, nullptr)) {
					slot = each;
					with = "fists";
					if (main || off) {
						main = off = 0;
						loadouts.SetWeapon(state.active, "main", 0);
						loadouts.SetWeapon(state.active, "off", 0);
						m.EquipLoadout();
						co_await Wait{ 1.6f };
					}
					Check(label + ": the hands are empty", !player->GetEquippedObject(false) && !player->GetEquippedObject(true) && !state.loadouts[static_cast<std::size_t>(state.active)].main);
				}
			}
			if (with.contains("bow"))
				if (auto* ammo = Mod::FindForm(with == "crossbow" ? "Dawnguard.esm|0x000BB3" : "Skyrim.esm|0x01397D"); ammo && player->GetCurrentAmmo() != ammo)
					equip->EquipObject(player, ammo->As<RE::TESBoundObject>());

			state.skills[skill->id] = 5;
			for (const char* each : kSlots)
				loadouts.SetSkill(state.active, each, "");
			for (const auto& other : content.skills.All())
				if (other.trigger == "always")
					loadouts.SetAlways(state.active, other.id, false);
			refusal = always ? loadouts.SetAlways(state.active, skill->id, true) : loadouts.SetSkill(state.active, slot, skill->id);
			if (support) {
				state.supports[support->id] = 6;
				refusal += loadouts.SetSupport(state.active, slot, 0, support->id);
			}

			// Once as anyone would use it. If some of its steps wait for something special, once more with all of that given.
			std::set<std::string> did;
			for (const bool again : { false, true }) {
				// ---- A clean stage --------------------------------------------------------------------------
				player->SetPosition(home, true);
				player->SetHeading(heading);
				{
					const auto lock = m.Lock();
					m.Forget();
					m.RefreshSkills();
					m._now.last = home;
					for (const auto& [id, amount] : skill->spend)
						m._runner.AddGauge(id, amount);
					m._tags.clear();
					m._notes.clear();
					m._seen = {};
					m._runner.Rehearse(again);
				}
				if (!player->AsActorState()->IsWeaponDrawn())
					player->DrawWeaponMagicHands(true);
				for (const auto value : { AV::kHealth, AV::kMagicka, AV::kStamina })
					player->AsActorValueOwner()->RestoreActorValue(value, 5000);
				player->AsActorValueOwner()->DamageActorValue(AV::kHealth, 100);
				const bool melee = slot == "none" || skill->trigger == "swing" || skill->trigger == "block" || Contains(skill->tags, "melee") || with == "fists";
				const bool shot = skill->trigger == "shot";
				const bool sneaking = Asks(skill->moments, "self.hidden") || Asks(moments, "self.sneaking") || moments.contains("sneak");
				const bool bodies = Asks(moments, "corpses") || Asks(moments, "body");
				bool       around = false;  // it reaches only so far from the player
				Walk(moments, [&](const Step& a_step) {
					const auto each = a_step.words.find("each");
					around = around || (skill->area > 0 && skill->area < 16 && each != a_step.words.end() && Contains({ "near", "others" }, each->second));
				});
				const auto one = Fight(melee ? 95.0f : around ? 150.0f : 300.0f, moments.contains("kill") || moments.contains("slain") ? 3.0f : 1000.0f);
				const auto two = Fight(melee ? 130.0f : around ? 180.0f : 340.0f, 1000, 90);
				const auto corpse = bodies ? Fight(150, 50, 45) : nullptr;
				auto*      enemy = one ? one->As<RE::Actor>() : nullptr;
				auto*      other = two ? two->As<RE::Actor>() : nullptr;
				co_await Until{ [&] { return one && one->Is3DLoaded() && two && two->Is3DLoaded() && player->AsActorState()->IsWeaponDrawn(); }, 3 };
				if (corpse)
					corpse->As<RE::Actor>()->KillImmediate();
				if (sneaking)
					Press(RE::INPUT_DEVICE::kKeyboard, RE::ControlMap::GetSingleton()->GetMappedKey(RE::UserEvents::GetSingleton()->sneak, RE::INPUT_DEVICE::kKeyboard));
				co_await Wait{ corpse ? 1.2f : 0.7f };
				if (Asks(moments, "target.down") && enemy) {
					const auto lock = m.Lock();
					m.Throw(enemy, { 0, 0, 100 }, {}, nullptr);
				}
				if (Asks(moments, "target.down"))
					co_await Wait{ 0.6f };

				if (again && enemy) {
					// Marks that would take several hits to gather.
					const auto  lock = m.Lock();
					const auto& known = pot::Traits();
					for (const auto* list : { &skill->moments, &std::as_const(moments) })
						Walk(*list, [&](const Step& a_step) {
							for (const auto& [id, formula] : a_step.numbers)
								for (const auto& name : formula.Names())
									if (const auto dot = name.find('.'); dot != std::string::npos && !Contains(known, name.substr(dot + 1)) && (name.starts_with("target.") || name.starts_with("self.")))
										m._runner.Mark(name.starts_with("self.") ? World::kPlayer : enemy->GetFormID(), name.substr(dot + 1), 3, 30, 1000);
							if (const auto each = a_step.words.find("each"); each != a_step.words.end() && each->second.starts_with("marked:"))
								m._runner.Mark(enemy->GetFormID(), each->second.substr(7), 3, 30, 1000);
						});
				}

				// ---- Use it -----------------------------------------------------------------------------------
				Watched    you(player), first(enemy), second(other);
				const auto before = std::pair(Now(player, AV::kMagicka), Now(player, AV::kStamina));
				const auto button = slot == "off";
				float      watch = again ? 4.5f : 2.4f;
				if (always) {
					co_await Wait{ 1.1f };
					if (moments.contains("death")) {
						player->DoDamage(5000, enemy, true);
					} else {
						const auto lock = m.Lock();
						for (const auto& [name, steps] : moments)
							if (!Contains({ "second", "moment" }, name))
								m.Everyone(name, [&](Scene& a_scene) {
									a_scene.target = enemy ? enemy->GetFormID() : 0;
									a_scene.numbers = { { "fall", 25 }, { "hit", 20 }, { "taken", 20 }, { "melee", 1 }, { "food", 1 }, { "gold", 1 }, { "heavy", 0 }, { "left", 0 } };
								});
					}
				} else if (skill->trigger == "block") {
					Blow blow;
					blow.damage = 10;
					blow.held = 0.5f;
					{
						const auto lock = m.Lock();
						if (moments.contains("block")) {
							blow.blocked = true;
							m.GotHit(enemy, 0x012EB7, blow);
						}
					}
					if (moments.contains("bash")) {
						Attack(true, 1);
						co_await Wait{ 0.5f };
						Attack(false);
					}
				} else if (slot == "power" || slot == "middle") {
					const auto code = static_cast<std::uint32_t>(m._engine->GetSettings().Int(slot == "power" ? "keys.powerSkill" : "keys.middleSkill"));
					if (code >= SKSE::InputMap::kMacro_MouseButtonOffset)
						Press(RE::INPUT_DEVICE::kMouse, code - SKSE::InputMap::kMacro_MouseButtonOffset, skill->trigger == "hold" ? 1.5f : 0.1f);
					else
						Press(RE::INPUT_DEVICE::kKeyboard, code, skill->trigger == "hold" ? 1.5f : 0.1f);
				} else {
					Attack(button, skill->trigger == "hold" ? 1.5f : shot ? 1.5f : 0.1f);
				}
				if (skill->trigger == "hold" || shot)
					watch += 1.6f;
				const auto left = [&] {
					std::set<std::string> out, instead;  // what only happens when there is nothing to do the rest with
					Walk(moments, [&](const Step& a_step) {
						if (const auto none = a_step.then.find("none"); none != a_step.then.end())
							for (const auto& step : *none->second)
								instead.insert(step.verb);
						if (instead.contains(a_step.verb))
							return;
						if (Deeds().contains(a_step.verb) && !did.contains(a_step.verb) && !m._tags.contains("do:" + a_step.verb))
							out.insert(a_step.verb);
					});
					return out;
				};
				int   busy = 0, stops = 0;
				float quiet = 0;
				for (float seen = 0; seen < watch; seen += 0.1f) {
					co_await Wait{ 0.09f };
					if (stops < 5 && Unpause()) {
						++stops;
						co_await Wait{ 0.3f };
						seen = std::max(0.0f, seen - 0.3f);
					}
					you.Look();
					first.Look();
					second.Look();
					if (!again && seen < 0.35f && seen + 0.1f >= 0.35f)
						Shot(((support ? "support-" + support->id : skill->id)).c_str());
					const auto lock = m.Lock();
					int        now = m._seen.hits + static_cast<int>(m._flights.size()) + (m._dash ? 1 : 0);
					for (const auto& [tag, count] : m._tags)
						now += tag.starts_with("do:") ? count : 0;
					quiet = now == busy ? quiet + 0.1f : 0;
					busy = now;
					if (seen > (shot ? 2.6f : skill->trigger == "hold" ? 2.0f : 0.8f) && quiet > 0.6f && (always || busy > 0) && left().empty())
						break;
				}

				// ---- What happened -----------------------------------------------------------------------------
				if (const auto* main = RE::Main::GetSingleton(); !main->GetRuntimeData().gameActive || main->GetRuntimeData().freezeTime)
					Note(std::format("the game isn't running: in front {}, time stopped {}", main->GetRuntimeData().gameActive, main->GetRuntimeData().freezeTime));
				bool enough = false;
				{
					const auto  lock = m.Lock();
					std::string saw, missed, notes, gauges;
					for (const auto& verb : left())
						missed += (missed.empty() ? "" : " ") + verb;
					for (const auto& [tag, count] : m._tags)
						if (tag.starts_with("do:")) {
							saw += std::format("{}{}x{}", saw.empty() ? "" : " ", tag.substr(3), count);
							did.insert(tag.substr(3));
						}
					for (const auto& gauge : m._runner.Gauges())
						if (const double value = m._runner.GetGauge(gauge.id); value > 0)
							gauges += std::format(" {} {:.0f}", gauge.id, value);
					for (std::size_t i = 0; i < m._notes.size() && i < 6; ++i)
						notes += (i ? "; " : "") + m._notes[i];
					const bool paid = Now(player, AV::kMagicka) < before.first - 0.5f || Now(player, AV::kStamina) < before.second - 0.5f;
					const bool healed = Contains(skill->tags, "healing") && Now(player, AV::kHealth) > you.health + 25;
					enough = refusal.empty() && slot != "none" && missed.empty() && (!did.empty() || m._seen.hits > 0 || healed || (always && !m._runner.Stats().empty()));
					std::string boons;
					for (const auto& [stat, amount] : m._runner.Stats())
						boons += std::format(" {} {:.0f}", stat, amount);
					const auto text = std::format("{} with {} | {}{} hits of {:.0f} | saw {} | missed {} | you {} | first {} | second {} |{}{} | barrier {:.0f} | {} | {:.1f} s", slot, with, refusal.empty() ? "" : refusal + ", ", m._seen.hits, m._seen.damage, saw.empty() ? "nothing" : saw,
						missed.empty() ? "nothing" : missed, you.Text() + (paid ? " paid" : ""), first.Text(), second.Text(), gauges, boons, m._runner.Barrier(), notes, std::chrono::duration<float>(std::chrono::steady_clock::now() - lifted).count());
					if (enough || again || !refusal.empty() || player->IsDead())
						Check(label, enough && !player->IsDead(), text);
					else
						Note(label + " at first: " + text);
					m._runner.Rehearse(false);
					enough = enough || !refusal.empty();
				}
				if (sneaking && player->AsActorState()->IsSneaking())
					Press(RE::INPUT_DEVICE::kKeyboard, RE::ControlMap::GetSingleton()->GetMappedKey(RE::UserEvents::GetSingleton()->sneak, RE::INPUT_DEVICE::kKeyboard));
				for (const auto& gone : { one, two, corpse })
					if (gone)
						gone->Disable();
				if (enough || player->IsDead())
					break;
			}
			if (player->IsDead())
				break;
		}
		std::string tags;
		{
			const auto lock = m.Lock();
			for (const auto& [tag, count] : m._tags)
				if (!tag.starts_with("do:"))
					tags += std::format(" {}", tag);
		}
		Note("the player's animations said last:" + tags);
		Note(std::format("{} frames found the mod busy on another thread", m._skipped.load()));
		logs::info("SELFTEST DONE {} passed, {} failed", passed, failed);
		co_await Wait{ 0.5f };
		RE::Main::GetSingleton()->GetRuntimeData().quitGame = true;
	}
}
