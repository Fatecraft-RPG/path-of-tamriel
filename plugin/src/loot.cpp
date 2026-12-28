#include "Mod.h"

namespace pot::game
{
	namespace
	{
		bool HasLocationType(const RE::TESObjectREFR* a_ref, const Json& a_types)
		{
			const auto* extra = a_ref->extraList.GetByType<RE::ExtraLocationRefType>();
			if (!extra || !extra->locRefType)
				return false;
			const std::string_view type = extra->locRefType->GetFormEditorID();
			return std::any_of(a_types.begin(), a_types.end(), [&](const Json& a_type) { return a_type.is_string() && a_type.get_ref<const std::string&>() == type; });
		}

		bool ModelHas(const RE::TESObjectCONT* a_container, const Json& a_words)
		{
			std::string path = a_container->GetModel() ? a_container->GetModel() : "";
			std::transform(path.begin(), path.end(), path.begin(), [](unsigned char a_ch) { return static_cast<char>(std::tolower(a_ch)); });
			return std::any_of(a_words.begin(), a_words.end(), [&](const Json& a_word) { return path.contains(a_word.get<std::string>()); });
		}

		const char* KindOf(const RE::TESBoundObject* a_object)
		{
			switch (a_object->GetFormType()) {
			case RE::FormType::Weapon:
				return "weapon";
			case RE::FormType::Armor:
				return "armour";
			case RE::FormType::Ammo:
				return "ammo";
			case RE::FormType::Book:
				return "book";
			case RE::FormType::Ingredient:
				return "ingredient";
			case RE::FormType::KeyMaster:
				return "key";
			case RE::FormType::Scroll:
				return "scroll";
			case RE::FormType::SoulGem:
				return "soulgem";
			case RE::FormType::AlchemyItem:
				return a_object->As<RE::AlchemyItem>()->IsFood() ? "food" : "potion";
			default:
				return "misc";
			}
		}
	}

	int Mod::AreaLevel(RE::TESObjectREFR* a_ref) const
	{
		const auto& settings = _engine->GetSettings();
		const int   player = RE::PlayerCharacter::GetSingleton()->GetLevel();
		int         level = player;
		if (settings.Text("world.areaLevel") == "zone")
			if (const auto* zone = a_ref->GetEncounterZone(); zone && zone->gameData.zoneLevel > 0)
				level = zone->gameData.zoneLevel;
		return std::clamp(level + settings.Int("world.areaLevelBonus"), 1, 100);
	}

	bool Mod::CanHoldLoot(RE::TESObjectREFR* a_ref) const
	{
		const auto* container = a_ref->GetBaseObject()->As<RE::TESObjectCONT>();
		if (!container || _merchantChests.contains(a_ref->GetFormID()) || ModelHas(container, _engine->GetContent().classification.value("skipModels", Json::array())))
			return false;
		const auto* location = a_ref->GetCurrentLocation();
		if (location && location->HasKeywordString("LocTypePlayerHouse"))
			return false;
		const auto* owner = a_ref->GetOwner();
		const auto* player = RE::PlayerCharacter::GetSingleton();
		return !owner || (owner != player && owner != player->GetActorBase() && owner->GetFormID() != 0xDB1);  // 0xDB1 is the player's own faction
	}

	void Mod::Fill(RE::TESObjectREFR* a_ref)
	{
		const auto id = a_ref->GetFormID();
		if (!_ready || !_engine->GetSettings().Flag("world.containers") || _filled.contains(id) || !CanHoldLoot(a_ref))
			return;
		_filled.insert(id);
		const auto& rules = _engine->GetContent().classification;
		const auto* container = a_ref->GetBaseObject()->As<RE::TESObjectCONT>();
		const char* source = HasLocationType(a_ref, rules.value("bossChestRefTypes", Json::array())) ? "boss-chest" : ModelHas(container, rules.value("chestModels", Json::array())) ? "chest" : "container";
		const int   level = AreaLevel(a_ref);
		Convert(a_ref, false);
		const auto drops = _engine->RollLoot(source, level, _totals.contains("lootRarity") ? _totals.at("lootRarity") : 0);
		logs::debug("{:08X} ({}, area level {}) got {} drops", id, source, level, drops.size());
		Give(a_ref, drops);
	}

