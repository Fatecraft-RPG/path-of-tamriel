#include "Mod.h"
#include "selftest.h"

#include <random>

namespace pot::game
{
	namespace
	{
		constexpr std::uint32_t kSaveId = 'PoTa', kSaveRecord = 'STAT', kSaveVersion = 1;

		/// Calls a_work for every event of one kind.
		template <class Event>
		class Sink : public RE::BSTEventSink<Event>
		{
		public:
			using Work = std::function<void(const Event&)>;

			static void Add(RE::BSTEventSource<Event>* a_source, Work a_work)
			{
				static Sink sink;
				sink._work = std::move(a_work);
				if (a_source)
					a_source->AddEventSink(&sink);
			}

			RE::BSEventNotifyControl ProcessEvent(const Event* a_event, RE::BSTEventSource<Event>*) override
			{
				if (a_event)
					_work(*a_event);
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			Work _work;
		};

		struct PlayerUpdate
		{
			static void Thunk(RE::PlayerCharacter* a_this, float a_delta)
			{
				func(a_this, a_delta);
				Mod::Self().Tick(a_delta);
			}
			static inline REL::Relocation<decltype(Thunk)> func;
		};

		struct PlayerDamage
		{
			static void Thunk(RE::PlayerCharacter* a_this, RE::Actor* a_attacker, float a_damage)
			{
				// The health is gone by now, and the rest of this function decides whether that was deadly.
				func(a_this, a_attacker, Mod::Self().Wounded(a_attacker, a_damage));
			}
			static inline REL::Relocation<decltype(Thunk)> func;
		};

		/// Every swing, shot and step is an event of the player's animations.
		struct PlayerAnimation
		{
			static RE::BSEventNotifyControl Thunk(RE::BSTEventSink<RE::BSAnimationGraphEvent>* a_this, RE::BSAnimationGraphEvent* a_event, RE::BSTEventSource<RE::BSAnimationGraphEvent>* a_source)
			{
				if (a_event && a_event->holder && a_event->holder->IsPlayerRef()) {
					const std::string_view tag = a_event->tag;
					if (tag == "weaponSwing" || tag == "weaponLeftSwing" || spdlog::should_log(spdlog::level::debug))
						Mod::Later([tag = std::string(tag)] { Mod::Self().Animated(tag); });
				}
				return func(a_this, a_event, a_source);
			}
			static inline REL::Relocation<decltype(Thunk)> func;
		};

		/// Lets the mod take a button before Skyrim's own handler sees it.
		template <class Handler, Mod::Press (Mod::*Takes)(const RE::ButtonEvent*)>
		struct Button
		{
			static void Thunk(Handler* a_this, RE::ButtonEvent* a_event, RE::PlayerControlsData* a_data)
			{
				auto press = Mod::Press::kPass;
				if (a_event) {
					const auto lock = Mod::Self().Lock();
					press = (Mod::Self().*Takes)(a_event);
				}
				if (press == Mod::Press::kTaken)
					return;
				if (press == Mod::Press::kPass) {
					func(a_this, a_event, a_data);
					return;
				}
				const auto name = std::exchange(a_event->AsIDEvent()->userEvent, RE::UserEvents::GetSingleton()->rightAttack);
				func(a_this, a_event, a_data);
				a_event->AsIDEvent()->userEvent = name;
			}
			static inline REL::Relocation<decltype(Thunk)> func;

			static void Install()
			{
				// Skyrim 1.7.99 put two new functions in front of this one.
				REL::Relocation<std::uintptr_t> table{ Handler::VTABLE[0] };
				func = table.write_vfunc(REL::VersionShift(0x04, 2, SKSE::RUNTIME_SSE_1_7_99), Thunk);
			}
		};

		void Hook()
		{
			REL::Relocation<std::uintptr_t> player{ RE::PlayerCharacter::VTABLE[0] };
			PlayerUpdate::func = player.write_vfunc(0xAD, PlayerUpdate::Thunk);
			PlayerDamage::func = player.write_vfunc(0x104, PlayerDamage::Thunk);
			REL::Relocation<std::uintptr_t> animations{ RE::PlayerCharacter::VTABLE[2] };
			PlayerAnimation::func = animations.write_vfunc(0x01, PlayerAnimation::Thunk);
			Button<RE::AttackBlockHandler, &Mod::AttackButton>::Install();
			Button<RE::ShoutHandler, &Mod::ShoutButton>::Install();
			Button<RE::ReadyWeaponHandler, &Mod::ReadyButton>::Install();
		}
	}

