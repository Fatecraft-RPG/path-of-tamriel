#pragma once

#include "pot/util.h"

#include <functional>
#include <map>
#include <memory>
#include <set>

namespace pot
{
	/// A number worked out while the game runs, written like "damage * (1 + target.armour / 200)".
	class Formula
	{
	public:
		using Lookup = std::function<double(const std::string&)>;

		Formula(double a_value = 0) { _parts.push_back({ Kind::Number, a_value, {}, 0 }); }
		/// Throws std::runtime_error with what is wrong.
		explicit Formula(std::string_view a_text);

		/// a_roll gives a random number in [0, 1).
		[[nodiscard]] double operator()(const Lookup& a_lookup, const std::function<double()>& a_roll) const;
		/// Every name it asks for.
		[[nodiscard]] std::vector<std::string> Names() const;

	private:
		friend class FormulaReader;
		enum class Kind { Number, Name, Call };
		struct Part
		{
			Kind        kind;
			double      number;
			std::string text;  // a name, or the operator or function to call
			int         count;  // how many values a call takes
		};
		std::vector<Part> _parts;  // in the order a stack machine works through them
	};

	struct Step;
	using Steps = std::shared_ptr<const std::vector<Step>>;

	/// One thing a skill or support does, such as {"do": "launch", "each": "near", "range": 12, "up": 20}.
	struct Step
	{
		std::string                               verb;
		std::map<std::string, Formula>            numbers;
		std::map<std::string, std::string>        words;
		std::map<std::string, Steps>              then;  // lists of steps that belong to this one
		std::vector<Steps>                        options;  // for "pick"
	};
	/// What happens at which moment of a skill: "use", "swing", "hit", "kill"…
	using Moments = std::map<std::string, Steps>;

	/// What a step may say, so that mistakes are reported when the file is read and not in the middle of a fight.
	struct Verb
	{
		const char*              id;
		std::vector<std::string> numbers, words, steps;  // a "!" at the end marks the ones it can't do without
		const char*              help;
	};
	[[nodiscard]] const std::vector<Verb>& Verbs();
	/// What every step understands besides its own words.
	[[nodiscard]] const Verb&                     AnyVerb();
	[[nodiscard]] const std::vector<std::string>& MomentNames();
	/// What a formula can ask about an actor, as self.<name> or target.<name>.
	[[nodiscard]] const std::vector<std::string>& Traits();
	/// The names formulas can use for the moment itself.
	[[nodiscard]] const std::vector<std::string>& SceneNames();
	/// The words some fields are limited to.
	[[nodiscard]] const std::map<std::string, std::vector<std::string>>& WordChoices();

	/// Names a script may use beyond the fixed ones.
	struct Vocabulary
	{
		std::set<std::string> marks, gauges, stats, values, lets;
	};
	/// Throws std::runtime_error with what is wrong.
	[[nodiscard]] Moments ReadMoments(const Json& a_json);
	/// Shows every step to a_look, however deep it sits in others.
	void Walk(const Moments& a_moments, const std::function<void(const Step&)>& a_look);
	/// Adds the marks and lets these steps make.
	void Learn(const Moments& a_moments, Vocabulary& a_out);
	/// The first thing that is wrong with these steps, or an empty string.
	[[nodiscard]] std::string CheckMoments(const Moments& a_moments, const Vocabulary& a_known);

	/// Something that builds up and gets spent, such as Rage or Endurance.
	struct Gauge
	{
		std::string                   id, name, color;
		double                        max{ 0 }, decay{ 0 }, keep{ 0 };  // decay per second, once nothing was gained for "keep" seconds
		bool                          points{ false }, enabled{ true };  // shown as points instead of a bar
		std::map<std::string, double> each;  // what one of it adds to the stats
	};

	struct ResolvedSkill;

	struct Spot
	{
		float x{ 0 }, y{ 0 }, z{ 0 };
	};
	using Who = std::uint32_t;  // an actor, 0 for nobody

	/// The situation a list of steps runs in.
	struct Scene
	{
		std::shared_ptr<const ResolvedSkill> skill;
		const std::map<std::string, double>* values{ nullptr };  // "v." names
		std::shared_ptr<const void>          keep;               // what values belong to
		Who                                  target{ 0 };
		Spot                                 spot;
		std::map<std::string, double>        numbers;  // hit, fall, heavy, i…, and what "let" stored
		bool                                 left{ false };
		bool                                 echo{ false };  // already an answer to a hit, so it causes no more of them
	};

