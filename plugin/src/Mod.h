#pragma once

namespace pot::game
{
	/// The records in PathOfTamriel.esp. tools/EspBuilder writes the same IDs, so change both together.
	namespace Forms
	{
		inline constexpr auto       kFile = "PathOfTamriel.esp"sv;
		inline constexpr RE::FormID kMaterial = 0x800;     // one per entry of kMaterialKinds
		inline constexpr RE::FormID kHitSpell = 0x818;     // one per entry of kElements
		inline constexpr RE::FormID kStatEffect = 0x820;   // blank effects, one per stat that changes an actor value
		inline constexpr RE::FormID kGearAbility = 0x840;  // two, so one can be swapped for the other without a gap
		inline constexpr RE::FormID kSkillSpell = 0x900;   // blank spells, one per skill

		inline constexpr int kStatEffects = 32;
		inline constexpr int kSkillSpells = 256;

		inline constexpr std::array kMaterialKinds{ "divine"sv, "daedric"sv, "shard"sv, "scrap"sv, "tome"sv, "augment"sv };
		inline constexpr std::array kElements{ "physical"sv, "fire"sv, "frost"sv, "shock"sv, "poison"sv };
	}

	/// One managed item in the player's inventory. The pointers only hold until the inventory changes.
	struct Held
	{
		RE::TESBoundObject* object{ nullptr };
		RE::ExtraDataList*  list{ nullptr };
		std::uint64_t       uid{ 0 };
		int                 count{ 1 };
		bool                worn{ false }, left{ false };
	};

	/// Something the quick loot list shows and can take.
	struct LootTake
	{
		RE::TESBoundObject* object{ nullptr };
		std::uint64_t       uid{ 0 };
		int                 count{ 1 };
	};

	/// What Skyrim noted about the last blow an actor took.
	struct Blow
	{
		float damage{ 0 };
		bool  left{ false };
		bool  weapon{ true };  // false for the push of an explosion, which Skyrim reports as a punch
	};

	/// Connects the rules engine to Skyrim.
	class Mod
	{
	public:
		static Mod& Self();

		/// Skyrim runs its events and SKSE's tasks on several threads. Everything that touches the mod holds this lock.
		[[nodiscard]] std::unique_lock<std::recursive_mutex> Lock() const { return std::unique_lock(_lock); }
		/// Hands work to SKSE's task queue, because events come at moments when the game can't be changed.
		static void Later(std::function<void()> a_work);

		// main.cpp
		void DataLoaded();
		void GameStarted();  // after a load or a new game
		void Save(const SKSE::SerializationInterface* a_file) const;
		void Load(const SKSE::SerializationInterface* a_file);
		void Revert();
		void Tick(float a_seconds);
		/// Runs a_work after this much unpaused game time.
		void After(float a_seconds, std::function<void()> a_work) { _timers.emplace_back(_clock + a_seconds, std::move(a_work)); }

		// catalogue.cpp
		[[nodiscard]] static RE::TESForm* FindForm(std::string_view a_reference);  // "File.esm|0xID"
		template <class T>
		[[nodiscard]] static T* OwnForm(RE::FormID a_id)
		{
			return RE::TESDataHandler::GetSingleton()->LookupForm<T>(a_id, Forms::kFile);
		}

		// items.cpp
		void ItemMoved(RE::FormID a_from, RE::FormID a_to);
		void UniqueIdChanged(const RE::TESUniqueIDChangeEvent& a_event);
		void Equipped(RE::TESForm* a_form);
		void Reset(RE::FormID a_ref);

		// loot.cpp
		void Died(RE::Actor* a_actor, RE::Actor* a_killer, bool a_done);
		void LookedAt(RE::TESObjectREFR* a_ref);
		void TakeAll();

		// combat.cpp
		/// This has to be read before the blow is over.
		[[nodiscard]] static Blow LastBlow(RE::TESObjectREFR* a_target);
		void                      Hit(RE::Actor* a_target, RE::FormID a_source, Blow a_blow = {});
		/// Skyrim reports the hit of one spell several times, but its main effect takes hold only once.
		void                      EffectLanded(RE::Actor* a_target, RE::FormID a_effect);
		[[nodiscard]] const char* Avoids();  // whether the player blocks or evades this blow, and what to call it
		/// Whether the mod handles this button instead of Skyrim.
		bool AttackButton(const RE::ButtonEvent* a_event);
		bool ShoutButton(const RE::ButtonEvent* a_event);
		bool ReadyButton(const RE::ButtonEvent* a_event);

		// screens.cpp
		void Key(std::uint32_t a_code, bool a_down);
		void MenuChanged(std::string_view a_menu, bool a_opening);

	private:
		friend class SelfTest;
		using Uid = std::uint64_t;

		// main.cpp
		void Listen();
		void LoadCharacter();

		// catalogue.cpp
		void                              BuildCatalogue();
		void                              PrepareSpells();
		void                              PrepareMaterials();
		[[nodiscard]] RE::TESBoundObject* FormOf(const Item& a_item) const;
		[[nodiscard]] RE::TESBoundObject* FormOf(const Bundle& a_bundle) const;
		/// How many tiers this item's borrowed model was raised.
		[[nodiscard]] int Raised(const Item& a_item) const;