	Mod& Mod::Self()
	{
		static Mod mod;
		return mod;
	}

	void Mod::Later(std::function<void()> a_work)
	{
		SKSE::GetTaskInterface()->AddTask([work = std::move(a_work)] {
			const auto lock = Self().Lock();
			work();
		});
	}

	RE::ActorValue ActorValueFrom(std::string_view a_name)
	{
		using AV = RE::ActorValue;
		static const std::map<std::string_view, AV> values{
			{ "Health", AV::kHealth }, { "Magicka", AV::kMagicka }, { "Stamina", AV::kStamina },
			{ "HealRate", AV::kHealRate }, { "MagickaRate", AV::kMagickaRate }, { "StaminaRate", AV::kStaminaRate },
			{ "HealRateMult", AV::kHealRateMult }, { "MagickaRateMult", AV::kMagickaRateMult }, { "StaminaRateMult", AV::kStaminaRateMult },
			{ "DamageResist", AV::kDamageResist }, { "FireResist", AV::kResistFire }, { "FrostResist", AV::kResistFrost },
			{ "ElectricResist", AV::kResistShock }, { "PoisonResist", AV::kPoisonResist }, { "MagicResist", AV::kResistMagic },
			{ "DiseaseResist", AV::kResistDisease }, { "AttackDamageMult", AV::kAttackDamageMult }, { "WeaponSpeedMult", AV::kWeaponSpeedMult },
			{ "CriticalChance", AV::kCriticalChance }, { "SpeedMult", AV::kSpeedMult }, { "CarryWeight", AV::kCarryWeight },
			{ "BlockPowerModifier", AV::kBlockPowerModifier }, { "RestorationPowerModifier", AV::kRestorationPowerModifier },
			{ "DestructionPowerModifier", AV::kDestructionPowerModifier }, { "ConjurationPowerModifier", AV::kConjurationPowerModifier },
			{ "OneHandedPowerModifier", AV::kOneHandedPowerModifier }, { "TwoHandedPowerModifier", AV::kTwoHandedPowerModifier },
			{ "MarksmanPowerModifier", AV::kMarksmanPowerModifier }, { "UnarmedDamage", AV::kUnarmedDamage },
			{ "OneHanded", AV::kOneHanded }, { "TwoHanded", AV::kTwoHanded }, { "Archery", AV::kArchery }, { "Block", AV::kBlock },
			{ "Smithing", AV::kSmithing }, { "HeavyArmor", AV::kHeavyArmor }, { "LightArmor", AV::kLightArmor }, { "Pickpocket", AV::kPickpocket },
			{ "Lockpicking", AV::kLockpicking }, { "Sneak", AV::kSneak }, { "Alchemy", AV::kAlchemy }, { "Speech", AV::kSpeech },
			{ "Invisibility", AV::kInvisibility }, { "MovementNoiseMult", AV::kMovementNoiseMult },
			{ "Alteration", AV::kAlteration }, { "Conjuration", AV::kConjuration }, { "Destruction", AV::kDestruction },
			{ "Illusion", AV::kIllusion }, { "Restoration", AV::kRestoration }, { "Enchanting", AV::kEnchanting }
		};
		const auto it = values.find(a_name);
		return it == values.end() ? AV::kNone : it->second;
	}

