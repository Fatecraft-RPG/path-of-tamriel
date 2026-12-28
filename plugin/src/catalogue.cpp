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

	void Mod::Copy(RE::SpellItem* a_to, const RE::MagicItem* a_from, const std::string& a_name)
	{
		if (const auto* spell = a_from->As<RE::SpellItem>()) {
			a_to->data = spell->data;
			a_to->SetEquipSlot(spell->GetEquipSlot());
		} else {
			// Staffs hold an enchantment, which is a spell in all but name.
			a_to->data.castingType = a_from->GetCastingType();
			a_to->data.delivery = a_from->GetDelivery();
			a_to->data.spellType = RE::MagicSystem::SpellType::kSpell;
			a_to->data.chargeTime = 0;
			a_to->data.range = 0;
		}
		a_to->data.costOverride = 0;
		a_to->data.flags.set(RE::SpellItem::SpellFlag::kCostOverride);
		a_to->fullName = a_name;
		a_to->avEffectSetting = a_from->avEffectSetting;
		a_to->hostileCount = a_from->hostileCount;
		a_to->effects.clear();  // the old ones are left alone: an effect still running may point at them
		for (const auto* effect : a_from->effects) {
			auto* copy = new RE::Effect();
			copy->effectItem = effect->effectItem;
			copy->baseEffect = effect->baseEffect;
			copy->cost = effect->cost;
			a_to->effects.push_back(copy);
		}
	}

	void Mod::PrepareSpells()
	{
		// Each skill gets one of our own blank spells and becomes a copy of the spell it is based on. Enemies who cast the
		// original stay as they are, and any spell from any mod can be a skill without making a new plugin file.
		_spells.clear();
		_verbSpells.clear();
		_ownSpells.clear();
		_staffs.clear();
		_bursts.clear();
		_summons.clear();
		const auto& content = _engine->GetContent();
		RE::FormID  next = 0;
		const auto  blank = [&](const std::string& a_who) -> RE::SpellItem* {
			auto* spell = next < Forms::kSkillSpells ? OwnForm<RE::SpellItem>(Forms::kSkillSpell + next) : nullptr;
			if (spell) {
				++next;
				_ownSpells.insert(spell->GetFormID());
			} else {
				logs::error("skills can only use {} spells at once; '{}' is left without one", Forms::kSkillSpells, a_who);
			}
			return spell;
		};
		const auto copy = [&](const std::string& a_who, const std::string& a_name, const std::string& a_form) -> RE::SpellItem* {
			const auto* form = FindForm(a_form);
			const auto* source = form ? form->As<RE::SpellItem>() : nullptr;
			if (!source)
				logs::error("'{}' needs the spell {}, which is not in this game", a_who, a_form);
			auto* spell = source ? blank(a_who) : nullptr;
			if (spell)
				Copy(spell, source, a_name);
			return spell;
		};
		// Steps that need something of our own to work with.
		const auto steps = [&](const std::string& a_who, const std::string& a_key, const std::string& a_name, const Moments& a_moments) {
			Walk(a_moments, [&](const Step& a_step) {
				const auto it = a_step.words.find("form");
				const auto form = it == a_step.words.end() ? std::string() : it->second;
				if (a_step.verb == "cast" && !_verbSpells.contains({ a_key, form })) {
					if (auto* spell = copy(a_who, a_name, form))
						_verbSpells[{ a_key, form }] = spell;
				} else if (a_step.verb == "staff" && !_verbSpells.contains({ a_key, "staff" })) {
					if (auto* spell = blank(a_who))
						_verbSpells[{ a_key, "staff" }] = spell;
				} else if (a_step.verb == "burst" && !_bursts.contains(form)) {
					const auto* found = FindForm(form);
					const auto* source = found ? found->As<RE::BGSExplosion>() : nullptr;
					auto*       burst = _bursts.size() < Forms::kBursts ? OwnForm<RE::BGSExplosion>(Forms::kBurst + static_cast<RE::FormID>(_bursts.size())) : nullptr;
					if (!source || !burst) {
						logs::error("'{}' can't use the explosion {}: {}", a_who, form, source ? "there are too many" : "it is not in this game");
						return;
					}
					// It looks and sounds like the original, but the damage and the push come from the skill.
					burst->SetModel(source->GetModel());
					burst->data = source->data;
					burst->data.damage = burst->data.force = 0;
					burst->data.spawnProjectile = nullptr;
					burst->formEnchanting = nullptr;
					_bursts[form] = burst;
				} else if (a_step.verb == "summon" && !_summons.contains(form)) {
					const auto  index = static_cast<RE::FormID>(_summons.size());
					auto*       creature = FindForm(form);
					const auto* like = RE::TESForm::LookupByID<RE::SpellItem>(0x640B6);  // Conjure Familiar
					auto*       effect = index < Forms::kSummons ? OwnForm<RE::EffectSetting>(Forms::kSummonEffect + index) : nullptr;
					auto*       spell = index < Forms::kSummons ? OwnForm<RE::SpellItem>(Forms::kSummon + index) : nullptr;
					if (!creature || !creature->Is(RE::FormType::NPC) || !like || !like->GetAVEffect() || !effect || !spell || spell->effects.empty()) {
						logs::error("'{}' can't summon {}", a_who, form);
						return;
					}
					effect->data = like->GetAVEffect()->data;
					effect->data.associatedForm = creature;
					effect->data.baseCost = 0;
					spell->fullName = a_name;
					spell->data.castingType = like->data.castingType;
					spell->data.delivery = like->data.delivery;
					spell->data.range = like->data.range;
					spell->effects[0]->effectItem = like->effects[0]->effectItem;
					_summons[form] = spell;
				}
			});
		};
		for (const auto& skill : content.skills.All()) {
			if (skill.enabled && !skill.form.empty())
				if (auto* spell = copy(skill.id, skill.name, skill.form))
					_spells[skill.id] = spell;
			if (skill.enabled)
				steps(skill.id, skill.id, skill.name, skill.moments);
		}
		for (const auto& support : content.supports.All())
			if (support.enabled)
				steps(support.id, "", support.name, support.moments);
		logs::info("skills use {} of {} spells, {} of {} explosions and {} of {} summons", next, Forms::kSkillSpells, _bursts.size(), Forms::kBursts, _summons.size(), Forms::kSummons);
		_runner.SetGauges(content.gauges.All());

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
