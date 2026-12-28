#pragma once

#include "pot/script.h"

#include <array>
#include <map>
#include <unordered_map>

namespace pot
{
	/// Tiers run from 9 (worst) to 0 (best). Items, modifiers and currencies share this ladder.
	inline constexpr int kWorstTier = 9;
	inline constexpr int kTierCount = 10;

	/// Every balance number and rule. settings.jsonc lists them with their defaults, limits and help text;
	/// the player's changes are kept apart in user/settings.json.
	class Settings
	{
	public:
		struct Entry
		{
			std::string              id, group, type, label, help;
			Json                     def;
			double                   min{ 0 }, max{ 0 }, step{ 1 };
			std::vector<std::string> options;
			bool                     advanced{ false }, restart{ false };
		};

		void LoadSchema(const Json& a_schema, Problems& a_problems);
		void LoadUser(const Json& a_user, Problems& a_problems);

		/// These throw std::logic_error for an id that isn't in settings.jsonc.
		[[nodiscard]] double      Num(std::string_view a_id) const;
		[[nodiscard]] int         Int(std::string_view a_id) const;
		[[nodiscard]] bool        Flag(std::string_view a_id) const;
		[[nodiscard]] std::string Text(std::string_view a_id) const;
		[[nodiscard]] bool        Has(std::string_view a_id) const { return Find(a_id) != nullptr; }

		/// Returns an error text, or an empty string if the value was accepted.
		std::string        Set(std::string_view a_id, const Json& a_value);
		void               Reset(std::string_view a_id);
		void               ResetAll() { _user.clear(); }
		[[nodiscard]] Json ToUser() const;
		/// Everything the Settings screen needs.
		[[nodiscard]] Json Describe() const;

	private:
		[[nodiscard]] const Entry* Find(std::string_view a_id) const;
		[[nodiscard]] const Json&  Value(std::string_view a_id) const;
		static std::string         Check(const Entry& a_entry, const Json& a_value, Json& a_out);

		struct Group
		{
			std::string id, label, help;
			bool        personal{ false };  // presets leave this group alone
		};
		std::vector<Group>                 _groups;
		std::vector<Entry>                 _entries;
		std::map<std::string, std::size_t, std::less<>> _index;
		std::map<std::string, Json, std::less<>>        _user;
	};

	struct Tier
	{
		int         tier{ 9 };
		std::string name;
		int         levelMin{ 1 }, levelMax{ 9 };
		int         windowBest{ 9 }, windowWorst{ 9 };
	};

	struct ItemClass
	{
		std::string              id, name;
		std::string              group;       // weapon, offhand, armour, jewellery
		std::string              hand;        // main, both, off, or empty for gear without skills
		std::string              craftSkill;  // Skyrim skill that makes working on it cheaper
		std::string              useSkill;    // Skyrim skill its requirement is checked against
		std::string              basic;       // skill id its plain attack counts as when no skill is on it
		std::vector<std::string> tags;
		double                   dropWeight{ 1 };
		bool                     anyTier{ false };  // its bases have no material, so any tier can drop

		[[nodiscard]] bool HoldsSkills() const { return !hand.empty(); }
	};

	struct Stat
	{
		std::string id, name, text;
		std::string apply;  // actorValue, onHit, engine
		std::string actorValue, element;
		double      scale{ 1 };
	};

	struct Range
	{
		double min{ 0 }, max{ 0 };
	};

	struct Modifier
	{
		std::string                     id, name, stat, exclusive;
		bool                            prefix{ true };
		std::vector<std::string>        classes, groups;  // item class ids and class groups it can be on
		std::vector<std::string>        tags;             // tags the item class or base needs (any of)
		double                          weight{ 100 }, step{ 1 };
		bool                            dropOnly{ false }, enabled{ true };
		std::array<std::optional<Range>, kTierCount> tiers;  // by tier number

		[[nodiscard]] bool HasShard() const { return enabled && !dropOnly; }
	};

	struct Currency
	{
		std::string id, name, side, action, craftSkill, description;
		bool        tiered{ true }, enabled{ true };
		double      dropWeight{ 0 };
	};

	struct Augment
	{
		std::string id, name;
		bool        enabled{ true };
		double      dropWeight{ 100 };
		struct Effect
		{
			std::string                    stat;
			std::array<double, kTierCount> values{};
		};
		std::map<std::string, Effect> effects;  // by class group
	};