	void Mod::DataLoaded()
	{
		_engine = std::make_unique<Engine>("Data/SKSE/Plugins/PathOfTamriel");
		for (const auto& p : _engine->GetProblems())
			logs::warn("{}: {}", p.where, p.message);
		// It is a light plugin, and Skyrim lists those apart from the others.
		if (auto* data = RE::TESDataHandler::GetSingleton(); !data->LookupLoadedLightModByName(Forms::kFile) && !data->LookupLoadedModByName(Forms::kFile)) {
			logs::error("PathOfTamriel.esp is not loaded");
			RE::DebugMessageBox("Path of Tamriel is switched off because PathOfTamriel.esp is not active. Turn it on in your mod manager and start again.");
			return;
		}

		auto& listener = _engine->GetListener();
		listener.log = [](const std::string& a_text) { logs::warn("{}", a_text); };
		listener.items = [this](const auto& a_changed, const auto& a_removed) { ItemsCrafted(a_changed, a_removed); };
		listener.loadouts = [this] { EquipLoadout(); };
		listener.settings = [this] {
			spdlog::set_level(_engine->GetSettings().Flag("debug.log") ? spdlog::level::debug : spdlog::level::info);
			RefreshSkills();
			ShowLoot();
		};
		listener.content = [this] {
			// Running skills point into the old content.
			Forget();
			BuildCatalogue();
			PrepareSpells();
			SyncSoon();
		};
		listener.trained = [](const std::string& a_skill) {
			// About what one iron dagger teaches.
			constexpr float kExperience = 25.0f;
			if (const auto value = ActorValueFrom(a_skill); value != RE::ActorValue::kNone)
				RE::PlayerCharacter::GetSingleton()->AddSkillExperience(value, kExperience * static_cast<float>(Self()._engine->GetSettings().Num("crafting.experience") / 100.0));
		};
		spdlog::set_level(_engine->GetSettings().Flag("debug.log") ? spdlog::level::debug : spdlog::level::info);

		BuildCatalogue();
		PrepareMaterials();
		PrepareSpells();
		CreateView();
		Hook();
		Listen();
		SelfTest::Begin(*this);
	}

	void Mod::Listen()
	{
		auto* events = RE::ScriptEventSourceHolder::GetSingleton();
		Sink<RE::TESContainerChangedEvent>::Add(events, [this](const auto& e) {
			if (e.oldContainer == 0x14 || e.newContainer == 0x14 || e.oldContainer == _targetId || e.newContainer == _targetId)
				Later([this, from = e.oldContainer, to = e.newContainer] { ItemMoved(from, to); });
		});
		Sink<RE::TESUniqueIDChangeEvent>::Add(events, [this](const auto& e) { Later([this, e] { UniqueIdChanged(e); }); });
		Sink<RE::TESEquipEvent>::Add(events, [this](const auto& e) {
			if (e.actor && e.actor->IsPlayerRef())
				Later([this, form = e.baseObject, on = e.equipped] {
					auto* object = on ? RE::TESForm::LookupByID(form) : nullptr;
					// Skyrim calls eating "equipping" too.
					if (const auto* meal = object ? object->template As<RE::AlchemyItem>() : nullptr; meal && meal->IsFood())
						Ate();
					else
						Equipped(object);
				});
		});
		Sink<RE::TESDeathEvent>::Add(events, [this](const auto& e) {
			if (e.actorDying)
				Later([this, dying = e.actorDying, killer = e.actorKiller, done = e.dead] { Died(dying->template As<RE::Actor>(), killer ? killer->template As<RE::Actor>() : nullptr, done); });
		});
		Sink<RE::TESHitEvent>::Add(events, [this](const auto& e) {
			if (!e.cause || !e.target || e.cause == e.target)
				return;
			if (e.cause->IsPlayerRef())
				Later([this, target = e.target, source = e.source, blow = ReadBlow(e)] { Hit(target->template As<RE::Actor>(), source, blow); });
			else if (e.target->IsPlayerRef())
				Later([this, by = e.cause, source = e.source, blow = ReadBlow(e)] { GotHit(by->template As<RE::Actor>(), source, blow); });
		});
		Sink<RE::TESMagicEffectApplyEvent>::Add(events, [this](const auto& e) {
			if (e.caster && e.target && !e.target->IsPlayerRef())
				Later([this, target = e.target, caster = e.caster, effect = e.magicEffect] {
					if (caster->IsPlayerRef() || _markers.contains(caster->GetFormID()))
						EffectLanded(target->template As<RE::Actor>(), effect);
				});
		});
		Sink<RE::TESResetEvent>::Add(events, [this](const auto& e) {
			if (e.object)
				Later([this, ref = e.object->GetFormID()] { Reset(ref); });
		});
		Sink<RE::TESFormDeleteEvent>::Add(events, [this](const auto& e) { Later([this, ref = e.formID] { Reset(ref); }); });
		Sink<SKSE::CrosshairRefEvent>::Add(SKSE::GetCrosshairRefEventSource(), [this](const auto& e) { Later([this, ref = e.crosshairRef] { LookedAt(ref.get()); }); });
		Sink<RE::MenuOpenCloseEvent>::Add(RE::UI::GetSingleton(), [this](const auto& e) { Later([this, menu = std::string(e.menuName), opening = e.opening] { MenuChanged(menu, opening); }); });
		Sink<RE::InputEvent*>::Add(RE::BSInputDeviceManager::GetSingleton(), [this](RE::InputEvent* const& a_first) {
			for (auto* event = a_first; event; event = event->next) {
				const auto* button = event->AsButtonEvent();
				if (!button || !button->HasIDCode())
					continue;
				auto code = button->GetIDCode();
				if (button->GetDevice() == RE::INPUT_DEVICE::kMouse)
					code += SKSE::InputMap::kMacro_MouseButtonOffset;
				else if (button->GetDevice() == RE::INPUT_DEVICE::kGamepad)
					code = SKSE::InputMap::GamepadMaskToKeycode(code);
				if (button->IsDown() || button->IsUp()) {
					const auto lock = Lock();
					Key(code, button->IsDown());
				}
			}
		});
	}

