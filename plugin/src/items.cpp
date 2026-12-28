#include "Mod.h"

namespace pot::game
{
	namespace
	{
		// Our number for an item travels with it as an owner rank, which plain items never have. It keeps two items from
		// stacking, moves with them between containers and is part of the save.
		constexpr std::int32_t kTag = 0x50000000, kTagMask = 0x70000000, kUidMask = 0x0FFFFFFF;

		std::uint64_t ReadTag(const RE::ExtraDataList* a_list)
		{
			const auto* rank = a_list->GetByType<RE::ExtraRank>();
			return rank && (rank->rank & kTagMask) == kTag ? static_cast<std::uint64_t>(rank->rank & kUidMask) : 0;
		}

		void WriteTag(RE::ExtraDataList* a_list, std::uint64_t a_uid)
		{
			const auto value = kTag | static_cast<std::int32_t>(a_uid & kUidMask);
			if (auto* rank = a_list->GetByType<RE::ExtraRank>())
				rank->rank = value;
			else
				a_list->Add(new RE::ExtraRank(value));
		}

		RE::BGSEquipSlot* HandSlot(bool a_left) { return RE::TESForm::LookupByID<RE::BGSEquipSlot>(a_left ? 0x13F43 : 0x13F42); }

		bool IsShield(const RE::TESBoundObject* a_object)
		{
			const auto* armour = a_object->As<RE::TESObjectARMO>();
			return armour && armour->IsShield();
		}
	}

	std::uint64_t Mod::Identify(RE::ExtraDataList* a_list, RE::TESBoundObject* a_object, const std::set<Uid>& a_seen)
	{
		if (!a_list)
			return 0;
		const auto& state = _engine->GetState();
		const auto  known = [&](Uid a_uid) { return state.items.contains(a_uid) || state.bundles.contains(a_uid); };
		if (const auto uid = ReadTag(a_list); known(uid))
			return uid;

		// The tag is gone. Try Skyrim's own ID, then the name, and put the tag back.
		Uid found = 0;
		if (const auto* id = a_list->GetByType<RE::ExtraUniqueID>())
			if (const auto it = _links.find({ id->baseID, id->uniqueID }); it != _links.end() && known(it->second) && !a_seen.contains(it->second))
				found = it->second;
		if (const auto* text = a_list->GetByType<RE::ExtraTextDisplayData>(); !found && text && text->IsPlayerSet()) {
			// Skyrim adds its own word for how well an item is tempered, such as "(Fine)".
			const auto name = std::string_view(text->displayName).substr(0, text->customNameLength);
			for (const auto& [uid, item] : state.items) {
				if (!a_seen.contains(uid) && FormOf(item) == a_object && DisplayName(item, _engine->GetContent()) == name) {
					found = uid;
					break;
				}
			}
		}
		if (found) {
			logs::info("item {} had lost its tag and was recognised again", found);
			WriteTag(a_list, found);
		}
		return found;
	}

	std::vector<Held> Mod::Scan()
	{
		std::vector<Held> out;
		std::set<Uid>     seen;
		auto*             changes = RE::PlayerCharacter::GetSingleton()->GetInventoryChanges();
		if (!changes || !changes->entryList)
			return out;
		for (auto* entry : *changes->entryList) {
			if (!entry || !entry->object)
				continue;
			auto*      object = entry->object;
			const auto id = object->GetFormID();
			const bool material = std::any_of(_materials.begin(), _materials.end(), [&](const auto& a_entry) { return a_entry.second == object; });
			if (!material && !_keys.contains(id) && !_plainOf.contains(id))
				continue;
			if (entry->IsQuestObject())
				continue;
			int loose = changes->GetCount(object, [](const RE::InventoryEntryData*) { return true; });
			if (entry->extraLists) {
				for (auto* list : *entry->extraLists) {
					if (!list)
						continue;
					Held held{ object, list, Identify(list, object, seen), std::max(1, list->GetCount()), list->HasType<RE::ExtraWorn>() || list->HasType<RE::ExtraWornLeft>(), list->HasType<RE::ExtraWornLeft>() };
					loose -= held.count;
					if (held.uid && !seen.insert(held.uid).second) {
						// The console can copy an item. The copy becomes an item of its own.
						if (const auto it = _engine->GetState().items.find(held.uid); it != _engine->GetState().items.end()) {
							held.uid = _engine->Register(Item(it->second));
							WriteTag(list, held.uid);
							seen.insert(held.uid);
						} else {
							held.uid = 0;
						}
					}
					out.push_back(held);
				}
			}
			if (loose > 0)
				out.push_back({ object, nullptr, 0, loose });
		}
		return out;
	}

