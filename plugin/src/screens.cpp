#include "Mod.h"

namespace pot::game
{
	namespace
	{
		constexpr auto kCrafting = "Crafting Menu"sv, kMagic = "MagicMenu"sv;

		void ShowMenu(std::string_view a_menu, bool a_show)
		{
			RE::UIMessageQueue::GetSingleton()->AddMessage(RE::BSFixedString(a_menu), a_show ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide, nullptr);
		}

		/// Forges, grindstones, workbenches and enchanting tables. Smelters, tanning racks, cooking pots and alchemy
		/// tables keep Skyrim's own menu.
		bool IsOurStation(RE::TESObjectREFR* a_station)
		{
			const auto* furniture = a_station && a_station->GetBaseObject() ? a_station->GetBaseObject()->As<RE::TESFurniture>() : nullptr;
			if (!furniture)
				return false;
			using Bench = RE::TESFurniture::WorkBenchData::BenchType;
			switch (furniture->workBenchData.benchType.get()) {
			case Bench::kSmithingWeapon:
			case Bench::kSmithingArmor:
			case Bench::kEnchanting:
			case Bench::kEnchantingExperiment:
				return true;
			case Bench::kCreateObject:
				return furniture->HasKeywordString("CraftingSmithingForge") || furniture->HasKeywordString("CraftingSmithingSkyforge");
			default:
				return false;
			}
		}
	}

	void Mod::CreateView()
	{
		_prisma = PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI1>();
		if (!_prisma) {
			logs::error("Prisma UI is not installed, so the screens can't open");
			RE::DebugMessageBox("Path of Tamriel needs Prisma UI for its screens. Install Prisma UI and start again.");
			return;
		}
		_view = _prisma->CreateView("PathOfTamriel/index.html");
		if (auto* newer = PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI2>())
			newer->RegisterConsoleCallback(_view, [](PrismaView, PRISMA_UI_API::ConsoleMessageLevel a_level, const char* a_text) {
				if (a_level == PRISMA_UI_API::ConsoleMessageLevel::Error || a_level == PRISMA_UI_API::ConsoleMessageLevel::Warning)
					logs::warn("screens: {}", a_text ? a_text : "");
			});
		_prisma->RegisterJSListener(_view, "potSend", [](const char* a_text) {
			Later([text = std::string(a_text ? a_text : "")] { Self().Received(text); });
		});
	}

	void Mod::Send(const Json& a_message)
	{
		if (_prisma && _viewReady)
			_prisma->InteropCall(_view, "potReceive", a_message.dump(-1, ' ', false, Json::error_handler_t::replace).c_str());
	}

	void Mod::Received(const std::string& a_text)
	{
		const auto request = Json::parse(a_text, nullptr, false);
		if (!request.is_object())
			return;
		const auto op = Get<std::string>(request, "op", "");
		if (op == "ui.ready") {
			_viewReady = true;
			_shownGauges.clear();
			_shownSkills.clear();
			ShowSkills();
			MenuChanged({}, false);
		} else if (op == "ui.close") {
			Close();
		} else if (op == "ui.capture") {
			_capturing = Get(request, "on", true);
		} else if (op == "ui.vanilla") {
			// Back to Skyrim's own version of this screen, once.
			Close(false);
			const auto station = _station.get();
			if (Get<std::string>(request, "menu", "") == "magic") {
				_vanillaNext = true;
				ShowMenu(kMagic, true);
			} else if (station) {
				// The player is still at the station, so its menu only has to come back.
				_vanillaNext = true;
				ShowMenu(kCrafting, true);
			}
		} else {
			auto answer = _engine->Handle(request);
			if (op.starts_with("debug.")) {
				SettleMirrored();
				Sync();
			}
			answer["type"] = "answer";
			Send(answer);
		}
	}

	bool Mod::Focused() const { return _prisma && _prisma->HasAnyActiveFocus(); }

