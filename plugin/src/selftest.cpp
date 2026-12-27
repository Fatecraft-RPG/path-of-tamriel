#include "selftest.h"

#include "Mod.h"

#include <chrono>
#include <coroutine>
#include <fstream>
#include <thread>

namespace pot::game
{
	namespace
	{
		int passed = 0, failed = 0;

		void Check(std::string_view a_what, bool a_ok, const std::string& a_detail = {})
		{
			++(a_ok ? passed : failed);
			logs::info("SELFTEST {} {}{}{}", a_ok ? "PASS" : "FAIL", a_what, a_detail.empty() ? "" : ": ", a_detail);
		}

		void Note(const std::string& a_text) { logs::info("SELFTEST note {}", a_text); }

		/// Continues on the main thread after this much real time, also while the game is paused or loading.
		void Resume(std::coroutine_handle<> a_handle, std::function<bool()> a_until, float a_left, bool* a_result)
		{
			constexpr float kStep = 0.1f;
			std::thread([=] {
				std::this_thread::sleep_for(std::chrono::duration<float>(a_until ? kStep : a_left));
				SKSE::GetTaskInterface()->AddTask([=] {
					const bool there = !a_until || a_until();
					if (!there && a_left > kStep)
						return Resume(a_handle, a_until, a_left - kStep, a_result);
					if (a_result)
						*a_result = there;
					a_handle.resume();
				});
			}).detach();
		}

		struct Wait
		{
			float seconds;
			bool  await_ready() const noexcept { return false; }
			void  await_suspend(std::coroutine_handle<> a_handle) const { Resume(a_handle, {}, seconds, nullptr); }
			void  await_resume() const noexcept {}
		};

		struct Until
		{
			std::function<bool()> what;
			float                 seconds;
			bool                  met{ false };
			bool                  await_ready() const noexcept { return false; }
			void                  await_suspend(std::coroutine_handle<> a_handle) { Resume(a_handle, what, seconds, &met); }
			bool                  await_resume() const noexcept { return met; }
		};

		void Console(const char* a_command, RE::TESObjectREFR* a_target = nullptr)
		{
			auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
			if (auto* script = factory ? factory->Create() : nullptr) {
				script->SetCommand(a_command);
				script->CompileAndRun(a_target);
				delete script;
			}
		}

		void SetIni(const char* a_name, bool a_value)
		{
			for (RE::INISettingCollection* list : { RE::INISettingCollection::GetSingleton(), static_cast<RE::INISettingCollection*>(RE::INIPrefSettingCollection::GetSingleton()) })
				if (auto* setting = list ? list->GetSetting(a_name) : nullptr)
					setting->data.b = a_value;
		}

		/// tools/selftest.ps1 takes a picture of the game when it sees this line. Skyrim's own pictures leave the screens out.
		void Shot(const char* a_what) { logs::info("SELFTEST shot {}", a_what); }

		/// The page's answer to the last question. The page answers on its own thread.
		std::atomic<int> answer{ -1 };

		/// How much of this the actor can have, with everything that is worn.
		float Most(RE::Actor* a_actor, RE::ActorValue a_value)
		{
			return a_actor->AsActorValueOwner()->GetPermanentActorValue(a_value) + a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, a_value);
		}

		float Now(RE::Actor* a_actor, RE::ActorValue a_value) { return a_actor->AsActorValueOwner()->GetActorValue(a_value); }

		/// The part of the player's damage that this difficulty lets through.
		float Difficulty()
		{
			constexpr std::array kNames{ "VE", "E", "N", "H", "VH", "L" };
			const auto           level = static_cast<std::size_t>(std::clamp(RE::PlayerCharacter::GetSingleton()->GetGameStatsData().difficulty, 0, 5));
			const auto*          setting = RE::GameSettingCollection::GetSingleton()->GetSetting(std::format("fDiffMultHPByPC{}", kNames[level]).c_str());
			return setting ? setting->GetFloat() : 1.0f;
		}