		// items.cpp
		[[nodiscard]] std::vector<Held> Scan();
		[[nodiscard]] std::optional<Held> Find(Uid a_uid);
		Uid                Identify(RE::ExtraDataList* a_list, RE::TESBoundObject* a_object, const std::set<Uid>& a_seen);
		void               Dress(RE::ExtraDataList* a_list, Uid a_uid) const;
		void               Give(RE::TESObjectREFR* a_to, Uid a_uid);
		void               Give(RE::TESObjectREFR* a_to, const std::vector<Drop>& a_drops);
		void               Sync(bool a_collect = false);
		bool               Tidy(bool a_collect);
		void               SyncSoon();
		void               ItemsCrafted(const std::vector<Uid>& a_changed, const std::vector<Uid>& a_removed);
		void               SettleMirrored();
		void               Wear(const std::vector<Uid>& a_worn);
		void               EquipLoadout();
		[[nodiscard]] Uid  Adopt(RE::TESBoundObject* a_object, int a_level);
		[[nodiscard]] bool Usable(Uid a_uid) const;

		// loot.cpp
		void                      Fill(RE::TESObjectREFR* a_ref);
		void                      Convert(RE::TESObjectREFR* a_ref, bool a_body);
		[[nodiscard]] int         AreaLevel(RE::TESObjectREFR* a_ref) const;
		[[nodiscard]] bool        CanHoldLoot(RE::TESObjectREFR* a_ref) const;
		void                      ShowLoot(bool a_fresh = false);

		// combat.cpp
		void RefreshSkills();
		bool Fire(std::string_view a_slot, bool a_first);
		void Cast(const Skill& a_skill, int a_projectiles);
		void Strike(RE::Actor* a_target, std::string_view a_element, double a_damage);

		// screens.cpp
		void               CreateView();
		void               Send(const Json& a_message);
		void               Received(const std::string& a_text);
		void               Open(const std::string& a_screen);
		void Close(bool a_leave = true);
		/// Gets the player up from the crafting station.
		static void LeaveStation();
		void               Notify(const std::string& a_text, const std::string& a_color = {});
		void               ShowSkills();
		[[nodiscard]] bool InGameplay() const;
		[[nodiscard]] bool Focused() const;

		mutable std::recursive_mutex _lock;
		std::atomic<std::uint32_t>   _skipped{ 0 };  // frames that found the lock taken
		std::atomic<float>           _missed{ 0 };   // and the time they took
		std::unique_ptr<Engine> _engine;
		bool                    _ready{ false };  // a game is loaded
		float                   _clock{ 0 };
		std::vector<std::pair<float, std::function<void()>>> _timers;

		std::unordered_map<std::string, RE::TESBoundObject*> _forms;    // by base key
		std::unordered_map<RE::FormID, std::string>          _keys;     // and back
		std::unordered_map<RE::FormID, RE::FormID>           _plainOf;  // enchanted version → its plain form
		std::set<RE::FormID>                                 _uniques, _merchantChests;
		std::map<std::string, RE::TESBoundObject*, std::less<>> _materials;
		std::map<RE::FormID, int>                            _soulGems;  // grade
		std::map<std::string, RE::SpellItem*, std::less<>>   _spells;    // by skill id
		std::map<RE::FormID, std::string>                    _skillOf;   // and back
		std::map<std::string, RE::SpellItem*, std::less<>>   _hitSpells;  // by element

		std::map<std::pair<RE::FormID, std::uint16_t>, Uid> _links;   // Skyrim's own unique IDs, as a second way to know an item
		std::map<RE::FormID, std::vector<Uid>>              _placed;  // what lies in which container or body
		std::set<RE::FormID>                                _filled;  // containers and bodies that already got their loot
		std::set<Uid>                                       _carried;
		bool                                                _syncing{ false }, _syncQueued{ false };
		RE::FormID                                          _lastTo{ 0 };
		float                                               _swapUntil{ 0 };

		std::map<std::string, double> _totals;
		std::vector<double>           _applied;  // what the gear ability gives now
		int                           _ability{ 0 };
		std::atomic<float>            _blockChance{ 0 }, _evadeChance{ 0 };

		std::map<std::string, ResolvedSkill, std::less<>> _slots;
		std::map<std::string, float>                      _cooldowns;  // skill id → when it is ready
		std::map<std::string, ResolvedSkill>              _casts;      // skill id → how it was last cast
		float                                             _nextCast{ 0 }, _nextLook{ 0 };
		std::map<RE::FormID, std::string>                 _castOf;  // a spell's main effect → the skill last cast with it
		struct                                            // for the self-test
		{
			int    hits{ 0 };
			double damage{ 0 };
			bool   left{ false };
		} _seen;

		PRISMA_UI_API::IVPrismaUI1* _prisma{ nullptr };
		PrismaView                  _view{ 0 };
		bool                        _viewReady{ false }, _vanillaNext{ false }, _padModifier{ false }, _lootShown{ false }, _capturing{ false }, _combat{ false };
		std::string                 _openNext;
		RE::ObjectRefHandle         _target, _station;
		RE::FormID                  _targetId{ 0 };
		std::vector<LootTake>       _lootLines;
	};

	[[nodiscard]] RE::ActorValue ActorValueFrom(std::string_view a_name);
}