	void Mod::LoadCharacter()
	{
		auto*     player = RE::PlayerCharacter::GetSingleton();
		Character character;
		character.level = player->GetLevel();
		for (const char* skill : { "OneHanded", "TwoHanded", "Archery", "Block", "Smithing", "HeavyArmor", "LightArmor", "Pickpocket", "Lockpicking", "Sneak", "Alchemy", "Speech",
				 "Alteration", "Conjuration", "Destruction", "Illusion", "Restoration", "Enchanting" })
			character.skills[skill] = player->AsActorValueOwner()->GetBaseActorValue(ActorValueFrom(skill));
		_engine->SetCharacter(std::move(character));
	}

	void Mod::GameStarted()
	{
		if (!_engine || _ownSpells.empty())
			return;
		auto* player = RE::PlayerCharacter::GetSingleton();
		// The save remembers which of the two gear abilities was on, but not the numbers this session needs.
		if (const auto* second = OwnForm<RE::SpellItem>(Forms::kGearAbility + 1))
			_ability = player->HasSpell(const_cast<RE::SpellItem*>(second)) ? 1 : 0;
		_applied.clear();
		for (const auto& [value, amount, was] : _back.lent) {
			const float is = player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, value);
			logs::info("actor value {} had {:+.2f} from skills: {:.2f} when saved, {:.2f} now", static_cast<int>(value), amount, was, is);
			if (std::abs(is - was) < 0.01f)
				player->AsActorValueOwner()->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, value, -amount);
		}
		for (const auto& [id, base] : _back.litter)
			if (auto* ref = id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(id) : nullptr; ref && ref->GetBaseObject() && ref->GetBaseObject()->GetFormID() == base) {
				ref->Disable();
				ref->SetDelete(true);
			}
		for (const auto& [who, size] : _back.sizes)
			if (auto* actor = who ? RE::TESForm::LookupByID<RE::Actor>(who) : nullptr)
				actor->SetScale(size);
		_back = {};
		_ready = true;
		Sync();
		EquipLoadout();
		ShowSkills();
		MenuChanged({}, false);
	}

	void Mod::Tick(float a_seconds)
	{
		// Waiting here could hold up the whole frame, so this just catches up in the next one.
		const std::unique_lock lock(_lock, std::try_to_lock);
		if (!lock) {
			++_skipped;
			_missed.store(_missed.load() + a_seconds);
			return;
		}
		if (!_ready)
			return;
		_clock += a_seconds + _missed.exchange(0);
		// Work may start new timers, so take the due ones out first.
		std::vector<std::function<void()>> due;
		std::erase_if(_timers, [&](auto& a_timer) {
			if (a_timer.first > _clock)
				return false;
			due.push_back(std::move(a_timer.second));
			return true;
		});
		for (const auto& work : due)
			work();

		const float passed = static_cast<float>(_clock - std::exchange(_lastTick, _clock));
		_runner.Tick();
		Sense(passed);
		MoveDash(passed);
		MoveFlights(passed);
		WatchArrows();
		if (_clock >= _nextMoment) {
			_nextMoment = _clock + 0.25;
			Everyone("moment");
		}
		if (_clock >= _nextSecond) {
			_nextSecond = _clock + 1;
			Everyone("second");
		}
		for (const auto& slot : std::set(_held))
			Fire(slot, false);
		if (_stale && _clock >= _nextFresh)
			RefreshSkills();
		if (_clock >= _nextGauges) {
			_nextGauges = _clock + 0.1;
			ShowGauges();
		}
		TidyUp();
		if (_clock >= _nextLook) {
			_nextLook = _clock + 0.5;
			std::erase_if(_lastHit, [&](const auto& h) { return _clock - h.second.second > 15; });
			std::erase_if(_struck, [&](const auto& s) { return _clock - s.second.second > 2; });
			std::erase_if(_wounds, [&](const auto& w) { return w.second.taken <= 0 && _clock - w.second.next > 5; });
			if (const bool combat = RE::PlayerCharacter::GetSingleton()->IsInCombat(); combat != _combat) {
				_combat = combat;
				ShowSkills();
			}
		}
	}

	void Mod::Forget()
	{
		// Put everything back first, while what it belongs to still exists.
		TidyUp(true);
		if (auto* setting = RE::GameSettingCollection::GetSingleton()->GetSetting("fJumpFallHeightMin"); setting && _fallHeight != 0)
			setting->data.f = std::exchange(_fallHeight, 0.0f);
		_runner.Clear();
		_timers.clear();
		_slots.clear();
		_always.clear();
		_cooldowns.clear();
		_casts.clear();
		_castOf.clear();
		_struck.clear();
		_lastHit.clear();
		_armed = {};
		_arrows.clear();
		_markers.clear();
		_wounds.clear();
		_flights.clear();
		_dash.reset();
		_held.clear();
		_going.clear();
		_memory = {};
		_now = {};
		_offAsRight = false;
		_nextCast = _safeUntil = _softUntil = 0;
		if (_ready)
			Lend();
		else
			_lent.clear();
		_stale = true;
	}

	// ---- Saving ---------------------------------------------------------------------------------

	void Mod::Save(const SKSE::SerializationInterface* a_file) const
	{
		if (!_engine)
			return;
		Json links = Json::array(), placed = Json::array();
		for (const auto& [id, uid] : _links)
			links.push_back({ id.first, id.second, uid });
		for (const auto& [ref, uids] : _placed)
			placed.push_back({ ref, uids });
		// What skills gave for a while is taken back after loading, so nothing temporary can stay forever.
		Json  lent = Json::array(), litter = Json::array(), sizes = Json::array();
		auto* player = RE::PlayerCharacter::GetSingleton();
		for (const auto& [value, amount] : _lent)
			lent.push_back({ static_cast<int>(value), amount, player->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, value) });
		for (const auto& [until, handle] : _litter)
			if (const auto ref = handle.get(); ref && ref->GetBaseObject())
				litter.push_back({ ref->GetFormID(), ref->GetBaseObject()->GetFormID() });
		for (const auto& [who, size] : _sizes)
			sizes.push_back({ who, size.first });
		const auto text = Json{ { "engine", _engine->SaveGame() }, { "links", links }, { "placed", placed }, { "filled", _filled }, { "lent", lent }, { "litter", litter }, { "sizes", sizes } }.dump();
		if (!a_file->OpenRecord(kSaveRecord, kSaveVersion) || !a_file->WriteRecordData(text.data(), static_cast<std::uint32_t>(text.size())))
			logs::error("could not write to the save");
	}

	void Mod::Load(const SKSE::SerializationInterface* a_file)
	{
		if (!_engine)
			return;
		std::uint32_t type, version, length;
		while (a_file->GetNextRecordInfo(type, version, length)) {
			if (type != kSaveRecord)
				continue;
			std::string text(length, '\0');
			text.resize(a_file->ReadRecordData(text.data(), length));
			try {
				const auto save = Json::parse(text);
				_engine->LoadGame(save.at("engine"));
				// The load order may have changed since, so every ID from the save goes through SKSE.
				const auto now = [&](RE::FormID a_old) {
					RE::FormID id = 0;
					return a_file->ResolveFormID(a_old, id) ? id : 0;
				};
				for (const auto& link : save.at("links"))
					if (const auto owner = now(link.at(0).get<RE::FormID>()))
						_links[{ owner, link.at(1).get<std::uint16_t>() }] = link.at(2).get<Uid>();
				for (const auto& entry : save.at("placed"))
					if (const auto ref = now(entry.at(0).get<RE::FormID>()))
						_placed[ref] = entry.at(1).get<std::vector<Uid>>();
				for (const auto& old : save.at("filled"))
					if (const auto ref = now(old.get<RE::FormID>()))
						_filled.insert(ref);
				for (const auto& entry : save.value("lent", Json::array()))
					_back.lent.push_back({ static_cast<RE::ActorValue>(entry.at(0).get<int>()), entry.at(1).get<float>(), entry.at(2).get<float>() });
				for (const auto& entry : save.value("litter", Json::array()))
					_back.litter.emplace_back(now(entry.at(0).get<RE::FormID>()), now(entry.at(1).get<RE::FormID>()));
				for (const auto& entry : save.value("sizes", Json::array()))
					_back.sizes.emplace_back(now(entry.at(0).get<RE::FormID>()), entry.at(1).get<float>());
				logs::info("loaded {} items", _engine->GetState().items.size());
			} catch (const std::exception& e) {
				logs::error("the mod's part of this save could not be read: {}", e.what());
				RE::DebugMessageBox("Path of Tamriel could not read its part of this save. Load an earlier save, and please keep PathOfTamriel.log.");
			}
		}
	}

	void Mod::Revert()
	{
		_ready = false;
		if (_engine)
			Forget();
		_back = {};
		_links.clear();
		_placed.clear();
		_filled.clear();
		_carried.clear();
		_gear.clear();
		_totals.clear();
		_lootLines.clear();
		_lootShown = false;
		_nextLook = _swapUntil = _clock = _lastTick = _nextFresh = _nextMoment = _nextSecond = _nextGauges = 0;
		_blockChance = _evadeChance = 0;
		if (_engine)
			_engine->NewGame((static_cast<std::uint64_t>(std::random_device{}()) << 32) | std::random_device{}());
	}
}