	std::optional<Held> Mod::Find(Uid a_uid)
	{
		for (const auto& held : Scan())
			if (held.uid == a_uid)
				return held;
		return std::nullopt;
	}

	void Mod::Dress(RE::ExtraDataList* a_list, Uid a_uid) const
	{
		WriteTag(a_list, a_uid);
		const auto& state = _engine->GetState();
		std::string name;
		float       health = 1.0f;
		if (const auto it = state.items.find(a_uid); it != state.items.end()) {
			const auto& settings = _engine->GetSettings();
			name = DisplayName(it->second, _engine->GetContent());
			health += static_cast<float>((it->second.temper * settings.Num("temper.perStep") + Raised(it->second) * settings.Num("items.gapPower")) / 100.0);
		} else if (const auto bundle = state.bundles.find(a_uid); bundle != state.bundles.end()) {
			name = KeyName(bundle->second.key, _engine->GetContent());
			if (bundle->second.count > 1)
				name += std::format(" ({})", bundle->second.count);
		}
		if (auto* text = a_list->GetByType<RE::ExtraTextDisplayData>())
			text->SetName(name.c_str());
		else
			a_list->Add(new RE::ExtraTextDisplayData(name.c_str()));
		if (auto* extra = a_list->GetByType<RE::ExtraHealth>())
			extra->health = health;
		else if (health > 1.0f)
			a_list->Add(new RE::ExtraHealth(health));
	}

	void Mod::Give(RE::TESObjectREFR* a_to, Uid a_uid)
	{
		const auto&         state = _engine->GetState();
		RE::TESBoundObject* form = nullptr;
		if (const auto it = state.items.find(a_uid); it != state.items.end())
			form = FormOf(it->second);
		else if (const auto bundle = state.bundles.find(a_uid); bundle != state.bundles.end())
			form = FormOf(bundle->second);
		if (!form) {
			logs::error("item {} has no form in this game, so it is left out", a_uid);
			_engine->Forget(a_uid);
			return;
		}
		auto* list = new RE::ExtraDataList();
		Dress(list, a_uid);
		a_to->AddObjectToContainer(form, list, 1, nullptr);
		if (!a_to->IsPlayerRef())
			_placed[a_to->GetFormID()].push_back(a_uid);
	}

	void Mod::Give(RE::TESObjectREFR* a_to, const std::vector<Drop>& a_drops)
	{
		for (const auto& drop : a_drops) {
			if (drop.uid) {
				Give(a_to, drop.uid);
				continue;
			}
			const auto          key = ParseKey(drop.key);
			RE::TESBoundObject* form = nullptr;
			if (key.kind == "gold") {
				form = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
			} else {
				for (const auto& [id, grade] : _soulGems)
					if (grade == key.tier && !form)
						form = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
			}
			if (form)
				a_to->AddObjectToContainer(form, nullptr, static_cast<std::int32_t>(drop.count), nullptr);
		}
	}

	std::uint64_t Mod::Adopt(RE::TESBoundObject* a_object, int a_level)
	{
		const auto& settings = _engine->GetSettings();
		auto        id = a_object->GetFormID();
		auto        rarity = _uniques.contains(id) ? Rarity::Unique : Rarity::Normal;
		if (const auto plain = _plainOf.find(id); plain != _plainOf.end()) {
			if (!settings.Flag("world.convertGear"))
				return 0;
			id = plain->second;
			const double rare = settings.Num("loot.rareWeight"), all = rare + settings.Num("loot.magicWeight");
			rarity = all > 0 && _engine->GetState().lootRng.Chance(rare * 100.0 / all) ? Rarity::Rare : Rarity::Magic;
		}
		const auto  key = _keys.find(id);
		const auto* base = key == _keys.end() ? nullptr : _engine->GetCatalogue().Find(key->second);
		return base ? _engine->Adopt(*base, a_level, rarity) : 0;
	}