		std::string Numbers(double a_before, double a_after) { return std::format("{:.1f} -> {:.1f}", a_before, a_after); }
	}

	struct SelfTest::Task
	{
		struct promise_type
		{
			Task                get_return_object() { return {}; }
			std::suspend_never  initial_suspend() noexcept { return {}; }
			std::suspend_never  final_suspend() noexcept { return {}; }
			void                return_void() {}
			void                unhandled_exception()
			{
				try {
					throw;
				} catch (const std::exception& e) {
					Check("the test ran to its end", false, e.what());
				}
			}
		};
	};

	void SelfTest::Begin(Mod& a_mod)
	{
		std::size_t size = 0;
		char        value[16]{};
		if (getenv_s(&size, value, "POT_SELFTEST") == 0 && size > 1)
			Run(a_mod);
	}

	SelfTest::Task SelfTest::Press(RE::INPUT_DEVICE a_device, std::uint32_t a_code, float a_seconds)
	{
		// What a button does depends on the menus that are open: the newest one that knows the button decides.
		auto* const controls = RE::ControlMap::GetSingleton();
		std::string meaning;
		const auto& contexts = controls->GetRuntimeData().contextPriorityStack;
		for (auto i = contexts.size(); i-- > 0 && meaning.empty();)
			meaning = controls->GetUserEventName(a_code, a_device, contexts[i]);
		const RE::BSFixedString name{ meaning.c_str() };
		const auto              send = [&](float a_value, float a_held) {
			if (queued) {
				RE::BSInputEventQueue::GetSingleton()->AddButtonEvent(a_device, static_cast<std::int32_t>(a_code), a_value, a_held, name);
				return;
			}
			auto*           event = RE::ButtonEvent::Create(a_device, name, a_code, a_value, a_held);
			RE::InputEvent* first = event;
			RE::BSInputDeviceManager::GetSingleton()->SendEvent(&first);
			delete event;
		};
		// A held button is reported in every frame.
		const auto start = std::chrono::steady_clock::now();
		send(1, 0);
		for (;;) {
			co_await Wait{ 0.004f };
			const float held = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
			send(held < a_seconds ? 1.0f : 0.0f, held);
			if (held >= a_seconds)
				break;
		}
	}

	SelfTest::Task SelfTest::Run(Mod& m)
	{
		using AV = RE::ActorValue;
		auto* const ui = RE::UI::GetSingleton();
		auto* const player = RE::PlayerCharacter::GetSingleton();
		auto* const equip = RE::ActorEquipManager::GetSingleton();
		auto&       state = m._engine->GetState();
		const auto& content = m._engine->GetContent();
		const auto  playing = [=] {
			return player->Is3DLoaded() && player->GetParentCell() && !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) && !ui->IsMenuOpen(RE::MainMenu::MENU_NAME);
		};

		const auto  key = [&](const char* a_setting) { Press(RE::INPUT_DEVICE::kKeyboard, static_cast<std::uint32_t>(m._engine->GetSettings().Int(a_setting))); };
		const auto  attack = [](bool a_left, float a_seconds = 0.1f) {
			const auto* events = RE::UserEvents::GetSingleton();
			Press(RE::INPUT_DEVICE::kMouse, RE::ControlMap::GetSingleton()->GetMappedKey(a_left ? events->leftAttack : events->rightAttack, RE::INPUT_DEVICE::kMouse), a_seconds);
		};

		Note("started");
		SetIni("bAlwaysActive:General", true);
		SetIni("bDisableAutoSave:SaveGame", true);
		SetIni("bVATSDisable:VATS", true);  // no slow-motion kills
		spdlog::set_level(spdlog::level::debug);
		spdlog::flush_on(spdlog::level::debug);
		co_await Until{ [=] { return ui->IsMenuOpen(RE::MainMenu::MENU_NAME); }, 90 };

		// ---- Start-up ---------------------------------------------------------------------------
		Check("the screens page loaded", co_await Until{ [&] { return m._viewReady; }, 20 });
		Check("the content has no problems", m._engine->GetProblems().empty(), std::format("{}", m._engine->GetProblems().size()));
		Check("every material has its item", m._materials.size() == Forms::kMaterialKinds.size(), std::format("{} of {}", m._materials.size(), Forms::kMaterialKinds.size()));
		std::size_t spells = 0;
		for (const auto& skill : content.skills.All())
			spells += skill.enabled && !skill.form.empty();
		Check("every skill has its spell", m._spells.size() == spells, std::format("{} of {}", m._spells.size(), spells));
		Check("every element has its hit spell", std::all_of(m._hitSpells.begin(), m._hitSpells.end(), [](const auto& a_entry) { return a_entry.second != nullptr; }));
		std::string gaps;
		for (const auto& cls : content.classes.All()) {
			std::set<int> tiers;
			for (const auto& base : m._engine->GetCatalogue().All())
				if (base.cls == cls.id && base.dropWeight > 0)
					tiers.insert(base.tier);
			if (cls.dropWeight > 0 && tiers.size() < (cls.anyTier ? 1 : 10))
				gaps += std::format(" {} ({})", cls.id, tiers.size());
		}
		Check("every kind of gear can drop in every tier", gaps.empty(), gaps);
		if (const auto folder = SKSE::log::log_directory()) {
			std::ofstream file(*folder / "PathOfTamriel-gear.tsv");
			for (const auto& base : m._engine->GetCatalogue().All())
				file << (base.dropWeight > 0 ? "drops" : "known") << '\t' << base.cls << '\t' << base.tier << '\t' << base.name << '\t' << base.key << '\n';
		}

		// ---- A new game -------------------------------------------------------------------------
		co_await Wait{ 2 };
		Console("coc QASmoke");
		const bool in = co_await Until{ playing, 120 };
		Check("the test room loaded", in);
		if (!in) {
			RE::Main::GetSingleton()->GetRuntimeData().quitGame = true;
			co_return;
		}
		co_await Wait{ 3 };
		Note(std::format("Skyrim announced the new game by itself: {}", m._ready));
		if (!m._ready) {
			m.Revert();
			m.GameStarted();
		}
		m._engine->SetStation(true);
		co_await Wait{ 1 };
		const auto position = player->GetPosition();
		Note(std::format("level {}, health {:.0f}, at {:.0f} {:.0f} {:.0f}", player->GetLevel(), Most(player, AV::kHealth), position.x, position.y, position.z));

		const auto make = [&](const char* a_key, Rarity a_rarity, std::vector<ModRoll> a_mods = {}) -> Uid {
			const auto* base = m._engine->GetCatalogue().Find(a_key);
			if (!base) {
				Check("the test's gear exists", false, a_key);
				return 0;
			}
			const auto uid = m._engine->Adopt(*base, 1, a_rarity);
			if (!a_mods.empty())
				state.items.at(uid).mods = std::move(a_mods);
			m.Give(player, uid);
			return uid;
		};
		const auto craft = [&](const Json& a_action) {
			const auto answer = m._engine->Handle({ { "op", "craft.do" }, { "action", a_action } });
			return answer.value("ok", false) ? std::string() : answer.dump();
		};
		const auto wear = [&](Uid a_uid, bool a_on) {
			const auto held = m.Find(a_uid);
			if (!held)
				return false;
			if (a_on)
				equip->EquipObject(player, held->object, held->list, 1, nullptr, false, false, false, true);
			else
				equip->UnequipObject(player, held->object, held->list, 1, nullptr, false, false, false, true);
			return true;
		};
		const auto place = [&](RE::FormID a_id, float a_distance) -> RE::NiPointer<RE::TESObjectREFR> {
			auto* form = RE::TESForm::LookupByID<RE::TESBoundObject>(a_id);
			auto  ref = form ? player->PlaceObjectAtMe(form, false) : nullptr;
			if (ref) {
				auto        where = player->GetPosition();
				const float heading = player->GetAngleZ();
				where.x += std::sin(heading) * a_distance;
				where.y += std::cos(heading) * a_distance;
				ref->SetPosition(where);
			}
			return ref;
		};

		// ---- Buttons ----------------------------------------------------------------------------
		for (const bool way : { true, false }) {
			queued = way;
			m._capturing = true;
			Press(RE::INPUT_DEVICE::kKeyboard, 100);  // F13
			co_await Wait{ 0.5f };
			if (!std::exchange(m._capturing, false))
				break;
		}
		Note(std::format("buttons go {}", queued ? "through Skyrim's queue" : "straight to its listeners"));

		// ---- Items keep their identity ----------------------------------------------------------
		constexpr auto kSword = "Skyrim.esm|0x012EB7";
		const auto     a = make(kSword, Rarity::Normal), b = make(kSword, Rarity::Normal);
		co_await Wait{ 1 };
		{
			const auto one = m.Find(a), two = m.Find(b);
			Check("two equal swords stay two items", one && two && one->list != two->list);
			Check("both count as carried", m._carried.contains(a) && m._carried.contains(b));
		}
		state.Add("currency:formula:9", 5);
		state.Add("scrap:9", 500);
		state.Add("scrap:8", 500);
		auto refusal = craft({ { "type", "currency" }, { "currency", "formula" }, { "tier", 9 }, { "item", a } });
		Check("a currency works on a sword", refusal.empty() && state.items.at(a).rarity == Rarity::Rare, refusal);
		Check("the other sword is unchanged", state.items.at(b).rarity == Rarity::Normal && state.items.at(b).mods.empty());
		if (const auto held = m.Find(a)) {
			const auto* text = held->list->GetByType<RE::ExtraTextDisplayData>();
			Check("Skyrim shows the crafted name", text && text->displayName == DisplayName(state.items.at(a), content).c_str(), text ? text->displayName.c_str() : "no name");
		}
		refusal = craft({ { "type", "temper" }, { "item", a } });
		co_await Wait{ 1 };
		{
			const auto  held = m.Find(a);
			const auto* health = held ? held->list->GetByType<RE::ExtraHealth>() : nullptr;
			Check("tempering makes the sword stronger", refusal.empty() && health && health->health > 1.0f, refusal.empty() ? std::format("{:.2f}", health ? health->health : 0) : refusal);
		}
		const auto mods = state.items.at(a).mods.size();
		refusal = craft({ { "type", "reforge" }, { "item", b } });
		co_await Wait{ 1 };
		{
			const auto held = m.Find(b);
			Check("reforging changes the material", refusal.empty() && held && m.FormOf(state.items.at(b)) == held->object && state.items.at(b).tier == 8,
				refusal.empty() ? std::format("{} (tier {})", held ? held->object->GetName() : "lost", state.items.at(b).tier) : refusal);
		}
		if (const auto held = m.Find(a)) {
			const auto dropped = player->DropObject(held->object, held->list, 1).get();
			co_await Wait{ 1.5f };
			Check("a dropped sword leaves the inventory", dropped && !m.Find(a));
			if (dropped)
				player->PickUpObject(dropped.get(), 1);
			co_await Wait{ 1.5f };
			Check("it is the same sword when picked up", m.Find(a).has_value() && state.items.contains(a) && state.items.at(a).mods.size() == mods);
		}
		if (const auto chest = place(0x020673, 150)) {
			co_await Wait{ 1 };
			if (const auto held = m.Find(a))
				player->RemoveItem(held->object, 1, RE::ITEM_REMOVE_REASON::kStoreInContainer, held->list, chest.get());
			co_await Wait{ 1 };
			const bool left = !m.Find(a);
			RE::ExtraDataList*  list = nullptr;
			RE::TESBoundObject* object = nullptr;
			if (auto* changes = chest->GetInventoryChanges(); changes && changes->entryList)
				for (auto* entry : *changes->entryList)
					if (entry && entry->extraLists)
						for (auto* each : *entry->extraLists)
							if (each && m.Identify(each, entry->object, {}) == a) {
								list = each;
								object = entry->object;
							}
			Check("the sword is known inside a chest", left && list);
			if (list)
				chest->RemoveItem(object, 1, RE::ITEM_REMOVE_REASON::kRemove, list, player);
			co_await Wait{ 1 };
			Check("it comes back from the chest", m.Find(a).has_value());
		}

		// ---- Modifiers --------------------------------------------------------------------------
		co_await Wait{ 1 };
		const auto  necklace = make("Skyrim.esm|0x0877D5", Rarity::Magic, { { "hardy", 5, 30 } });
		const auto  boots = make("Skyrim.esm|0x013910", Rarity::Magic, { { "of-swiftness", 5, 20 } });
		co_await Wait{ 1 };
		const float health = Most(player, AV::kHealth), speed = Now(player, AV::kSpeedMult);
		wear(necklace, true);
		wear(boots, true);
		co_await Wait{ 2 };
		Check("a necklace with 30 health gives 30", std::abs(Most(player, AV::kHealth) - health - 30) < 0.5f, Numbers(health, Most(player, AV::kHealth)));
		Check("boots with 20% speed give 20", std::abs(Now(player, AV::kSpeedMult) - speed - 20) < 0.5f, Numbers(speed, Now(player, AV::kSpeedMult)));
		wear(necklace, false);
		co_await Wait{ 2 };
		Check("the health goes when it comes off", std::abs(Most(player, AV::kHealth) - health) < 0.5f, Numbers(health, Most(player, AV::kHealth)));
		for (int i = 0; i < 10; ++i) {
			wear(necklace, i % 2 == 0);
			co_await Wait{ 0.15f };
		}
		wear(necklace, true);
		co_await Wait{ 2.5f };
		Check("ten quick changes still give 30", std::abs(Most(player, AV::kHealth) - health - 30) < 0.5f, Numbers(health, Most(player, AV::kHealth)));

		// ---- Loot -------------------------------------------------------------------------------
		std::vector<RE::NiPointer<RE::TESObjectREFR>> bodies;
		for (int i = 0; i < 6; ++i)
			if (auto ref = place(i % 2 ? 0x03DE8A : 0x03DE89, 200.0f + 40 * static_cast<float>(i)))
				bodies.push_back(ref);
		co_await Wait{ 3 };
		for (const auto& body : bodies)
			if (auto* actor = body->As<RE::Actor>())
				actor->KillImmediate();
		co_await Wait{ 3 };
		std::size_t looted = 0, drops = 0;
		for (const auto& body : bodies) {
			looted += m._filled.contains(body->GetFormID());
			drops += m._placed.contains(body->GetFormID()) ? m._placed.at(body->GetFormID()).size() : 0;
		}
		Check("dead enemies are given loot", !bodies.empty() && looted == bodies.size(), std::format("{} of {} bodies, {} drops of ours", looted, bodies.size(), drops));
		std::size_t opened = 0;
		for (const RE::FormID id : { 0x020671, 0x020672, 0x020673, 0x07AA90 }) {
			const auto chest = place(id, 150);
			if (!chest)
				continue;
			co_await Wait{ 1 };
			m.LookedAt(chest.get());
			opened += m._filled.contains(chest->GetFormID());
			drops += m._placed.contains(chest->GetFormID()) ? m._placed.at(chest->GetFormID()).size() : 0;
			m.LookedAt(nullptr);
			chest->Disable();
		}
		Check("chests are given loot", opened == 4, std::format("{} of 4", opened));
		Check("something of ours dropped", drops > 0, std::format("{}", drops));
		if (!bodies.empty()) {
			auto* const body = bodies.front().get();
			const auto  gift = m._engine->Adopt(*m._engine->GetCatalogue().Find(kSword), 1, Rarity::Rare);
			m.Give(body, gift);
			const auto uids = m._placed.at(body->GetFormID());
			co_await Wait{ 1 };
			m.LookedAt(body);
			Check("the quick loot list shows a body's loot", m._lootShown, std::format("{} lines", m._lootLines.size()));
			// The mod sending the list isn't enough: the page has to show it, and keep showing it.
			const auto onScreen = [&] {
				answer = -1;
				m._prisma->Invoke(m._view, "(() => { const box = document.querySelector('#hud-loot'); return box && box.getBoundingClientRect().height > 0 ? box.querySelectorAll('.loot-line').length : 0; })()",
					[](const char* a_result) { answer = a_result ? std::atoi(a_result) : 0; });
			};
			co_await Wait{ 0.7f };
			Shot("loot-list");
			for (const char* when : { "at once", "two seconds later" }) {
				onScreen();
				co_await Until{ [] { return answer >= 0; }, 2 };
				Check(std::format("the loot list is on the screen {}", when), answer > 0 && m._lootShown, std::format("{} lines, sent {}", answer.load(), m._lootShown));
				co_await Wait{ 2 };
			}
			m.LookedAt(body);
			key("keys.takeAll");
			co_await Wait{ 2 };
			Check("the take all key brings the sword along", m._carried.contains(gift) && m.Find(gift).has_value());
			Check("materials go to the stash", std::none_of(uids.begin(), uids.end(), [&](Uid a_uid) { return state.bundles.contains(a_uid); }));
			m.LookedAt(nullptr);
		}
		for (const auto& body : bodies)
			body->Disable();

		// ---- Skills and hits --------------------------------------------------------------------
		Console("tcai");  // nobody fights back. Their AI has to stay on, because magic does nothing to an actor without it.
		const float share = Difficulty();
		Note(std::format("at this difficulty the player does {:.0f}% damage", share * 100));
		const auto fight = [&](float a_distance) {
			auto ref = place(0x03DE8A, a_distance);
			if (auto* actor = ref ? ref->As<RE::Actor>() : nullptr) {
				// Enough health for any test, and none of it coming back.
				actor->AsActorValueOwner()->SetBaseActorValue(AV::kHealth, 500);
				actor->AsActorValueOwner()->SetBaseActorValue(AV::kHealRate, 0);
			}
			return ref;
		};
		const auto blade = make(kSword, Rarity::Magic, { { "ember", 5, 20 }, { "of-thirst", 9, 10 }, { "of-feasting", 4, 20 } });
		state.skills["firebolt"] = 1;
		co_await Wait{ 1 };
		auto loadouts = m._engine->GetLoadouts();
		refusal = loadouts.SetWeapon(state.active, "main", blade);
		m.EquipLoadout();
		co_await Wait{ 2.5f };
		{
			const auto held = m.Find(blade);
			Check("the loadout equips its weapon", refusal.empty() && held && held->worn, refusal);
		}
		player->DrawWeaponMagicHands(true);
		if (const auto target = fight(150)) {
			co_await Wait{ 3 };
			auto* const actor = target->As<RE::Actor>();
			for (const auto element : Forms::kElements) {
				const auto  resist = element == "fire" ? AV::kResistFire : element == "frost" ? AV::kResistFrost : element == "shock" ? AV::kResistShock : AV::kPoisonResist;
				const float expected = 4 * share * (element == "physical" ? 1 : 1 - Now(actor, resist) / 100);
				const float before = Now(actor, AV::kHealth);
				m.Strike(actor, element, 4);
				co_await Wait{ 0.5f };
				Check(std::format("4 added {} damage does {:.1f} after resistance and difficulty", element, expected), std::abs(before - Now(actor, AV::kHealth) - expected) < 0.3f, Numbers(before, Now(actor, AV::kHealth)));
			}
			target->Disable();
		}
		if (const auto target = fight(90)) {
			co_await Wait{ 3 };
			auto* const actor = target->As<RE::Actor>();
			const float before = Now(actor, AV::kHealth);
			player->AsActorValueOwner()->DamageActorValue(AV::kHealth, 60);
			const float health = Now(player, AV::kHealth);
			m._seen = {};
			attack(false);
			co_await Wait{ 0.4f };
			Shot("sword");
			co_await Wait{ 2.5f };
			// The iron sword does about 7 and its modifier 20 more.
			const float dealt = before - Now(actor, AV::kHealth);
			Check("a sword hit lands with its fire damage once", dealt > 21 * share && dealt < 32 * share, Numbers(before, Now(actor, AV::kHealth)));
			Check("the sword's 10 health on hit arrives", Now(player, AV::kHealth) - health > 9.5f && Now(player, AV::kHealth) - health < 16, Numbers(health, Now(player, AV::kHealth)));
			Check("the mod knows what the sword did", m._seen.hits == 1 && m._seen.damage > 3 && m._seen.damage < 15 && !m._seen.left, std::format("{} hits, {:.1f} damage", m._seen.hits, m._seen.damage));

			// A support on the plain attack: 25% of its damage again as fire.
			auto& item = state.items.at(blade);
			item.sockets.resize(2);
			state.supports["forge-heart"] = 5;
			refusal = m._engine->GetLoadouts().SetSupport(state.active, "main", 0, "forge-heart");
			m.RefreshSkills();
			Check("a support fits the plain attack", refusal.empty() && m._slots.contains("main") && m._slots.at("main").stats.contains("fireShare"), refusal);
			attack(false);
			co_await Wait{ 2.5f };
			target->Disable();
		}
		// Every hit is the spell's own damage, 20 from the sword, and the support's 25% on top. Nords resist frost.
		const auto lost = [&](RE::Actor* a_actor, const std::string& a_skill) {
			const float damage = static_cast<float>(m._casts.at(a_skill).stats.at("damage"));
			const auto& effect = m._spells.at(a_skill)->GetCostliestEffectItem()->baseEffect->data;
			const float burning = damage * effect.taperWeight * effect.taperDuration / (effect.taperCurve + 1);  // Skyrim's fire burns on
			const float resist = a_skill == "ice-spike" ? Now(a_actor, AV::kResistFrost) / 100 : 0;
			return ((damage + burning) * (1 - resist) + 20 + damage / 4) * share;
		};
		for (const std::string skill : { "firebolt", "ice-spike", "lightning-bolt", "fireball" }) {
			const auto target = fight(400);
			if (!target)
				continue;
			state.skills[skill] = 1;
			refusal = m._engine->GetLoadouts().SetSkill(state.active, "main", skill);
			m.RefreshSkills();
			co_await Wait{ 2.5f };
			player->AsActorValueOwner()->RestoreActorValue(AV::kMagicka, 1000);
			auto* const actor = target->As<RE::Actor>();
			const float before = Now(actor, AV::kHealth), magicka = Now(player, AV::kMagicka);
			m._seen = {};
			attack(false);
			co_await Wait{ 0.15f };
			const float left = Now(player, AV::kMagicka);
			const bool  fired = player->AsActorState()->GetAttackState() == RE::ATTACK_STATE_ENUM::kNone;
			Shot(("cast-" + skill).c_str());
			co_await Wait{ 1.5f };
			Check(std::format("a click casts {} instead of swinging", skill), refusal.empty() && fired && left < magicka, refusal.empty() ? Numbers(magicka, left) : refusal);
			const float expected = refusal.empty() ? lost(actor, skill) : 0;
			Check(std::format("{} hits once, for {:.1f}", skill, expected), m._seen.hits == 1 && std::abs(before - Now(actor, AV::kHealth) - expected) < 1.5f, std::format("{} hits, {}", m._seen.hits, Numbers(before, Now(actor, AV::kHealth))));
			target->Disable();
		}
		if (const auto target = fight(90)) {
			state.supports["twin-paths"] = 3;
			m._engine->GetLoadouts().SetSkill(state.active, "main", "firebolt");
			refusal = m._engine->GetLoadouts().SetSupport(state.active, "main", 1, "twin-paths");
			m.RefreshSkills();
			co_await Wait{ 2.5f };
			auto* const actor = target->As<RE::Actor>();
			const float before = Now(actor, AV::kHealth);
			m._seen = {};
			attack(false);
			player->AsActorValueOwner()->DamageActorValue(AV::kHealth, 40);
			player->AsActorValueOwner()->DamageActorValue(AV::kStamina, 40);
			co_await Wait{ 1.5f };
			Shot("hud");
			const float expected = static_cast<float>(m._seen.hits) * lost(actor, "firebolt");
			Check(std::format("three projectiles hit {} times, for {:.1f}", m._seen.hits, expected), refusal.empty() && m._seen.hits >= 1 && m._seen.hits <= 3 && std::abs(before - Now(actor, AV::kHealth) - expected) < 1.5f, refusal.empty() ? Numbers(before, Now(actor, AV::kHealth)) : refusal);

			// The last hit: 10 health for each hit and 20 for the kill.
			actor->AsActorValueOwner()->DamageActorValue(AV::kHealth, Now(actor, AV::kHealth) - 1);
			player->AsActorValueOwner()->RestoreActorValue(AV::kHealth, 1000);
			player->AsActorValueOwner()->DamageActorValue(AV::kHealth, 90);
			const float health = Now(player, AV::kHealth);
			m._seen = {};
			attack(false);
			co_await Wait{ 2 };
			const float gained = Now(player, AV::kHealth) - health, due = static_cast<float>(m._seen.hits) * 10 + 20;
			Check("a kill gives its 20 health", actor->IsDead() && std::abs(gained - due) < 5, std::format("{} hits, {}", m._seen.hits, Numbers(health, Now(player, AV::kHealth))));
			co_await Wait{ 1 };
			target->Disable();
		}
		const auto dagger = make("Skyrim.esm|0x01397E", Rarity::Normal);
		co_await Wait{ 1 };
		refusal = m._engine->GetLoadouts().SetWeapon(state.active, "off", dagger);
		m._engine->GetLoadouts().SetSkill(state.active, "main", "");
		m.EquipLoadout();
		if (const auto target = fight(90)) {
			co_await Wait{ 3 };
			m._seen = {};
			attack(true);
			co_await Wait{ 2 };
			Check("an off-hand hit counts for the off hand", refusal.empty() && m._seen.hits == 1 && m._seen.left && m._seen.damage > 1, refusal.empty() ? std::format("{} hits, {:.1f} damage, left {}", m._seen.hits, m._seen.damage, m._seen.left) : refusal);
			target->Disable();
		}
		for (const auto& [slot, skill] : std::map<std::string, std::string>{ { "off", "ice-spike" }, { "power", "fast-healing" }, { "middle", "lightning-bolt" } }) {
			state.skills[skill] = 1;
			refusal = m._engine->GetLoadouts().SetSkill(state.active, slot, skill);
			m.RefreshSkills();
			player->AsActorValueOwner()->RestoreActorValue(AV::kMagicka, 1000);
			co_await Wait{ 1.5f };
			const float magicka = Now(player, AV::kMagicka);
			if (slot == "off")
				attack(true);
			else if (slot == "power")
				key("keys.powerSkill");
			else
				Press(RE::INPUT_DEVICE::kMouse, static_cast<std::uint32_t>(m._engine->GetSettings().Int("keys.middleSkill")) - SKSE::InputMap::kMacro_MouseButtonOffset);
			co_await Wait{ 0.2f };
			const float left = Now(player, AV::kMagicka);
			co_await Wait{ 1 };
			Check(std::format("the button for \"{}\" casts its skill", slot), refusal.empty() && left < magicka, refusal.empty() ? Numbers(magicka, left) : refusal);
		}
		const auto bow = make("Skyrim.esm|0x013985", Rarity::Normal);
		if (auto* arrows = RE::TESForm::LookupByID<RE::TESAmmo>(0x01397D)) {
			player->AddObjectToContainer(arrows, nullptr, 20, nullptr);
			equip->EquipObject(player, arrows);
		}
		co_await Wait{ 1 };
		refusal = m._engine->GetLoadouts().SetWeapon((state.active + 1) % static_cast<int>(state.loadouts.size()), "main", bow);
		key("keys.swapLoadout");
		co_await Wait{ 2.5f };
		{
			const auto held = m.Find(bow);
			Check("the switch key equips the other loadout's bow", refusal.empty() && held && held->worn, refusal);
		}
		if (const auto target = fight(300)) {
			co_await Wait{ 3 };
			m._seen = {};
			attack(false, 2);
			co_await Wait{ 4 };
			Check("an arrow hits once", m._seen.hits == 1 && m._seen.damage > 5 && !m._seen.left, std::format("{} hits, {:.1f} damage", m._seen.hits, m._seen.damage));
			target->Disable();
		}
		m._engine->GetLoadouts().Activate(0);
		m.EquipLoadout();
		co_await Wait{ 2.5f };
		{
			const auto held = m.Find(blade);
			Check("switching back equips the sword", held && held->worn);
		}

		// ---- Screens ----------------------------------------------------------------------------
		for (const char* screen : { "crafting", "skills", "stash", "filter", "settings" }) {
			if (std::string_view(screen) == "crafting")
				m.Open(screen);  // it has no key of its own
			else
				key(std::format("keys.{}", screen).c_str());
			co_await Wait{ 1.5f };
			const bool open = m.Focused();
			Shot(screen);
			co_await Wait{ 2 };
			m._prisma->Invoke(m._view, "close()");
			co_await Wait{ 1 };
			Check(std::format("the {} screen opens and closes", screen), open && !m.Focused(), std::format("open {}, closed {}", open, !m.Focused()));
		}

		// ---- Saving -----------------------------------------------------------------------------
		constexpr auto kSave = "PathOfTamrielSelfTest";
		// What lies in containers that are gone by then is forgotten on purpose, so only the player's own things count.
		const auto mine = [&] {
			std::string text;
			for (const auto& item : m._engine->SaveGame()["items"])
				if (m._carried.contains(item.value("uid", Uid{ 0 })))
					text += item.dump() + "\n";
			return text;
		};
		const auto     items = mine();
		const auto     carried = m._carried.size();
		const float    worn = Most(player, AV::kHealth);
		RE::BGSSaveLoadManager::GetSingleton()->Save(kSave);
		co_await Wait{ 5 };
		state.skills.clear();  // the load has to bring this back
		RE::BGSSaveLoadManager::GetSingleton()->Load(kSave, true);
		// Loading sets the mod's clock back to zero.
		const bool reset = co_await Until{ [&, before = m._clock] { return m._clock < before; }, 60 };
		const bool back = reset && co_await Until{ [&] { return m._ready && playing(); }, 120 };
		co_await Wait{ 4 };
		Check("the save loads", back);
		if (back) {
			Check("the items are the same after loading", !items.empty() && mine() == items, std::format("{} before, {} after", carried, m._carried.size()));
			Check("the skills are back after loading", state.skills.contains("firebolt"));
			const auto held = m.Find(a);
			Check("the crafted sword is still that sword", held && held->list && held->object == m.FormOf(state.items.at(a)));
			Check("worn health counts once after loading", std::abs(Most(player, AV::kHealth) - worn) < 0.5f, Numbers(worn, Most(player, AV::kHealth)));
		}

		// ---- Skyrim's own menus -----------------------------------------------------------------
		const auto menu = [](std::string_view a_menu, bool a_show) {
			RE::UIMessageQueue::GetSingleton()->AddMessage(RE::BSFixedString(a_menu), a_show ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide, nullptr);
		};
		menu(RE::MagicMenu::MENU_NAME, true);
		Check("Skyrim's magic menu makes way for the skills", co_await Until{ [&] { return m.Focused() && !ui->IsMenuOpen(RE::MagicMenu::MENU_NAME); }, 5 });
		co_await Wait{ 1 };
		const char* const vanilla = "document.querySelector('.top-end button').click()";
		m._prisma->Invoke(m._view, vanilla);
		co_await Wait{ 2 };
		Check("the button for Skyrim's own menu opens it", !m.Focused() && ui->IsMenuOpen(RE::MagicMenu::MENU_NAME));
		menu(RE::MagicMenu::MENU_NAME, false);
		co_await Wait{ 1 };
		const auto gone = [=] { return !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME) && !player->GetOccupiedFurniture(); };
		for (const auto& [name, id] : std::map<std::string, RE::FormID>{ { "forge", 0x0CAE0B }, { "enchanting table", 0x0BAD0D } }) {
			const auto station = place(id, 200);
			if (!station)
				continue;
			co_await Wait{ 2 };
			station->ActivateRef(player, 0, nullptr, 0, false);
			const bool ours = co_await Until{ [&] { return m.Focused(); }, 12 };
			co_await Wait{ 1 };
			Shot(name == "forge" ? "forge" : "enchanting");
			Check(std::format("the {} opens the crafting screen", name), ours && m._station.get().get() == station.get() && !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME));
			co_await Wait{ 1 };
			m._prisma->Invoke(m._view, "close()");
			co_await Wait{ 0.5f };
			Check(std::format("the game goes on after closing the screen at the {}", name), !ui->GameIsPaused() && !m.Focused() && !ui->IsMenuOpen(RE::TutorialMenu::MENU_NAME));
			Shot(name == "forge" ? "forge-closed" : "enchanting-closed");
			bool left = co_await Until{ gone, 8 };
			Check(std::format("the player leaves the {} after closing the screen", name), left);
			if (!left) {
				// What does get the player up?
				const std::vector<std::pair<const char*, std::function<void()>>> ways{
					{ "moving", [&] { Press(RE::INPUT_DEVICE::kKeyboard, RE::ControlMap::GetSingleton()->GetMappedKey(RE::UserEvents::GetSingleton()->forward, RE::INPUT_DEVICE::kKeyboard), 0.5f); } },
					{ "activating", [&] { Press(RE::INPUT_DEVICE::kKeyboard, RE::ControlMap::GetSingleton()->GetMappedKey(RE::UserEvents::GetSingleton()->activate, RE::INPUT_DEVICE::kKeyboard)); } },
					{ "a get-up package", [&] { player->InitiateGetUpPackage(); } },
					{ "stopping at once", [&] { player->StopInteractingQuick(true); } },
				};
				for (const auto& [way, act] : ways) {
					act();
					left = co_await Until{ [&, start = m._clock] { return m._clock > start + 2 && gone(); }, 5 };
					Note(std::format("{} {}", way, left ? "gets the player up" : "doesn't get the player up"));
					if (left)
						break;
				}
			}
			co_await Wait{ 2 };
			station->ActivateRef(player, 0, nullptr, 0, false);
			Check(std::format("the {} works again", name), co_await Until{ [&] { return m.Focused(); }, 12 });
			co_await Wait{ 1 };
			m._prisma->Invoke(m._view, vanilla);
			const bool theirs = co_await Until{ [&] { return ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME); }, 5 };
			co_await Wait{ 1.5f };
			Shot(name == "forge" ? "forge-skyrim" : "enchanting-skyrim");
			Check(std::format("the {} can open Skyrim's crafting menu", name), theirs && ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME) && !m.Focused());
			co_await Wait{ 1 };
			Press(RE::INPUT_DEVICE::kKeyboard, 15);  // Tab
			left = co_await Until{ gone, 8 };
			Check(std::format("the player leaves Skyrim's crafting menu at the {} with Tab", name), left, std::format("menu {}, seated {}", ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME), static_cast<bool>(player->GetOccupiedFurniture())));
			if (!left) {
				RE::CraftingMenu::QuitMenu();
				Note(std::format("quitting it by hand {}", co_await Until{ gone, 8 } ? "works" : "doesn't work"));
			}
			co_await Wait{ 1 };
			station->Disable();
		}

		const auto start = std::chrono::steady_clock::now();
		m.Sync();
		Note(std::format("one inventory check takes {:.2f} ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count()));
		Note(std::format("{} frames found the mod busy on another thread", m._skipped.load()));
		logs::info("SELFTEST DONE {} passed, {} failed", passed, failed);
		co_await Wait{ 1 };
		RE::Main::GetSingleton()->GetRuntimeData().quitGame = true;
	}
}