	void Mod::Convert(RE::TESObjectREFR* a_ref, bool a_body)
	{
		const auto& settings = _engine->GetSettings();
		const bool  tidy = a_body && settings.Flag("world.removePlain");
		if (!settings.Flag("world.convertGear") && !tidy)
			return;
		const int level = AreaLevel(a_ref);
		for (const auto& [object, stack] : a_ref->GetInventory([&](RE::TESBoundObject& a_object) { return _plainOf.contains(a_object.GetFormID()) || (tidy && _keys.contains(a_object.GetFormID())); })) {
			const auto& [count, entry] = stack;
			if (count <= 0 || entry->IsQuestObject())
				continue;
			const bool enchanted = _plainOf.contains(object->GetFormID());
			// Armour on a body stays on it, so the body keeps its look. It is rerolled when it is picked up.
			if (enchanted && a_body && entry->IsWorn() && object->Is(RE::FormType::Armor))
				continue;
			if (!enchanted && (_uniques.contains(object->GetFormID()) || object->Is(RE::FormType::Armor)))
				continue;
			for (int i = 0; i < count; ++i) {
				const auto uid = enchanted ? Adopt(object, level) : 0;
				if (enchanted && !uid)
					break;
				a_ref->RemoveItem(object, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
				if (uid)
					Give(a_ref, uid);
			}
		}
	}

	void Mod::Died(RE::Actor* a_actor, RE::Actor* a_killer, bool a_done)
	{
		if (!_ready || !a_actor || a_actor->IsPlayerRef())
			return;
		auto* player = RE::PlayerCharacter::GetSingleton();
		logs::debug("{:08X} {} by {:08X}", a_actor->GetFormID(), a_done ? "is dead" : "was killed", a_killer ? a_killer->GetFormID() : 0);
		// Skyrim reports the killing blow first, and the death once the body is done falling.
		if (!a_done) {
			// What burns or falls to death long after a skill still counts as its kill.
			const auto last = _lastHit.find(a_actor->GetFormID());
			if (a_killer != player && (a_killer || last == _lastHit.end() || _clock - last->second.second > 8))
				return;
			if (const auto it = _totals.find("healthOnKill"); it != _totals.end() && it->second > 0)
				player->AsActorValueOwner()->RestoreActorValue(RE::ActorValue::kHealth, static_cast<float>(it->second));
			Killed(a_actor);
			return;
		}

		if (!_engine->GetSettings().Flag("world.enemies") || a_actor->IsPlayerTeammate() || a_actor->IsCommandedActor() || a_actor->IsSummoned() || a_actor->IsChild() || !_filled.insert(a_actor->GetFormID()).second)
			return;
		const auto& rules = _engine->GetContent().classification;
		std::string source = "enemy";
		for (const auto& rule : rules.value("enemies", Json::array())) {
			const auto keyword = Get<std::string>(rule, "keyword", "");
			if (a_actor->HasKeywordString(keyword) || (a_actor->GetRace() && a_actor->GetRace()->HasKeywordString(keyword))) {
				source = Get<std::string>(rule, "source", source);
				break;
			}
		}
		if (source != "dragon" && HasLocationType(a_actor, rules.value("bossRefTypes", Json::array())))
			source = "leader";
		Convert(a_actor, true);
		Give(a_actor, _engine->RollLoot(source, AreaLevel(a_actor), _totals.contains("lootRarity") ? _totals.at("lootRarity") : 0));
		if (_targetId == a_actor->GetFormID())
			ShowLoot();
	}

	void Mod::LookedAt(RE::TESObjectREFR* a_ref)
	{
		_target = a_ref ? a_ref->GetHandle() : RE::ObjectRefHandle();
		_targetId = a_ref ? a_ref->GetFormID() : 0;
		if (!_ready)
			return;
		if (a_ref && a_ref->GetBaseObject() && a_ref->GetBaseObject()->Is(RE::FormType::Container))
			Fill(a_ref);
		ShowLoot(true);
	}

	void Mod::ShowLoot(bool a_fresh)
	{
		const auto  ref = _target.get();
		const auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
		const auto& settings = _engine->GetSettings();
		_lootLines.clear();
		const bool  open = ref && _ready && settings.Flag("hud.loot") && (actor ? actor->IsDead() : ref->GetBaseObject() && ref->GetBaseObject()->Is(RE::FormType::Container)) && !ref->IsLocked();
		if (!open) {
			if (_lootShown)
				Send({ { "type", "loot" }, { "lines", Json::array() } });
			_lootShown = false;
			return;
		}

		std::vector<LootLine> lines;
		std::vector<LootTake> takes;
		const auto            add = [&](LootLine a_line, RE::TESBoundObject* a_object) {
			a_line.ref = std::to_string(lines.size());
			takes.push_back({ a_object, a_line.uid, static_cast<int>(a_line.count) });
			lines.push_back(std::move(a_line));
		};
		for (const auto& [object, stack] : ref->GetInventory()) {
			auto count = stack.first;
			if (count <= 0 || !object->GetPlayable() || !object->GetName() || !*object->GetName())
				continue;
			if (stack.second->extraLists) {
				for (auto* list : *stack.second->extraLists) {
					const auto uid = list ? Identify(list, object, {}) : 0;
					if (!uid)
						continue;
					LootLine line;
					line.uid = uid;
					line.name = stack.second->GetDisplayName();
					add(std::move(line), object);
					--count;
				}
			}
			if (count <= 0)
				continue;
			LootLine line;
			line.kind = KindOf(object);
			line.name = object->GetName();
			line.count = count;
			line.value = object->GetGoldValue();
			if (object->GetFormID() == 0xF)
				line.key = "gold";
			else if (const auto gem = _soulGems.find(object->GetFormID()); gem != _soulGems.end())
				line.key = MakeKey("soulgem", "", gem->second);
			add(std::move(line), object);
		}

		auto  view = _engine->LootView(lines);
		auto& shown = view["lines"];
		for (const auto& line : shown)
			_lootLines.push_back(takes[static_cast<std::size_t>(std::stoi(line["ref"].get<std::string>()))]);
		_lootShown = !_lootLines.empty();
		if (a_fresh) {
			const auto sounds = _engine->GetContent().classification.value("sounds", Json::object());
			for (const auto& line : shown) {
				if (const auto sound = Get<std::string>(sounds, line["sound"].get<std::string>().c_str(), ""); !sound.empty()) {
					RE::PlaySound(sound.c_str());
					break;
				}
			}
		}
		const auto rows = static_cast<std::size_t>(settings.Int("hud.lootRows"));
		const auto more = shown.size() > rows ? shown.size() - rows : 0;
		if (more)
			shown.erase(shown.begin() + static_cast<std::ptrdiff_t>(rows), shown.end());
		view["type"] = "loot";
		view["title"] = ref->GetDisplayFullName() ? ref->GetDisplayFullName() : "";
		view["more"] = more;
		view["owned"] = ref->IsCrimeToActivate();
		Send(view);
	}

	void Mod::TakeAll()
	{
		const auto ref = _target.get();
		if (!ref || !_lootShown)
			return;
		if (ref->IsCrimeToActivate()) {
			Notify(_engine->GetContent().String("hud.not-yours"), "#d98a7a");
			return;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		for (const auto& take : std::exchange(_lootLines, {})) {
			RE::ExtraDataList* list = nullptr;
			if (take.uid) {
				if (auto* changes = ref->GetInventoryChanges(); changes && changes->entryList)
					for (auto* entry : *changes->entryList)
						if (entry && entry->object == take.object && entry->extraLists)
							for (auto* each : *entry->extraLists)
								if (each && Identify(each, take.object, {}) == take.uid)
									list = each;
				if (!list)
					continue;
			}
			ref->RemoveItem(take.object, take.count, RE::ITEM_REMOVE_REASON::kRemove, list, player);
		}
		RE::PlaySound("ITMGenericUpSD");
		SyncSoon();
	}
}