	/// A step with its numbers worked out, for the game to carry out.
	struct Deed
	{
		const Step*                   step;
		std::map<std::string, double> numbers;

		[[nodiscard]] double Num(const char* a_id, double a_default = 0) const
		{
			const auto it = numbers.find(a_id);
			return it == numbers.end() ? a_default : it->second;
		}
		[[nodiscard]] std::string Word(const char* a_id, const char* a_default = "") const
		{
			const auto it = step->words.find(a_id);
			return it == step->words.end() ? a_default : it->second;
		}
		[[nodiscard]] Steps Then(const char* a_id) const
		{
			const auto it = step->then.find(a_id);
			return it == step->then.end() ? nullptr : it->second;
		}
	};

	/// The game a script runs in. The plugin's is Skyrim, and the tests have a small one of their own.
	class World
	{
	public:
		static constexpr Who kPlayer = 0x14;

		virtual ~World() = default;
		[[nodiscard]] virtual double           Trait(Who a_who, const std::string& a_name) = 0;
		[[nodiscard]] virtual std::vector<Who> Find(const Scene& a_scene, const std::string& a_what, double a_range) = 0;
		[[nodiscard]] virtual Spot             Place(const Scene& a_scene, const std::string& a_where, double a_distance) = 0;
		[[nodiscard]] virtual Spot             Where(Who a_who) = 0;
		virtual void                           Act(const Scene& a_scene, const Deed& a_deed) = 0;
		virtual void                           After(double a_seconds, std::function<void()> a_work) = 0;
		[[nodiscard]] virtual double           Now() const = 0;
		[[nodiscard]] virtual double           Roll() = 0;
		/// The player's temporary stats or gauges changed.
		virtual void Changed() = 0;
	};

	/// Runs steps and remembers what they leave behind: marks on actors, gauges and temporary stats.
	class Runner
	{
	public:
		explicit Runner(World& a_world) : _world(a_world) {}

		void SetGauges(std::vector<Gauge> a_gauges);
		void Run(const Steps& a_steps, Scene a_scene);
		/// Runs what a skill and then its supports do at this moment.
		void Moment(const std::string& a_moment, const Scene& a_scene);

		/// Lets gauges fall and temporary stats run out.
		void Tick();
		/// Forgets everything, including steps that were still to come.
		void Clear();

		void                 Mark(Who a_who, const std::string& a_name, double a_add, double a_seconds, double a_most);
		[[nodiscard]] double Marks(Who a_who, const std::string& a_name) const;
		void                 AddGauge(const std::string& a_id, double a_amount);
		[[nodiscard]] double GetGauge(const std::string& a_id) const;
		/// a_source keeps the limits of different skills apart.
		void                 Boon(const std::string& a_source, const std::string& a_stat, double a_amount, double a_seconds, double a_most);
		/// What gauges and temporary stats add to the player's totals.
		[[nodiscard]] std::map<std::string, double> Stats() const;
		/// Damage the player can still take without losing health.
		[[nodiscard]] double Barrier() const;
		/// Takes this much of the barrier away and returns how much it could take.
		double               UseBarrier(double a_damage);
		[[nodiscard]] double Work(const Formula& a_formula, const Scene& a_scene) const;

		[[nodiscard]] const std::vector<Gauge>& Gauges() const { return _gauges; }
		/// For tests: every "if" and every "chance" counts as met, so that each step runs.
		void               Rehearse(bool a_on) { _rehearsing = a_on; }
		[[nodiscard]] bool Rehearsing() const { return _rehearsing; }

	private:
		void Perform(const Steps& a_list, const Step& a_step, Scene& a_scene, bool a_now);
		void Do(const Steps& a_list, const Step& a_step, Scene& a_scene);
		void Later(double a_seconds, std::function<void()> a_work);

		struct Count
		{
			double count{ 0 }, until{ 0 };
		};
		struct Timed
		{
			double amount, until;
		};
		World&                                              _world;
		std::vector<Gauge>                                  _gauges;
		std::map<std::string, Count, std::less<>>           _levels;  // gauges: how much, and since when nothing was gained
		std::map<std::pair<Who, std::string>, Count>        _marks;
		std::map<std::pair<std::string, std::string>, std::vector<Timed>> _boons;  // by source and stat
		double                                              _barrier{ 0 }, _barrierUntil{ 0 }, _lastTick{ 0 };
		unsigned                                            _life{ 0 };  // goes up with every Clear
		int                                                 _depth{ 0 };
		bool                                                _rehearsing{ false };
	};
}
