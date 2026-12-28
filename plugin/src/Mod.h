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
		inline constexpr RE::FormID kAffliction = 0x860;   // spells, one per entry of kAfflictions
		inline constexpr RE::FormID kMind = 0x878;         // spells, one per entry of kMinds
		inline constexpr RE::FormID kSummonEffect = 0x880, kSummon = 0x890;  // blank effects and their spells
		inline constexpr RE::FormID kBurst = 0x8A0;        // blank explosions
		inline constexpr RE::FormID kCrowd = 0x8F0;        // the perk that makes room for more summoned creatures
		inline constexpr RE::FormID kSkillSpell = 0x900;   // blank spells, one per skill and spell it casts

		inline constexpr int kStatEffects = 32;
		inline constexpr int kSkillSpells = 256;
		inline constexpr int kSummons = 16;
		inline constexpr int kBursts = 64;

		inline constexpr std::array kMaterialKinds{ "divine"sv, "daedric"sv, "shard"sv, "scrap"sv, "tome"sv, "augment"sv };
		inline constexpr std::array kElements{ "physical"sv, "fire"sv, "frost"sv, "shock"sv, "poison"sv };
		inline constexpr std::array kAfflictions{ "armour"sv, "speed"sv, "damage"sv, "attackSpeed"sv, "fireResist"sv, "frostResist"sv, "shockResist"sv, "poisonResist"sv, "magicResist"sv };
		inline constexpr std::array kMinds{ "paralysis"sv, "fear"sv, "calm"sv, "rage"sv };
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

	/// What Skyrim noted about a blow while it landed.
	struct Blow
	{
		float         damage{ 0 };
		float         held{ 0 };        // how much of it a guard held back, from 0 to 1
		std::uint32_t projectile{ 0 };  // the arrow that did it
		bool          left{ false }, heavy{ false }, bash{ false }, blocked{ false };
		bool          weapon{ true };  // false for the push of an explosion, which Skyrim reports as a punch
	};

	using Skilled = std::shared_ptr<const ResolvedSkill>;

	/// Where the player aims.
	struct Aimed
	{
		Who          who{ 0 };
		RE::NiPoint3 spot;
	};

	/// The way of one projectile.
	struct Lane
	{
		RE::NiPoint3 from, to;
		Who          target{ 0 };
		bool         hand{ true };  // starts at the player
	};

	/// Something in the air: a thrown enemy, a body, a bucket.
	struct Flight
	{
		RE::ObjectRefHandle ref;
		RE::FormID          id{ 0 };
		Scene               scene;
		Steps               landing, struck;
		RE::NiPoint3        push;            // in units per second, given as soon as it can move
		double              began{ 0 }, moved{ 0 };
		bool                waiting{ true }, actor{ false }, kill{ false }, fits{ false };
		float               top{ 0 };
		RE::NiPoint3        last, speed;
		double              weight{ 1 };
		std::set<Who>       touched;
	};

	/// The player on the way somewhere, faster than their legs would allow.
	struct Dash
	{
		Scene        scene;
		Steps        landing;
		RE::NiPoint3 speed;  // in units per second
		Who          target{ 0 };
		double       began{ 0 }, until{ 0 };
		RE::NiPoint3 from, last;
		float        gone{ 0 }, meant{ 0 }, top{ 0 };
		bool         rising{ false }, over{ false };
	};

	/// Connects the rules engine to Skyrim, and is the world its skills act in.
	class Mod : public World
	{
	public:
		static Mod& Self();

		/// Skyrim runs its events and SKSE's tasks on several threads. Everything that touches the mod holds this lock.
		[[nodiscard]] std::unique_lock<std::recursive_timed_mutex> Lock() const { return std::unique_lock(_lock); }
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
		void After(double a_seconds, std::function<void()> a_work) override { _timers.emplace_back(_clock + a_seconds, std::move(a_work)); }

		// world.cpp
		[[nodiscard]] double           Trait(Who a_who, const std::string& a_name) override;
		[[nodiscard]] std::vector<Who> Find(const Scene& a_scene, const std::string& a_what, double a_range) override;
		[[nodiscard]] Spot             Place(const Scene& a_scene, const std::string& a_where, double a_distance) override;
		[[nodiscard]] Spot             Where(Who a_who) override;
		[[nodiscard]] double           Now() const override { return _clock; }
		[[nodiscard]] double           Roll() override;
		void                           Changed() override { _stale = true; }

		// deeds.cpp
		void Act(const Scene& a_scene, const Deed& a_deed) override;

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
		[[nodiscard]] static Blow ReadBlow(const RE::TESHitEvent& a_event);
		/// The player hit someone with a weapon or a bash.
		void Hit(RE::Actor* a_target, RE::FormID a_source, const Blow& a_blow);
		/// Someone hit the player.
		void GotHit(RE::Actor* a_by, RE::FormID a_source, const Blow& a_blow);
		/// Skyrim reports the hit of one spell several times, but its main effect takes hold only once.
		void EffectLanded(RE::Actor* a_target, RE::FormID a_effect);
		/// The player is about to lose this much health. Returns how much of it still counts.
		float Wounded(RE::Actor* a_by, float a_damage);
		/// Something the player's animation says, such as weaponSwing.
		void Animated(std::string_view a_tag);
		void Ate();

		enum class Press { kPass, kTaken, kRight };  // Skyrim handles this button, the mod does, or Skyrim does as if it were the right hand's
		Press AttackButton(const RE::ButtonEvent* a_event);
		Press ShoutButton(const RE::ButtonEvent* a_event);
		Press ReadyButton(const RE::ButtonEvent* a_event);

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
		void                  RefreshSkills();
		/// Gives the player what gauges and skills add for a while, and holds back what skills reserve.
		void                  Lend();
		[[nodiscard]] Skilled In(std::string_view a_slot) const;
		bool                  Fire(std::string_view a_slot, bool a_first);
		void                  LetGo(std::string_view a_slot);
		/// Takes a skill's cost, or says what is missing.
		bool                  Pay(const ResolvedSkill& a_skill, bool a_loud);
		void                  Use(const Skilled& a_skill, bool a_left);
		void                  Swung(bool a_left);
		void                  Loosed(std::uint32_t a_arrow, RE::Projectile& a_projectile);
		void                  WatchArrows();
		/// Everything that comes with a hit. a_already: how much of a_amount Skyrim has dealt by itself.
		void                  Landed(Scene a_scene, RE::Actor* a_target, double a_amount, std::string_view a_element, double a_already);
		void                  Strike(RE::Actor* a_target, std::string_view a_element, double a_damage);
		void                  Killed(RE::Actor* a_target);
		/// Runs this moment of every equipped and always-on skill.
		void                  Everyone(const std::string& a_moment, const std::function<void(Scene&)>& a_fill = {});
		[[nodiscard]] Scene   Begin(const Skilled& a_skill, bool a_left);
		[[nodiscard]] double  Power(bool a_left) const;  // the damage of the weapon in this hand
		bool                  CheatDeath();
		void                  Sense(float a_seconds);  // keeps track of what the player is doing
		void                  Forget();                // everything that belongs to the running fight

		// world.cpp
		[[nodiscard]] static RE::Actor*       Body(Who a_who);
		[[nodiscard]] static bool             IsEnemy(RE::Actor* a_actor);
		[[nodiscard]] static std::vector<RE::Actor*> Enemies();
		[[nodiscard]] static Aimed            Aim();

		// deeds.cpp
		void                            DoDamage(const Scene& a_scene, const Deed& a_deed);
		void                            DoRestore(const Scene& a_scene, const Deed& a_deed);
		void                            DoLaunch(const Scene& a_scene, const Deed& a_deed);
		void                            DoStagger(const Scene& a_scene, const Deed& a_deed);
		void                            DoAfflict(const Scene& a_scene, const Deed& a_deed);
		void                            DoSway(const Scene& a_scene, const Deed& a_deed);
		void                            DoDash(const Scene& a_scene, const Deed& a_deed);
		void                            DoBlink(const Scene& a_scene, const Deed& a_deed);
		void                            DoCast(const Scene& a_scene, const Deed& a_deed);
		void                            DoShoot(const Scene& a_scene, const Deed& a_deed);
		void                            DoStaff(const Scene& a_scene, const Deed& a_deed);
		void                            DoBurst(const Scene& a_scene, const Deed& a_deed);
		void                            DoGlow(const Scene& a_scene, const Deed& a_deed);
		void                            DoSound(const Scene& a_scene, const Deed& a_deed);
		void                            DoClutter(const Scene& a_scene, const Deed& a_deed);
		void                            DoBody(const Scene& a_scene, const Deed& a_deed);
		void                            DoDrop(const Scene& a_scene, const Deed& a_deed);
		void                            DoSummon(const Scene& a_scene, const Deed& a_deed);
		void                            DoForget(const Scene& a_scene, const Deed& a_deed);
		void                            DoNoise(const Scene& a_scene, const Deed& a_deed);
		void                            DoDisarm(const Scene& a_scene, const Deed& a_deed);
		void                            DoStrip(const Scene& a_scene, const Deed& a_deed);
		void                            DoGold(const Scene& a_scene, const Deed& a_deed);
		void                            DoEat(const Scene& a_scene, const Deed& a_deed);
		void                            DoRemember(const Scene& a_scene, const Deed& a_deed);
		void                            DoRecall(const Scene& a_scene, const Deed& a_deed);
		void                            DoResize(const Scene& a_scene, const Deed& a_deed);
		void                            DoSlowTime(const Scene& a_scene, const Deed& a_deed);
		void                            DoWear(const Scene& a_scene, const Deed& a_deed);
		void                            DoSoul(const Scene& a_scene, const Deed& a_deed);
		void                            DoSlay(const Scene& a_scene, const Deed& a_deed);
		void                            DoReady(const Scene& a_scene, const Deed& a_deed);
		void                            DoSay(const Scene& a_scene, const Deed& a_deed);
		/// Throws an actor, at this many units per second.
		void                            Throw(RE::Actor* a_actor, const RE::NiPoint3& a_push, const Scene& a_scene, Steps a_landing);
		void                            Stagger(RE::Actor* a_actor, double a_strength);
		[[nodiscard]] std::vector<Lane> Lanes(const Scene& a_scene, const Deed& a_deed, int a_count, double a_fan) const;
		void                            CastAlong(RE::SpellItem* a_spell, const std::vector<Lane>& a_lanes);
		void                            ShootAlong(const std::vector<Lane>& a_lanes, const Scene& a_scene, double a_part, bool a_same);
		/// Makes one of the mod's own spells a copy of another.
		static void                     Copy(RE::SpellItem* a_to, const RE::MagicItem* a_from, const std::string& a_name);
		[[nodiscard]] RE::NiPointer<RE::TESObjectREFR> Create(RE::TESBoundObject* a_base, const RE::NiPoint3& a_at, double a_seconds, const RE::NiPoint3& a_turn = {});
		void                            MoveFlights(float a_seconds);
		void                            MoveDash(float a_seconds);
		void                            TidyUp(bool a_all = false);  // things and changes that only last a while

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
		void               ShowGauges();
		[[nodiscard]] bool InGameplay() const;
		[[nodiscard]] bool Focused() const;

		mutable std::recursive_timed_mutex _lock;
		std::atomic<std::uint32_t>   _skipped{ 0 };  // frames that found the lock taken
		std::atomic<float>           _missed{ 0 };   // and the time they took
		std::unique_ptr<Engine> _engine;
		bool                    _ready{ false };  // a game is loaded
		double                  _clock{ 0 };
		std::vector<std::pair<double, std::function<void()>>> _timers;
		Runner                                                _runner{ *this };

		std::unordered_map<std::string, RE::TESBoundObject*> _forms;    // by base key
		std::unordered_map<RE::FormID, std::string>          _keys;     // and back
		std::unordered_map<RE::FormID, RE::FormID>           _plainOf;  // enchanted version → its plain form
		std::set<RE::FormID>                                 _uniques, _merchantChests;
		std::map<std::string, RE::TESBoundObject*, std::less<>> _materials;
		std::map<RE::FormID, int>                            _soulGems;  // grade
		std::map<std::string, RE::SpellItem*, std::less<>>   _spells;    // the spell a skill is a copy of, by skill id
		std::map<std::pair<std::string, std::string>, RE::SpellItem*> _verbSpells;  // what its steps cast, by skill id and form
		std::set<RE::FormID>                                 _ownSpells;
		std::map<RE::SpellItem*, const RE::MagicItem*>       _staffs;    // what a staff skill's spell is a copy of right now
		std::map<std::string, RE::BGSExplosion*, std::less<>> _bursts;   // by the explosion they copy
		std::map<std::string, RE::SpellItem*, std::less<>>   _summons;   // by the creature they call
		std::map<std::string, RE::SpellItem*, std::less<>>   _hitSpells;  // by element

		std::map<std::pair<RE::FormID, std::uint16_t>, Uid> _links;   // Skyrim's own unique IDs, as a second way to know an item
		std::map<RE::FormID, std::vector<Uid>>              _placed;  // what lies in which container or body
		std::set<RE::FormID>                                _filled;  // containers and bodies that already got their loot
		std::set<Uid>                                       _carried;
		bool                                                _syncing{ false }, _syncQueued{ false };
		RE::FormID                                          _lastTo{ 0 };
		double                                              _swapUntil{ 0 };

		std::map<std::string, double> _gear, _totals;  // what is worn, and that with everything temporary
		std::vector<double>           _applied;  // what the gear ability gives now
		int                           _ability{ 0 };
		std::atomic<float>            _blockChance{ 0 }, _evadeChance{ 0 };

		std::map<std::string, Skilled, std::less<>> _slots;
		std::vector<Skilled>                        _always;
		std::map<std::string, double>               _cooldowns;  // skill id → when it is ready
		struct Thrown                                            // a spell on its way
		{
			Scene  scene;
			double amount{ 0 };
		};
		std::map<RE::FormID, Thrown>                             _casts;   // by our own spell
		std::map<RE::FormID, RE::FormID>                         _castOf;  // a spell's main effect → the one of our spells that was cast with it last
		std::map<Who, std::pair<RE::FormID, double>>             _struck;  // which of our spells reached them last, and when
		std::map<Who, std::pair<Scene, double>>                  _lastHit;
		std::array<std::shared_ptr<Scene>, 2>                    _armed;  // what a swing of the right and left hand carries
		struct Arrow
		{
			Scene  scene;
			double part{ 0 };       // percent of a normal shot
			bool   landed{ false };
			double seen{ 0 };
		};
		std::map<std::uint32_t, Arrow> _arrows;
		std::set<RE::FormID>           _markers;  // spells cast from these are the player's
		struct Wound
		{
			double taken{ 0 }, next{ 0 };
			bool   melee{ true }, magic{ false };
		};
		std::map<Who, Wound>            _wounds;
		std::vector<Flight>             _flights;
		std::optional<Dash>             _dash;
		struct Litter  // things to take away again, and when
		{
			double              until{ 0 };
			RE::ObjectRefHandle ref;
			bool                hidden{ false };
		};
		std::vector<Litter> _litter;
		std::map<Who, std::pair<float, double>>             _sizes;   // how big someone really is, and until when they aren't
		std::map<Who, std::pair<RE::NiPointer<RE::NiAVObject>, double>> _hats;
		std::map<RE::ActorValue, float> _lent;
		struct  // things a save still holds that should have ended by then
		{
			std::vector<std::tuple<RE::ActorValue, float, float>> lent;  // how much, and what the actor value's modifier was
			std::vector<std::pair<RE::FormID, RE::FormID>>        litter;  // and what they are
			std::vector<std::pair<RE::FormID, float>>             sizes;
		} _back;
		struct
		{
			RE::NiPoint3 at, angle;
			RE::FormID   cell{ 0 }, world{ 0 };
			float        health{ 0 }, magicka{ 0 }, stamina{ 0 };
			bool         set{ false };
		} _memory;
		struct  // what the player is doing, and since when
		{
			RE::NiPoint3 last;
			float        speed{ 0 }, top{ 0 };  // feet per second, and the highest point of a fall
			double       still{ 0 }, sprint{ 0 }, ran{ -1000 }, drawn{ 0 }, guard{ -1000 }, shot{ -1000 }, hurt{ -1000 };
			bool         air{ false }, sneaking{ false }, jumping{ false }, out{ false }, fresh{ true };
		} _now;
		bool                                  _stale{ false }, _offAsRight{ false };
		std::set<std::string, std::less<>>    _held;  // slots whose button is down
		std::set<std::string, std::less<>>    _going;  // and those that did something since
		double                                _nextCast{ 0 }, _lastTick{ 0 }, _nextLook{ 0 }, _nextFresh{ 0 }, _nextMoment{ 0 }, _nextSecond{ 0 }, _nextGauges{ 0 }, _safeUntil{ 0 }, _softUntil{ 0 }, _crowdUntil{ 0 };
		float                                 _fallHeight{ 0 };  // what Skyrim had set
		std::chrono::steady_clock::time_point _slowUntil{};
		std::string                           _shownGauges, _shownSkills;
		struct                                            // for the self-test
		{
			int    hits{ 0 };
			double damage{ 0 };
			bool   left{ false };
		} _seen;
		std::map<std::string, int>  _tags;   // and this: what the player's animations said
		std::vector<std::string>    _notes;  // and how each deed went

		PRISMA_UI_API::IVPrismaUI1* _prisma{ nullptr };
		PrismaView                  _view{ 0 };
		bool                        _viewReady{ false }, _vanillaNext{ false }, _padModifier{ false }, _lootShown{ false }, _capturing{ false }, _combat{ false };
		std::string                 _openNext;
		RE::ObjectRefHandle         _target, _station;
		RE::FormID                  _targetId{ 0 };
		std::vector<LootTake>       _lootLines;
	};

	/// The part of the player's damage that this difficulty lets through.
	[[nodiscard]] float          Difficulty();
	[[nodiscard]] RE::ActorValue ActorValueFrom(std::string_view a_name);
}
