#include "Mod.h"

#include <charconv>

namespace pot::game
{
	namespace
	{
		std::string KeyOf(const RE::TESForm* a_form)
		{
			const auto* file = a_form->GetFile(0);
			return file ? std::format("{}|0x{:06X}", file->GetFilename(), a_form->GetLocalFormID()) : std::string();
		}

		/// The best value among the keywords this item has.
		std::optional<int> MaterialTier(const RE::BGSKeywordForm& a_form, const Json& a_materials, std::string& a_name)
		{
			std::optional<int> tier;
			for (const auto& [keyword, value] : a_materials.items()) {
				if (value.is_number_integer() && (!tier || value.get<int>() < *tier) && a_form.HasKeywordString(keyword)) {
					tier = value.get<int>();
					a_name = keyword;
				}
			}
			return tier;
		}

		bool HasAny(const RE::BGSKeywordForm& a_form, const Json& a_keywords)
		{
			return std::any_of(a_keywords.begin(), a_keywords.end(), [&](const Json& a_keyword) { return a_form.HasKeywordString(a_keyword.get<std::string>()); });
		}

		std::string WeaponClass(const RE::TESObjectWEAP& a_weapon, const Json& a_rules)
		{
			if (a_weapon.IsCrossbow())
				return Get<std::string>(a_rules, "crossbow", "");
			const auto weapons = a_rules.value("weapons", Json::object());
			for (const auto& [keyword, cls] : weapons.items())
				if (a_weapon.HasKeywordString(keyword))
					return cls.get<std::string>();
			return {};
		}

		std::string ArmourClass(const RE::TESObjectARMO& a_armour, const Json& a_rules)
		{
			const auto table = a_rules.value("armour", Json::object());
			for (const auto& [keyword, slot] : std::initializer_list<std::pair<const char*, const char*>>{ { "ClothingCirclet", "circlet" }, { "ClothingRing", "ring" }, { "ClothingNecklace", "amulet" } })
				if (a_armour.HasKeywordString(keyword))
					return a_armour.HasKeywordString("VendorItemJewelry") ? Get<std::string>(table, slot, "") : "";
			const char* weight = a_armour.IsHeavyArmor() ? "heavy" : a_armour.IsLightArmor() ? "light" : "cloth";
			for (const auto& [keyword, slot] : std::initializer_list<std::pair<const char*, const char*>>{ { "ArmorShield", "shield" }, { "ArmorHelmet", "head" }, { "ClothingHead", "head" },
					 { "ArmorCuirass", "body" }, { "ClothingBody", "body" }, { "ArmorGauntlets", "hands" }, { "ClothingHands", "hands" }, { "ArmorBoots", "feet" }, { "ClothingFeet", "feet" } })
				if (a_armour.HasKeywordString(keyword))
					return Get<std::string>(table.value(slot, Json::object()), weight, "");
			return {};
		}

		/// What an enchanted version is made from, if it is only a version of something plain.
		template <class T>
		T* PlainForm(T* a_form)
		{
			const auto parent = [](T* a_item) -> T* {
				if constexpr (std::is_same_v<T, RE::TESObjectWEAP>)
					return a_item->templateWeapon;
				else
					return a_item->templateArmor;
			};
			for (int depth = 0; a_form && a_form->formEnchanting && depth < 8; ++depth)
				a_form = parent(a_form);
			return a_form;
		}
	}