	/// Puts materials in the stash and gives a number to gear that has none. Returns whether anything moved.
	bool Mod::Tidy(bool a_collect)
	{
		auto*       player = RE::PlayerCharacter::GetSingleton();
		const auto& settings = _engine->GetSettings();
		const bool  collect = a_collect || settings.Flag("world.autoStash");
		bool        moved = false;
		const auto  remove = [&](const Held& a_held, int a_count) {
			player->RemoveItem(a_held.object, a_count, RE::ITEM_REMOVE_REASON::kRemove, a_held.list, nullptr);
			moved = true;
		};

		for (const auto& held : Scan()) {
			const bool gear = _keys.contains(held.object->GetFormID()) || _plainOf.contains(held.object->GetFormID());
			if (!gear) {
				if (!collect)
					continue;
				if (const auto bundle = _engine->Collect(held.uid)) {
					if (settings.Flag("hud.pickups"))
						Notify(std::format("+{} {}", bundle->count, KeyName(bundle->key, _engine->GetContent())));
				} else {
					logs::warn("{} of an unknown material were removed", held.count);
				}
				remove(held, held.count);
				return true;  // the other pointers may be stale now, so the caller starts over
			}
			// Worn enchanted gear is swapped once it comes off.
			if (held.uid || (held.worn && _plainOf.contains(held.object->GetFormID())))
				continue;
			const auto uid = Adopt(held.object, player->GetLevel());
			if (!uid)
				continue;
			if (held.list && held.count == 1 && FormOf(_engine->GetState().items.at(uid)) == held.object) {
				Dress(held.list, uid);
				continue;
			}
			remove(held, 1);
			Give(player, uid);
			return true;
		}
		return moved;
	}

