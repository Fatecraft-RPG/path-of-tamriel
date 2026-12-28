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

	SelfTest::Task SelfTest::Skills(Mod& m, int a_part, int a_parts)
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
		const auto        parts = static_cast<std::size_t>(std::max(1, a_parts)), part = static_cast<std::size_t>(std::clamp(a_part, 1, std::max(1, a_parts)));
		std::vector<Case> mine;
		// A blow that should kill comes last, in case it does.
		for (const bool deadly : { false, true })
			for (std::size_t i = cases.size() * (part - 1) / parts; i < cases.size() * part / parts; ++i)
				if (cases[i].skill->moments.contains("death") == deadly)
					mine.push_back(cases[i]);
		Note(std::format("part {} of {}: {} of {} skills and supports", part, parts, mine.size(), cases.size()));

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
				if (loadouts.CanUse(*skill, each, nullptr) && !Contains({ "swing", "shot", "block" }, skill->trigger) && !support) {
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
						loadouts.SetWeapon(state.active, "off", hands ? 0 : uid);
						off = hands ? 0 : uid;
						if (hands || !main) {
							const auto blade = hands ? uid : gearFor(*content.classes.Find("sword"));
							refusal = loadouts.SetWeapon(state.active, "main", blade);
							main = blade;
						}
						m.EquipLoadout();
						co_await Wait{ 1.6f };
					}
					break;
				}
				if (slot == "none" && loadouts.CanUse(*skill, each, nullptr)) {
					slot = each;
					with = "fists";
					for (const auto uid : { main, off })
						if (const auto held = uid ? m.Find(uid) : std::nullopt; held && held->worn)
							equip->UnequipObject(player, held->object, held->list, 1, nullptr, false, false, false, true);
					main = off = 0;
					loadouts.SetWeapon(state.active, "main", 0);
					loadouts.SetWeapon(state.active, "off", 0);
					co_await Wait{ 1.2f };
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
			}
			if (!player->AsActorState()->IsWeaponDrawn())
				player->DrawWeaponMagicHands(true);
			for (const auto value : { AV::kHealth, AV::kMagicka, AV::kStamina })
				player->AsActorValueOwner()->RestoreActorValue(value, 5000);
			player->AsActorValueOwner()->DamageActorValue(AV::kHealth, 100);
			const bool melee = slot == "none" || skill->trigger == "swing" || Contains(skill->tags, "melee") || with == "fists";
			const bool shot = skill->trigger == "shot";
			const bool sneaking = Asks(skill->moments, "self.hidden") || Asks(moments, "self.sneaking") || moments.contains("sneak");
			const bool bodies = Asks(moments, "corpses") || Asks(moments, "body");
			const auto one = Fight(melee ? 95.0f : 300.0f, moments.contains("kill") || moments.contains("slain") ? 12.0f : 1000.0f);
			const auto two = Fight(melee ? 130.0f : 340.0f, 1000, 90);
			const auto corpse = bodies ? Fight(200, 50, -120) : nullptr;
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

			// ---- Use it -----------------------------------------------------------------------------------
			Watched    you(player), first(enemy), second(other);
			const auto before = std::pair(Now(player, AV::kMagicka), Now(player, AV::kStamina));
			const auto button = slot == "off";
			float      watch = 2.4f;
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
			for (float seen = 0; seen < watch; seen += 0.1f) {
				co_await Wait{ 0.09f };
				you.Look();
				first.Look();
				second.Look();
				if (seen < 0.35f && seen + 0.1f >= 0.35f)
					Shot(((support ? "support-" + support->id : skill->id)).c_str());
			}

			// ---- What happened -----------------------------------------------------------------------------
			{
				const auto  lock = m.Lock();
				std::string saw, missed, notes, gauges;
				Walk(moments, [&](const Step& a_step) {
					if (Deeds().contains(a_step.verb) && !m._tags.contains("do:" + a_step.verb) && !missed.contains(a_step.verb))
						missed += (missed.empty() ? "" : " ") + a_step.verb;
				});
				for (const auto& [tag, count] : m._tags)
					if (tag.starts_with("do:"))
						saw += std::format("{}{}x{}", saw.empty() ? "" : " ", tag.substr(3), count);
				for (const auto& gauge : m._runner.Gauges())
					if (const double value = m._runner.GetGauge(gauge.id); value > 0)
						gauges += std::format(" {} {:.0f}", gauge.id, value);
				for (std::size_t i = 0; i < m._notes.size() && i < 6; ++i)
					notes += (i ? "; " : "") + m._notes[i];
				const bool paid = Now(player, AV::kMagicka) < before.first - 0.5f || Now(player, AV::kStamina) < before.second - 0.5f;
				const bool worked = refusal.empty() && slot != "none" && (!saw.empty() || m._seen.hits > 0 || (always && !m._runner.Stats().empty()));
				std::string boons;
				for (const auto& [stat, amount] : m._runner.Stats())
					boons += std::format(" {} {:.0f}", stat, amount);
				Check(label, worked && !player->IsDead(),
					std::format("{} with {} | {}{} hits of {:.0f} | saw {} | missed {} | you {} | first {} | second {} |{}{} | barrier {:.0f} | {} | {:.1f} s", slot, with, refusal.empty() ? "" : refusal + ", ", m._seen.hits, m._seen.damage, saw.empty() ? "nothing" : saw,
						missed.empty() ? "nothing" : missed, you.Text() + (paid ? " paid" : ""), first.Text(), second.Text(), gauges, boons, m._runner.Barrier(), notes, std::chrono::duration<float>(std::chrono::steady_clock::now() - lifted).count()));
			}
			if (player->IsDead())
				break;
			if (sneaking && player->AsActorState()->IsSneaking())
				Press(RE::INPUT_DEVICE::kKeyboard, RE::ControlMap::GetSingleton()->GetMappedKey(RE::UserEvents::GetSingleton()->sneak, RE::INPUT_DEVICE::kKeyboard));
			for (const auto& gone : { one, two, corpse })
				if (gone)
					gone->Disable();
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