SKSEPluginInfo(
	.Version = REL::Version{ POT_VERSION_MAJOR, POT_VERSION_MINOR, POT_VERSION_PATCH },
	.Name = "PathOfTamriel"sv,
	.Author = "Fatecraft"sv,
	.StructCompatibility = SKSE::StructCompatibility::Independent,
	.RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary)

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	logs::info("Path of Tamriel {}.{}.{} on Skyrim {}", POT_VERSION_MAJOR, POT_VERSION_MINOR, POT_VERSION_PATCH, REL::Module::get().version().string());

	auto* save = SKSE::GetSerializationInterface();
	save->SetUniqueID(pot::game::kSaveId);
	save->SetSaveCallback([](SKSE::SerializationInterface* a_file) {
		const auto lock = pot::game::Mod::Self().Lock();
		pot::game::Mod::Self().Save(a_file);
	});
	save->SetLoadCallback([](SKSE::SerializationInterface* a_file) {
		const auto lock = pot::game::Mod::Self().Lock();
		pot::game::Mod::Self().Load(a_file);
	});
	save->SetRevertCallback([](SKSE::SerializationInterface*) {
		const auto lock = pot::game::Mod::Self().Lock();
		pot::game::Mod::Self().Revert();
	});

	return SKSE::GetMessagingInterface()->RegisterListener([](SKSE::MessagingInterface::Message* a_message) {
		auto&      mod = pot::game::Mod::Self();
		const auto lock = mod.Lock();
		switch (a_message->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			mod.DataLoaded();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			if (a_message->data)  // the load worked
				mod.GameStarted();
			break;
		case SKSE::MessagingInterface::kNewGame:
			mod.GameStarted();
			break;
		default:
			break;
		}
	});
}