	struct SoulGem
	{
		std::string id, name;
		int         grade{ 0 };
		double      dropWeight{ 0 };
	};

	struct Support
	{
		std::string              id, name, description;
		std::vector<std::string> needs, excludes;  // skill tags: at least one of needs, none of excludes
		bool                     enabled{ true };
		double                   dropWeight{ 100 };
		int                      minGrade{ 1 };
		struct Effect
		{
			std::string         stat, op;  // op: more, add, set
			std::vector<double> values;    // by soul gem grade
		};
		std::vector<Effect>                        effects;
		std::map<std::string, std::vector<double>> values;  // by soul gem grade too, for the formulas in its moments
		Moments                                    moments;
	};

	struct Skill
	{
		std::string              id, name, description, status;
		std::vector<std::string> tags, weapons;  // weapons: item class ids or tags; empty fits every item
		std::string              requirement;    // Skyrim skill
		std::string              resource;       // magicka, stamina
		std::string              form;           // spell or effect it uses in the game
		std::string              slot;           // empty, or "power" for skills that only fit the powers key
		std::string              trigger;        // cast, hold, swing, shot, block or always: what sets it off
		double                   cost{ 0 }, costGrowth{ 0 }, cooldown{ 0 }, damage{ 0 }, damageGrowth{ 0 }, reserve{ 0 };
		double                   area{ 0 }, projectiles{ 0 }, dropWeight{ 100 };
		bool                     enabled{ true };
		std::map<std::string, double> values;  // its own numbers, for the formulas in its moments
		std::map<std::string, double> spend;   // gauges it uses up
		Moments                       moments;
	};

	struct Outcome
	{
		std::string id, name, effect, description;
		double      weight{ 0 }, amount{ 0 };
		bool        uniques{ true };
	};

	/// An item the game can hand out. The plugin builds this list from the loaded game data.
	struct Base
	{
		std::string              key, name, cls;
		std::string              family;    // same family = same item in another material
		int                      tier{ -1 };  // -1: any tier
		std::vector<std::string> tags;
		double                   dropWeight{ 100 };
		Json                     stats;  // shown in tooltips
	};

	struct LootSource
	{
		std::string                                 id, name;
		int                                         rollsMin{ 0 }, rollsMax{ 0 };
		double                                      chance{ 100 };  // percent chance to drop anything
		double                                      rarityBonus{ 0 };
		std::vector<std::pair<std::string, double>> weights;  // by category
	};

	template <class T>
	class Table
	{
	public:
		void Add(T a_entry)
		{
			_index[a_entry.id] = _all.size();
			_all.push_back(std::move(a_entry));
		}
		[[nodiscard]] const T* Find(std::string_view a_id) const
		{
			const auto it = _index.find(a_id);
			return it == _index.end() ? nullptr : &_all[it->second];
		}
		[[nodiscard]] const std::vector<T>& All() const { return _all; }

	private:
		std::vector<T>                                  _all;
		std::map<std::string, std::size_t, std::less<>> _index;
	};

	/// All game content, read from the content folder with add-ons and the player's own changes on top.
	class Content
	{
	public:
		/// Reads everything under a_root. Bad entries are skipped and reported, never fatal.
		static Content Load(const std::filesystem::path& a_root, const Json& a_userOverrides, Problems& a_problems);

		std::array<Tier, kTierCount> tiers;
		Table<ItemClass>             classes;
		Table<Stat>                  stats;
		Table<Modifier>              modifiers;
		Table<Currency>              currencies;
		Table<Augment>               augments;
		Table<SoulGem>               soulGems;
		Table<Support>               supports;
		Table<Skill>                 skills;
		Table<Gauge>                 gauges;
		Table<Outcome>               outcomes;
		Table<LootSource>            lootSources;
		Json                         names;           // word lists for Rare items
		Json                         classification;  // how game items map to classes and tiers
		Json                         editable;        // which fields the in-game editor shows
		std::map<std::string, std::string, std::less<>> strings;

		/// Raw entries after merging, for the in-game editor.
		std::map<std::string, std::vector<Json>> raw;

		/// The merged content as JSON, for the screens.
		[[nodiscard]] Json        Describe() const;
		[[nodiscard]] int         TierForLevel(int a_level) const;
		[[nodiscard]] std::string String(std::string_view a_id) const;
	};
}