	bool Mod::InGameplay() const
	{
		auto*       ui = RE::UI::GetSingleton();
		const auto* controls = RE::ControlMap::GetSingleton();
		const auto* player = RE::PlayerCharacter::GetSingleton();
		return _ready && ui && player && player->Is3DLoaded() && !player->IsDead() && !Focused() && !ui->GameIsPaused() && !ui->IsItemMenuOpen() && !ui->IsModalMenuOpen() && !ui->IsApplicationMenuOpen() &&
		       !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) && !ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) && !ui->IsMenuOpen(kCrafting) && controls && controls->IsMovementControlsEnabled() && controls->GetRuntimeData().textEntryCount == 0;
	}

	void Mod::Open(const std::string& a_screen)
	{
		if (!_ready)
			return;
		if (!_prisma || !_viewReady) {
			RE::DebugMessageBox("The Path of Tamriel screens could not be loaded. Check that Prisma UI and Media Keys Fix SKSE are installed and up to date.");
			return;
		}
		Sync(true);
		_engine->SetStation(static_cast<bool>(_station.get()));
		Send({ { "type", "open" }, { "screen", a_screen }, { "station", static_cast<bool>(_station.get()) } });
		_prisma->Focus(_view, _engine->GetSettings().Flag("ui.pause"));
		MenuChanged({}, true);
	}

	void Mod::LeaveStation()
	{
		const auto seat = RE::PlayerCharacter::GetSingleton()->GetOccupiedFurniture().get();
		if (IsOurStation(seat.get()) && !RE::UI::GetSingleton()->IsMenuOpen(kCrafting))
			RE::CraftingMenu::QuitMenu();
	}

	void Mod::Close(bool a_leave)
	{
		_capturing = false;
		if (_prisma && _prisma->HasFocus(_view))
			_prisma->Unfocus(_view);
		Later([this, a_leave] {
			SyncSoon();
			MenuChanged({}, false);
			if (a_leave)
				LeaveStation();
		});
	}

	void Mod::Notify(const std::string& a_text, const std::string& a_color)
	{
		if (_viewReady)
			Send({ { "type", "note" }, { "text", a_text }, { "color", a_color } });
		else
			RE::SendHUDMessage::ShowHUDMessage(a_text.c_str());
	}

	void Mod::ShowSkills()
	{
		if (!_viewReady || !_ready)
			return;
		Json slots = Json::array();
		for (const char* slot : kSlots) {
			const auto r = In(slot);
			// A plain attack is nothing to show.
			if (!r || r->skill->status == "basic") {
				slots.push_back({ { "slot", slot }, { "skill", "" } });
				continue;
			}
			const auto ready = _cooldowns.find(r->skill->id);
			slots.push_back({ { "slot", slot }, { "skill", r->skill->id }, { "name", r->skill->name }, { "tags", r->skill->tags }, { "problem", !r->problem.empty() }, { "cooldown", r->Stat("cooldown") },
				{ "left", ready == _cooldowns.end() ? 0.0 : std::max(0.0, ready->second - _clock) } });
		}
		const Json message{ { "type", "skills" }, { "loadout", _engine->GetState().active + 1 }, { "slots", slots }, { "combat", RE::PlayerCharacter::GetSingleton()->IsInCombat() } };
		// The page counts cooldowns down by itself, so it only has to hear when one starts or ends.
		std::string same = message.dump();
		for (const auto& [id, ready] : _cooldowns)
			same += id + std::to_string(ready > _clock ? ready : 0);
		for (std::size_t at = 0; (at = same.find("\"left\":", at)) != std::string::npos;)
			same.erase(at, same.find_first_of(",}", at) - at);
		if (same == _shownSkills)
			return;
		_shownSkills = std::move(same);
		Send(message);
	}

	void Mod::ShowGauges()
	{
		if (!_viewReady || !_ready)
			return;
		Json gauges = Json::array();
		for (const auto& gauge : _runner.Gauges())
			if (gauge.enabled)
				if (const double value = _runner.GetGauge(gauge.id); value > 0.05)
					gauges.push_back({ { "id", gauge.id }, { "name", gauge.name }, { "color", gauge.color }, { "max", gauge.max }, { "points", gauge.points }, { "value", std::round(value * 10) / 10 } });
		const Json message{ { "type", "gauges" }, { "gauges", gauges }, { "barrier", std::round(_runner.Barrier()) } };
		if (auto text = message.dump(); text != _shownGauges) {
			_shownGauges = std::move(text);
			Send(message);
		}
	}

	void Mod::Key(std::uint32_t a_code, bool a_down)
	{
		if (!_engine)
			return;
		const auto& settings = _engine->GetSettings();
		const auto  is = [&](int a_key) { return a_key > 0 && static_cast<int>(a_code) == a_key; };
		if (_capturing) {
			if (a_down) {
				_capturing = false;
				Send({ { "type", "key" }, { "code", a_code } });
			}
			return;
		}
		if (is(settings.Int("keys.modifier"))) {
			_padModifier = a_down;
			return;
		}
		const bool pad = settings.Int("keys.modifier") == 0 || _padModifier;
		const char* slot = is(settings.Int("keys.powerSkill")) || (pad && is(settings.Int("keys.padPower"))) ? "power" : is(settings.Int("keys.middleSkill")) || (pad && is(settings.Int("keys.padMiddle"))) ? "middle" : nullptr;
		if (!a_down) {
			// The modifier may be up already, so either key lets go.
			if (is(settings.Int("keys.powerSkill")) || is(settings.Int("keys.padPower")))
				LetGo("power");
			if (is(settings.Int("keys.middleSkill")) || is(settings.Int("keys.padMiddle")))
				LetGo("middle");
			return;
		}
		if (!InGameplay())
			return;
		if (slot) {
			if (Fire(slot, true) && In(slot)->skill->trigger == "hold")
				_held.insert(slot);
		} else if (is(settings.Int("keys.takeAll")) && _lootShown) {
			TakeAll();
		} else if (is(settings.Int("keys.swapLoadout"))) {
			_engine->GetLoadouts().Cycle();
			EquipLoadout();
		} else {
			_station = RE::ObjectRefHandle();
			if (is(settings.Int("keys.crafting")))
				Open("crafting");
			else if (is(settings.Int("keys.skills")))
				Open("skills");
			else if (is(settings.Int("keys.stash")))
				Open("stash");
			else if (is(settings.Int("keys.filter")))
				Open("filter");
			else if (is(settings.Int("keys.settings")))
				Open("settings");
		}
	}

	void Mod::MenuChanged(std::string_view a_menu, bool a_opening)
	{
		if (!_ready || !_engine)
			return;
		const auto& settings = _engine->GetSettings();
		if (a_opening && (a_menu == kMagic || a_menu == kCrafting)) {
			if (std::exchange(_vanillaNext, false) || !_viewReady) {
				// The player asked for Skyrim's own menu.
			} else if (a_menu == kMagic && settings.Flag("ui.replaceMagic")) {
				_openNext = "skills";
				_station = RE::ObjectRefHandle();
			} else if (a_menu == kCrafting && settings.Flag("ui.replaceStations")) {
				_station = RE::PlayerCharacter::GetSingleton()->GetOccupiedFurniture();
				if (IsOurStation(_station.get().get()))
					_openNext = "crafting";
			}
			if (!_openNext.empty()) {
				ShowMenu(a_menu, false);
				ShowMenu(RE::TweenMenu::MENU_NAME, false);
			}
		} else if (!a_opening && !_openNext.empty() && (a_menu == kMagic || a_menu == kCrafting)) {
			Open(std::exchange(_openNext, {}));
		} else if (a_opening && a_menu == RE::TutorialMenu::MENU_NAME && (!_openNext.empty() || !RE::UI::GetSingleton()->IsMenuOpen(kCrafting)) && settings.Flag("ui.replaceStations") &&
				   IsOurStation(RE::PlayerCharacter::GetSingleton()->GetOccupiedFurniture().get().get())) {
			// The first time at a station, Skyrim explains its own menu there and pauses the game. That menu isn't open.
			ShowMenu(a_menu, false);
		}
		Send({ { "type", "visible" }, { "on", InGameplay() } });
	}
}