	void Mod::Sync(bool a_collect)
	{
		if (!_ready || _syncing)
			return;
		_syncing = true;  // moving things around raises the same events again
		auto* player = RE::PlayerCharacter::GetSingleton();
		for (int guard = 0; guard < 2000 && Tidy(a_collect); ++guard) {}

		// Gold always stays in Skyrim's inventory. Soul gems do too, if the player wants that.
		std::map<int, int> gems;
		for (const auto& [id, grade] : _soulGems) {
			auto*     gem = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
			const int count = gem ? player->GetItemCount(gem) : 0;
			if (count <= 0)
				continue;
			gems[grade] += count;
			if (_engine->GetSettings().Flag("world.soulGems")) {
				player->RemoveItem(gem, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
				_engine->GetState().Add(MakeKey("soulgem", "", grade), count);
				if (_engine->GetSettings().Flag("hud.pickups"))
					Notify(std::format("+{} {}", count, KeyName(MakeKey("soulgem", "", grade), _engine->GetContent())));
			}
		}
		if (!_engine->GetSettings().Flag("world.soulGems"))
			for (int grade = 1; grade <= static_cast<int>(_engine->GetContent().soulGems.All().size()); ++grade)
				_engine->Mirror(MakeKey("soulgem", "", grade), gems[grade]);
		_engine->Mirror("gold", player->GetGoldAmount());

		std::set<Uid>    carried;
		std::vector<Uid> worn;
		Uid              main = 0, off = 0;
		auto*            changes = player->GetInventoryChanges();
		for (const auto& held : Scan()) {
			const auto it = _engine->GetState().items.find(held.uid);
			if (it == _engine->GetState().items.end())
				continue;
			carried.insert(held.uid);
			if (auto* id = held.list->GetByType<RE::ExtraUniqueID>()) {
				_links[{ id->baseID, id->uniqueID }] = held.uid;
			} else {
				const auto next = changes->GetNextUniqueID();
				held.list->Add(new RE::ExtraUniqueID(player->GetFormID(), next));
				_links[{ player->GetFormID(), next }] = held.uid;
			}
			if (!held.worn)
				continue;
			worn.push_back(held.uid);
			if (IsShield(held.object) || (held.left && held.object->Is(RE::FormType::Weapon)))
				off = held.uid;
			else if (held.object->Is(RE::FormType::Weapon))
				main = held.uid;
		}

		// Whatever left the inventory is remembered with the container it went into, so it is forgotten when that resets.
		if (_lastTo && _lastTo != 0x14)
			for (const auto uid : _carried)
				if (!carried.contains(uid) && _engine->GetState().items.contains(uid))
					_placed[_lastTo].push_back(uid);
		_carried = carried;
		LoadCharacter();
		_engine->SetCarried(std::move(carried));

		// Weapons changed in Skyrim's own menus go into the current loadout.
		if (_clock >= _swapUntil) {
			auto        loadouts = _engine->GetLoadouts();
			const int   active = _engine->GetState().active;
			const auto& loadout = _engine->GetState().loadouts[static_cast<std::size_t>(active)];
			// A hand that holds something the mod doesn't know, like a torch, changes nothing.
			if (main != loadout.main && (main || !player->GetEquippedObject(false)))
				loadouts.SetWeapon(active, "main", main);
			if (off != loadout.off && (off || !player->GetEquippedObject(true)))
				loadouts.SetWeapon(active, "off", off);
		}
		Wear(worn);
		RefreshSkills();
		_syncing = false;
	}

	void Mod::SyncSoon()
	{
		if (_syncQueued)
			return;
		_syncQueued = true;
		Later([this] {
			_syncQueued = false;
			Sync();
			ShowLoot();
		});
	}

	void Mod::ItemMoved(RE::FormID a_from, RE::FormID a_to)
	{
		if (!_ready || _syncing)
			return;
		if (a_from == 0x14)
			_lastTo = a_to;
		SyncSoon();
	}

	void Mod::UniqueIdChanged(const RE::TESUniqueIDChangeEvent& a_event)
	{
		const auto it = _links.find({ a_event.oldBaseID, a_event.oldUniqueID });
		if (it == _links.end())
			return;
		const auto uid = it->second;
		_links.erase(it);
		if (a_event.newBaseID)
			_links[{ a_event.newBaseID, a_event.newUniqueID }] = uid;
	}

	bool Mod::Usable(Uid a_uid) const
	{
		const auto& items = _engine->GetState().items;
		const auto  it = items.find(a_uid);
		return it == items.end() || !_engine->GetSettings().Flag("items.enforceRequirement") || _engine->ItemView(it->second)["usable"].get<bool>();
	}

	void Mod::Equipped(RE::TESForm* a_form)
	{
		if (!_ready)
			return;
		if (a_form && _keys.contains(a_form->GetFormID())) {
			for (const auto& held : Scan()) {
				if (held.object != a_form || !held.worn || Usable(held.uid))
					continue;
				const auto view = _engine->ItemView(_engine->GetState().items.at(held.uid));
				Notify(Format(_engine->GetContent().String("hud.needs"), { view["name"].get<std::string>(), view["useSkill"].get<std::string>(), FormatNumber(view["requirement"].get<double>()) }), "#d98a7a");
				RE::ActorEquipManager::GetSingleton()->UnequipObject(RE::PlayerCharacter::GetSingleton(), held.object, held.list, 1, held.object->Is(RE::FormType::Weapon) ? HandSlot(held.left) : nullptr);
				break;
			}
		}
		SyncSoon();
	}

	void Mod::Reset(RE::FormID a_ref)
	{
		if (!_engine)
			return;
		_filled.erase(a_ref);
		const auto it = _placed.find(a_ref);
		if (it == _placed.end())
			return;
		for (const auto uid : it->second)
			if (!_carried.contains(uid))
				_engine->Forget(uid);
		_placed.erase(it);
	}

	void Mod::ItemsCrafted(const std::vector<Uid>& a_changed, const std::vector<Uid>& a_removed)
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* equip = RE::ActorEquipManager::GetSingleton();
		_syncing = true;
		for (const auto uid : a_removed) {
			// The engine has already forgotten it, so look for the tag itself.
			for (const auto& held : Scan()) {
				if (held.list && ReadTag(held.list) == uid) {
					player->RemoveItem(held.object, 1, RE::ITEM_REMOVE_REASON::kRemove, held.list, nullptr);
					break;
				}
			}
		}
		for (const auto uid : a_changed) {
			const auto item = _engine->GetState().items.find(uid);
			if (item == _engine->GetState().items.end())
				continue;
			const auto held = Find(uid);
			if (!held) {
				Give(player, uid);
				continue;
			}
			const auto* slot = held->object->Is(RE::FormType::Weapon) ? HandSlot(held->left) : nullptr;
			if (FormOf(item->second) == held->object) {
				Dress(held->list, uid);
				if (held->worn && held->object->Is(RE::FormType::Armor)) {
					// Armour is only counted when it is put on.
					equip->UnequipObject(player, held->object, held->list, 1, slot, false, true, false, true);
					equip->EquipObject(player, held->object, held->list, 1, slot, false, true, false, true);
				}
				continue;
			}
			// Reforged: the same item in a new body.
			player->RemoveItem(held->object, 1, RE::ITEM_REMOVE_REASON::kRemove, held->list, nullptr);
			Give(player, uid);
			if (held->worn)
				if (const auto fresh = Find(uid))
					equip->EquipObject(player, fresh->object, fresh->list, 1, slot, false, false, false, true);
		}
		_syncing = false;
		SettleMirrored();
		Sync();
	}

