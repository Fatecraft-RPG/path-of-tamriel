#pragma once

#include "pot/craft.h"
#include "pot/filter.h"
#include "pot/loot.h"
#include "pot/skills.h"

#include <functional>
#include <set>

namespace pot
{
	/// One line of the quick loot list. Gear the mod made has a uid; its materials have a wallet key; anything else
	/// from the game has a kind such as "potion" or "book".
	struct LootLine
	{
		std::string   ref;  // the plugin's own handle for this line
		std::uint64_t uid{ 0 };
		std::string   key, kind, name;
		long long     count{ 1 };
		double        value{ 0 };
	};

	/// The rules, the content and the save in one place. The plugin and the screens both talk to this, and it knows
	/// nothing about Skyrim, so all of it runs in tests and in a browser too.
	class Engine
	{
	public:
		/// What the plugin wants to hear about. Any of these can stay empty.
		struct Listener
		{
			std::function<void(const std::vector<std::uint64_t>& a_changed, const std::vector<std::uint64_t>& a_removed)> items;
			std::function<void()>                                                                                       loadouts, settings, content;
			std::function<void(const std::string& a_skill)>                                                             trained;  // a craft used this skill
			std::function<void(const std::string& a_message)>                                                           log;
		};

		explicit Engine(std::filesystem::path a_root);

		/// Reads every file again. The save's state is kept.
		void Reload();

		[[nodiscard]] const Content&   GetContent() const { return _content; }
		[[nodiscard]] const Settings&  GetSettings() const { return _settings; }
		[[nodiscard]] const Problems&  GetProblems() const { return _problems; }
		[[nodiscard]] const Catalogue& GetCatalogue() const { return _catalogue; }
		[[nodiscard]] State&           GetState() { return _state; }
		[[nodiscard]] const Filter&    GetFilter() const { return _filter; }
		[[nodiscard]] Loadouts         GetLoadouts() { return Loadouts(_content, _settings, _state, _character); }
		[[nodiscard]] Listener&        GetListener() { return _listener; }

		void SetCatalogue(std::vector<Base> a_bases) { _catalogue.Set(std::move(a_bases)); }
		void SetCharacter(Character a_character) { _character = std::move(a_character); }
		/// Which items the player is carrying. Others exist in the world and stay out of the screens.
		void SetCarried(std::set<std::uint64_t> a_carried) { _carried = std::move(a_carried); }
		/// Whether the player stands at a forge or enchanting table. crafting.station decides what needs one.
		void SetStation(bool a_at) { _atStation = a_at; }

		void               NewGame(std::uint64_t a_seed);
		void               LoadGame(const Json& a_save);
		[[nodiscard]] Json SaveGame() const { return _state.ToJson(); }

		/// Rolls loot from the save's own random stream and registers it, so each drop has the uid the plugin puts on it.
		std::vector<Drop> RollLoot(std::string_view a_source, int a_areaLevel, double a_rarityBonus = 0);
		std::uint64_t     Register(Item a_item);
		std::uint64_t     Register(Bundle a_bundle);
		/// Takes on an item the game made itself.
		std::uint64_t     Adopt(const Base& a_base, int a_level, Rarity a_rarity);
		void              Forget(std::uint64_t a_uid);
		/// Moves a bundle into the wallet. Returns nothing if there is no such bundle.
		std::optional<Bundle> Collect(std::uint64_t a_uid);
		/// Some things stay in Skyrim's own inventory, such as gold, so the plugin tells the engine how many there are.
		void              Mirror(const std::string& a_key, long long a_count) { a_count > 0 ? void(_state.wallet[a_key] = a_count) : void(_state.wallet.erase(a_key)); }

		/// The loot list, filtered and sorted, ready to draw.
		[[nodiscard]] Json LootView(const std::vector<LootLine>& a_lines) const;
		/// What the worn items add up to.
		[[nodiscard]] std::map<std::string, double> Totals(const std::vector<std::uint64_t>& a_worn) const;
		/// Adds what gear gives to every skill (cost, cooldown, projectiles…) on top of a resolved skill.
		void ApplyStats(ResolvedSkill& a_skill, const std::map<std::string, double>& a_totals) const;

		/// Answers one request from a screen: {"op": "...", ...} in, {"ok": true, ...} out. Never throws.
		Json Handle(const Json& a_request);

		[[nodiscard]] Json ItemView(const Item& a_item) const;

	private:
		Json Dispatch(const std::string& a_op, const Json& a_request);
		Json CraftOps(const std::string& a_op, const Json& a_request);
		Json LoadoutOps(const std::string& a_op, const Json& a_request);
		Json SettingsOps(const std::string& a_op, const Json& a_request);
		Json FilterOps(const std::string& a_op, const Json& a_request);
		Json ContentOps(const std::string& a_op, const Json& a_request);
		Json DebugOps(const std::string& a_op, const Json& a_request);

		[[nodiscard]] Json     StateView() const;
		[[nodiscard]] Json     LoadoutView() const;
		[[nodiscard]] Json     PlanView(const CraftPlan& a_plan) const;
		[[nodiscard]] Json     WalletEntry(const std::string& a_key) const;
		[[nodiscard]] Json     Refuse(const std::string& a_id) const;
		[[nodiscard]] Crafter  MakeCrafter() const;
		void                   LoadContent();
		void                   LoadFilter();
		bool                   SaveUser(const std::string& a_file, const Json& a_json);
		[[nodiscard]] Json     ReadUser(const std::string& a_file, Problems& a_problems) const;
		/// Shipped files first, then the player's own of the same name on top.
		[[nodiscard]] std::map<std::string, Json> ReadFolder(const std::string& a_folder, Problems& a_problems) const;

		std::filesystem::path   _root;
		Content                 _content;
		Settings                _settings;
		Catalogue               _catalogue;
		mutable State           _state;  // Crafter plans through it without changing it
		Character               _character;
		Filter                  _filter;
		std::set<std::uint64_t> _carried;
		bool _atStation{ true };
		[[nodiscard]] bool NeedsStation(const Json& a_action) const;
		Problems                _problems;
		Json                    _overrides = Json::object();
		Listener                _listener;
	};
}