	RE::TESForm* Mod::FindForm(std::string_view a_reference)
	{
		const auto bar = a_reference.find('|');
		if (bar == std::string_view::npos)
			return nullptr;
		auto digits = a_reference.substr(bar + 1);
		if (digits.starts_with("0x") || digits.starts_with("0X"))
			digits.remove_prefix(2);
		RE::FormID id = 0;
		const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), id, 16);
		return error == std::errc() ? RE::TESDataHandler::GetSingleton()->LookupForm(id, a_reference.substr(0, bar)) : nullptr;
	}

	void Mod::BuildCatalogue()
	{
		_forms.clear();
		_keys.clear();
		_plainOf.clear();
		_uniques.clear();

		const auto& content = _engine->GetContent();
		const auto& rules = content.classification;
		const auto  files = rules.value("files", std::vector<std::string>{});
		const auto  list = [&](const char* a_key) { return rules.value(a_key, Json::array()); };
		const auto  keepEnchanted = rules.value("keepEnchanted", std::vector<std::string>{});
		const auto  skipForms = rules.value("skipForms", std::vector<std::string>{});
		const auto  neverDrop = rules.value("neverDrop", std::vector<std::string>{});
		const auto  listed = rules.value("forms", Json::object());

		struct Found
		{
			Base                base;
			RE::TESBoundObject* form;
			std::size_t         file;
			std::string         group;  // only the first of each group drops; the rest are only recognised
		};
		std::vector<Found> found;

		const auto look = [&](auto* a_form) {
			using T = std::remove_pointer_t<decltype(a_form)>;
			constexpr bool weapon = std::is_same_v<T, RE::TESObjectWEAP>;
			if (!a_form || !a_form->GetPlayable() || a_form->IsDeleted() || !a_form->GetName() || !*a_form->GetName() || HasAny(*a_form, list("skipKeywords")))
				return;
			std::string cls;
			if constexpr (weapon) {
				if (a_form->IsBound())
					return;
				cls = WeaponClass(*a_form, rules);
			} else {
				cls = ArmourClass(*a_form, rules);
			}
			const auto* itemClass = content.classes.Find(cls);
			const auto  key = KeyOf(a_form);
			if (!itemClass || key.empty() || Contains(skipForms, key))
				return;

			const bool unique = HasAny(*a_form, list("uniqueKeywords"));
			if (a_form->formEnchanting && !unique && !Contains(keepEnchanted, cls)) {
				if (auto* plain = PlainForm(a_form); plain && plain != a_form)
					_plainOf[a_form->GetFormID()] = plain->GetFormID();
				return;
			}

			Found entry;
			entry.form = a_form;
			auto& base = entry.base;
			base.key = key;
			base.name = a_form->GetName();
			base.cls = base.family = cls;
			base.stats = { { "weight", std::round(a_form->weight * 10) / 10 }, { "value", a_form->value } };
			std::string material;
			bool        drops = !unique;
			if constexpr (weapon) {
				base.stats["damage"] = a_form->GetAttackDamage();
				base.stats["speed"] = std::round(a_form->weaponData.speed * 100) / 100;
			} else {
				base.stats["armour"] = std::round(a_form->armorRating / 10.0) / 10;
			}
			if (!itemClass->anyTier) {
				// Going by the weight itself: Skyrim's heavy shields lack the ArmorHeavy keyword.
				const char* table = "weaponMaterials";
				if constexpr (!weapon)
					table = a_form->IsHeavyArmor() ? "heavyMaterials" : "lightMaterials";
				const auto materials = rules.value(table, Json::object());
				auto       tier = MaterialTier(*a_form, materials, material);
				if (!tier) {
					tier = MaterialTier(*a_form, rules.value("foundMaterials", Json::object()), material);
					drops = false;
				}
				if (!tier && !unique)
					return;
				base.tier = tier.value_or(-1);
			} else {
				material = key;  // every ring, robe and staff is its own thing
			}
			if (const auto it = listed.find(cls); it != listed.end())
				drops = drops && std::find(it->begin(), it->end(), Json(key)) != it->end();
			const auto file = std::find(files.begin(), files.end(), key.substr(0, key.find('|')));
			drops = drops && file != files.end() && !Contains(neverDrop, key);
			entry.file = static_cast<std::size_t>(file - files.begin());
			entry.group = drops ? cls + "/" + std::to_string(base.tier) + "/" + material : std::string();
			if (unique)
				_uniques.insert(a_form->GetFormID());
			found.push_back(std::move(entry));
		};

		auto* data = RE::TESDataHandler::GetSingleton();
		for (auto* weapon : data->GetFormArray<RE::TESObjectWEAP>())
			look(weapon);
		for (auto* armour : data->GetFormArray<RE::TESObjectARMO>())
			look(armour);

		std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
			return std::pair(a.file, a.form->GetFormID()) < std::pair(b.file, b.form->GetFormID());
		});
		std::set<std::string> groups;
		std::vector<Base>     bases;
		std::size_t           dropping = 0;
		for (auto& entry : found) {
			const bool drops = !entry.group.empty() && groups.insert(entry.group).second;
			entry.base.dropWeight = drops ? 100 : 0;
			dropping += drops;
			_forms[entry.base.key] = entry.form;
			_keys[entry.form->GetFormID()] = entry.base.key;
			bases.push_back(std::move(entry.base));
		}
		if (_engine->GetSettings().Flag("items.fillTierGaps"))
			FillTierGaps(bases, content);
		logs::info("{} kinds of gear can drop, {} more are recognised, {} enchanted versions can be rerolled", dropping, found.size() - dropping, _plainOf.size());
		_engine->SetCatalogue(std::move(bases));

		_soulGems.clear();
		for (const auto& [grade, gems] : rules.value("soulGems", Json::object()).items())
			for (const auto& gem : gems)
				if (const auto* form = FindForm(gem.get<std::string>()))
					_soulGems[form->GetFormID()] = std::atoi(grade.c_str());

		_merchantChests.clear();
		for (const auto* faction : data->GetFormArray<RE::TESFaction>())
			if (faction && faction->vendorData.merchantContainer)
				_merchantChests.insert(faction->vendorData.merchantContainer->GetFormID());
	}

	void Mod::PrepareMaterials()
	{
		const auto models = _engine->GetContent().classification.value("models", Json::object());
		for (std::size_t i = 0; i < Forms::kMaterialKinds.size(); ++i) {
			const std::string kind(Forms::kMaterialKinds[i]);
			auto*             misc = OwnForm<RE::TESObjectMISC>(Forms::kMaterial + static_cast<RE::FormID>(i));
			if (!misc) {
				logs::error("PathOfTamriel.esp has no item for '{}'", kind);
				continue;
			}
			_materials[kind] = misc;
			auto* source = FindForm(Get<std::string>(models, kind.c_str(), ""));
			if (!source)
				source = RE::TESForm::LookupByID(0xF);  // gold
			if (const auto* model = skyrim_cast<RE::TESModel*>(source); model && model->GetModel())
				misc->SetModel(model->GetModel());
		}
	}

	void Mod::PrepareSpells()
	{
		// Each skill gets one of our own blank spells and becomes a copy of the spell it is based on. Enemies who cast the
		// original stay as they are, and any spell from any mod can be a skill without making a new plugin file.
		_spells.clear();
		_skillOf.clear();
		int next = 0;
		for (const auto& skill : _engine->GetContent().skills.All()) {
			if (!skill.enabled || skill.form.empty())
				continue;
			const auto* form = FindForm(skill.form);
			auto*       source = form ? const_cast<RE::TESForm*>(form)->As<RE::SpellItem>() : nullptr;
			if (!source) {
				logs::error("skill '{}' needs the spell {}, which is not in this game", skill.id, skill.form);
				continue;
			}
			if (next >= Forms::kSkillSpells) {
				logs::error("only {} skills can be used at once; '{}' and later ones are left out", Forms::kSkillSpells, skill.id);
				break;
			}
			auto* spell = OwnForm<RE::SpellItem>(Forms::kSkillSpell + static_cast<RE::FormID>(next++));
			if (!spell)
				break;
			spell->data = source->data;
			spell->data.costOverride = 0;
			spell->data.flags.set(RE::SpellItem::SpellFlag::kCostOverride);
			spell->fullName = skill.name;
			spell->avEffectSetting = source->avEffectSetting;
			spell->hostileCount = source->hostileCount;
			spell->SetEquipSlot(source->GetEquipSlot());
			spell->effects.clear();  // the old ones are left alone: an effect still running may point at them
			for (const auto* effect : source->effects) {
				auto* copy = new RE::Effect();
				copy->effectItem = effect->effectItem;
				copy->baseEffect = effect->baseEffect;
				copy->cost = effect->cost;
				spell->effects.push_back(copy);
			}
			_spells[skill.id] = spell;
			_skillOf[spell->GetFormID()] = skill.id;
		}
		_hitSpells.clear();
		for (std::size_t i = 0; i < Forms::kElements.size(); ++i)
			_hitSpells[std::string(Forms::kElements[i])] = OwnForm<RE::SpellItem>(Forms::kHitSpell + static_cast<RE::FormID>(i));

		// The blank effects take on whatever actor values stats.jsonc asks for.
		int index = 0;
		for (const auto& stat : _engine->GetContent().stats.All()) {
			if (stat.apply != "actorValue")
				continue;
			const auto value = ActorValueFrom(stat.actorValue);
			if (value == RE::ActorValue::kNone)
				logs::error("stat '{}' uses the actor value '{}', which the mod doesn't know", stat.id, stat.actorValue);
			if (index >= Forms::kStatEffects) {
				logs::error("only {} stats can change actor values; '{}' and later ones do nothing", Forms::kStatEffects, stat.id);
				break;
			}
			if (auto* effect = OwnForm<RE::EffectSetting>(Forms::kStatEffect + static_cast<RE::FormID>(index)))
				effect->data.primaryAV = value;
			++index;
		}
	}

	RE::TESBoundObject* Mod::FormOf(const Item& a_item) const
	{
		const auto it = _forms.find(a_item.base.substr(0, a_item.base.find('@')));
		return it == _forms.end() ? nullptr : it->second;
	}

	RE::TESBoundObject* Mod::FormOf(const Bundle& a_bundle) const
	{
		const auto  key = ParseKey(a_bundle.key);
		std::string kind = key.kind;
		if (kind == "currency")
			if (const auto* currency = _engine->GetContent().currencies.Find(key.id))
				kind = currency->side;
		const auto it = _materials.find(kind);
		return it != _materials.end() ? it->second : _materials.empty() ? nullptr : _materials.begin()->second;
	}

	int Mod::Raised(const Item& a_item) const
	{
		const auto at = a_item.base.find('@');
		if (at == std::string::npos)
			return 0;
		const auto* base = _engine->GetCatalogue().Find(a_item.base.substr(0, at));
		return base ? std::max(0, base->tier - a_item.tier) : 0;
	}
}