	void Mod::SettleMirrored()
	{
		auto*      player = RE::PlayerCharacter::GetSingleton();
		const auto settle = [&](const std::string& a_key, const std::vector<RE::FormID>& a_forms) {
			auto surplus = -_engine->GetState().Count(a_key);
			for (const auto id : a_forms)
				if (auto* form = RE::TESForm::LookupByID<RE::TESBoundObject>(id))
					surplus += player->GetItemCount(form);
			for (const auto id : a_forms) {
				auto* form = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
				if (!form || surplus == 0)
					continue;
				if (surplus < 0) {
					player->AddObjectToContainer(form, nullptr, static_cast<std::int32_t>(-surplus), nullptr);
					surplus = 0;
				} else if (const auto take = std::min<long long>(surplus, player->GetItemCount(form)); take > 0) {
					player->RemoveItem(form, static_cast<std::int32_t>(take), RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
					surplus -= take;
				}
			}
		};
		_syncing = true;
		settle("gold", { 0xF });
		if (!_engine->GetSettings().Flag("world.soulGems")) {
			std::map<int, std::vector<RE::FormID>> byGrade;
			for (const auto& [id, grade] : _soulGems)
				byGrade[grade].push_back(id);
			for (const auto& [grade, forms] : byGrade)
				settle(MakeKey("soulgem", "", grade), forms);
		}
		_syncing = false;
	}

	void Mod::EquipLoadout()
	{
		if (!_ready)
			return;
		const auto& state = _engine->GetState();
		const auto  loadout = state.loadouts[static_cast<std::size_t>(state.active)];
		auto*       player = RE::PlayerCharacter::GetSingleton();
		auto*       equip = RE::ActorEquipManager::GetSingleton();
		// Equipping takes a moment. Until then, what is worn doesn't say anything about the loadout.
		_swapUntil = _clock + 1.0f;
		for (const bool left : { false, true }) {
			const auto uid = left ? loadout.off : loadout.main;
			const auto held = Find(uid);
			if (!uid || !held) {
				// A loadout that never had a weapon takes over what is in the hand.
				if (!left && (uid || !loadout.bare))
					continue;
				// An empty hand still has to let go of the last loadout's item.
				for (const auto& other : Scan())
					if (other.uid && other.worn && (IsShield(other.object) ? left : other.object->Is(RE::FormType::Weapon) && other.left == left))
						equip->UnequipObject(player, other.object, other.list, 1, IsShield(other.object) ? nullptr : HandSlot(left));
				continue;
			}
			if (!(held->worn && held->left == (left && !IsShield(held->object))) && Usable(uid))
				equip->EquipObject(player, held->object, held->list, 1, IsShield(held->object) ? nullptr : HandSlot(left));
		}
		After(1.1f, [this] { Sync(); });
		RefreshSkills();
	}

	void Mod::Wear(const std::vector<Uid>& a_worn)
	{
		_gear = _engine->Totals(a_worn);
		const auto total = [&](const char* a_stat) {
			const auto it = _gear.find(a_stat);
			return it == _gear.end() ? 0.0f : static_cast<float>(it->second);
		};

		std::vector<double> values;
		for (const auto& stat : _engine->GetContent().stats.All())
			if (stat.apply == "actorValue" && values.size() < Forms::kStatEffects)
				values.push_back(total(stat.id.c_str()) * stat.scale);
		values.resize(Forms::kStatEffects);
		if (values == _applied)
			return;

		// The new ability goes on before the old one comes off, so losing a health bonus for an instant can't kill.
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* old = OwnForm<RE::SpellItem>(Forms::kGearAbility + static_cast<RE::FormID>(_ability));
		auto* next = OwnForm<RE::SpellItem>(Forms::kGearAbility + static_cast<RE::FormID>(1 - _ability));
		if (!old || !next)
			return;
		if (player->HasSpell(next))  // the last change is still settling
			player->RemoveSpell(next);
		for (std::uint32_t i = 0; i < next->effects.size() && i < values.size(); ++i)
			next->effects[i]->effectItem.magnitude = static_cast<float>(values[i]);
		player->AddSpell(next);
		_ability = 1 - _ability;
		_applied = std::move(values);
		After(0.5f, [this, old, now = _ability] {
			if (_ability == now)
				RE::PlayerCharacter::GetSingleton()->RemoveSpell(old);
		});
	}
}
