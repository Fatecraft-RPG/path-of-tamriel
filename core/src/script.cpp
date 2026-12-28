#include "pot/script.h"

#include "pot/skills.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pot
{
	// ---- Formulas -------------------------------------------------------------------------------

	namespace
	{
		const std::map<std::string, int> kFunctions{ { "min", 2 }, { "max", 2 }, { "floor", 1 }, { "sqrt", 1 }, { "random", 2 }, { "if", 3 } };
		/// From the loosest to the tightest.
		const std::vector<std::vector<std::string>> kOperators{ { "||" }, { "&&" }, { "<=", ">=", "==", "!=", "<", ">" }, { "+", "-" }, { "*", "/", "%" } };
	}

	class FormulaReader
	{
	public:
		explicit FormulaReader(std::string_view a_text) : _text(a_text) {}

		std::vector<Formula::Part> Read()
		{
			Level(0);
			Skip();
			if (_at < _text.size())
				Fail("unexpected '" + std::string(_text.substr(_at)) + "'");
			return std::move(_out);
		}

	private:
		[[noreturn]] void Fail(const std::string& a_what) const { throw std::runtime_error(a_what + " in \"" + std::string(_text) + "\""); }
		void              Skip()
		{
			while (_at < _text.size() && _text[_at] == ' ')
				++_at;
		}
		bool Take(std::string_view a_what)
		{
			Skip();
			if (_text.substr(_at, a_what.size()) != a_what)
				return false;
			_at += a_what.size();
			return true;
		}
		void Call(std::string a_name, int a_count) { _out.push_back({ Formula::Kind::Call, 0, std::move(a_name), a_count }); }

		void Level(std::size_t a_level)
		{
			if (a_level == kOperators.size())
				return Value();
			Level(a_level + 1);
			for (;;) {
				const auto& all = kOperators[a_level];
				const auto  op = std::find_if(all.begin(), all.end(), [&](const auto& o) { return Take(o); });
				if (op == all.end())
					return;
				Level(a_level + 1);
				Call(*op, 2);
			}
		}

		void Value()
		{
			Skip();
			if (_at >= _text.size())
				Fail("something is missing at the end");
			if (Take("(")) {
				Level(0);
				if (!Take(")"))
					Fail("a ) is missing");
				return;
			}
			if (Take("-")) {
				Value();
				return Call("negate", 1);
			}
			if (Take("!")) {
				Value();
				return Call("!", 1);
			}
			const auto digit = [&] { return _at < _text.size() && (std::isdigit(static_cast<unsigned char>(_text[_at])) || _text[_at] == '.'); };
			const auto start = _at;
			if (digit()) {
				while (digit())
					++_at;
				_out.push_back({ Formula::Kind::Number, std::stod(std::string(_text.substr(start, _at - start))), {}, 0 });
				return;
			}
			while (_at < _text.size() && (std::isalnum(static_cast<unsigned char>(_text[_at])) || _text[_at] == '.' || _text[_at] == '_'))
				++_at;
			if (_at == start)
				Fail("unexpected '" + std::string(1, _text[_at]) + "'");
			std::string name(_text.substr(start, _at - start));
			if (!Take("(")) {
				_out.push_back({ Formula::Kind::Name, 0, std::move(name), 0 });
				return;
			}
			const auto function = kFunctions.find(name);
			if (function == kFunctions.end())
				Fail("no function called " + name);
			for (int i = 0; i < function->second; ++i) {
				if (i > 0 && !Take(","))
					Fail(name + " needs " + std::to_string(function->second) + " values");
				Level(0);
			}
			if (!Take(")"))
				Fail("a ) is missing");
			Call(std::move(name), function->second);
		}

		std::string_view           _text;
		std::size_t                _at{ 0 };
		std::vector<Formula::Part> _out;
	};

	Formula::Formula(std::string_view a_text) : _parts(FormulaReader(a_text).Read()) {}

	double Formula::operator()(const Lookup& a_lookup, const std::function<double()>& a_roll) const
	{
		std::vector<double> stack;
		for (const auto& part : _parts) {
			if (part.kind == Kind::Number) {
				stack.push_back(part.number);
			} else if (part.kind == Kind::Name) {
				stack.push_back(a_lookup(part.text));
			} else {
				double v[3]{};
				for (int i = part.count; i-- > 0;) {
					v[i] = stack.back();
					stack.pop_back();
				}
				const auto [a, b, c] = v;
				const auto& f = part.text;
				stack.push_back(f == "+" ? a + b : f == "-" ? a - b : f == "*" ? a * b : f == "/" ? (b == 0 ? 0 : a / b) : f == "%" ? (b == 0 ? 0 : std::fmod(a, b)) :
								f == "<" ? a < b : f == ">" ? a > b : f == "<=" ? a <= b : f == ">=" ? a >= b : f == "==" ? a == b : f == "!=" ? a != b :
								f == "&&" ? (a != 0 && b != 0) : f == "||" ? (a != 0 || b != 0) : f == "!" ? a == 0 : f == "negate" ? -a :
								f == "min" ? std::min(a, b) : f == "max" ? std::max(a, b) : f == "floor" ? std::floor(a) : f == "sqrt" ? std::sqrt(std::max(0.0, a)) :
								f == "random" ? a + (b - a) * a_roll() : (a != 0 ? b : c));
			}
		}
		return stack.back();
	}

	std::vector<std::string> Formula::Names() const
	{
		std::vector<std::string> out;
		for (const auto& part : _parts)
			if (part.kind == Kind::Name)
				out.push_back(part.text);
		return out;
	}

	// ---- What a step can say --------------------------------------------------------------------

	const Verb& AnyVerb()
	{
		static const Verb any{ "", { "if", "range", "most", "after", "times", "every", "chance", "distance" }, { "each", "on", "at" }, {},
			"if: only when this isn't 0, looked at after the wait. after: seconds to wait. times, every: do it again. chance: percent. "
			"each: do it to every actor found (near, front, others, corpses, marked:<mark>) within range feet, at most this many. "
			"on: target or self. at: where it happens (self, target, aim, ahead, above, behind)." };
		return any;
	}

	const std::vector<Verb>& Verbs()
	{
		static const std::vector<Verb> verbs{
			// The rules engine does these by itself.
			{ "all", {}, {}, { "steps!" }, "Does all of these steps." },
			{ "pick", {}, {}, {}, "Does one of its options, chosen at random." },
			{ "let", { "value!" }, { "name!" }, {}, "Stores a number for the steps after it, as let.<name>." },
			{ "mark", { "add", "seconds!", "stacks" }, { "name!" }, {}, "Puts a mark on an actor. Formulas see how many as target.<name>." },
			{ "unmark", {}, { "name!" }, {}, "Takes a mark off." },
			{ "gauge", { "add!" }, { "name!" }, {}, "Fills a gauge, or spends it with a negative number." },
			{ "boon", { "amount!", "seconds!", "stacks" }, { "stat!" }, {}, "Raises one of your stats for a while." },
			{ "barrier", { "amount!", "seconds!" }, {}, {}, "Takes this much damage for you." },
			// The game does the rest.
			{ "damage", { "amount!" }, { "element" }, {}, "Deals damage: physical, fire, frost, shock or poison." },
			{ "restore", { "amount!" }, { "what" }, {}, "Gives back health, stamina or magicka, or takes it with a negative number." },
			{ "launch", { "up", "away", "toward" }, {}, { "landing" }, "Throws an actor through the air, in feet per second. landing: with fall, the feet it fell." },
			{ "stagger", { "strength" }, {}, {}, "Makes an actor stumble, from 0 to 1." },
			{ "afflict", { "amount!", "seconds!" }, { "what!" }, {}, "Lowers a value of an actor for a while." },
			{ "sway", { "seconds!" }, { "what!" }, {}, "Paralyses, scares, calms or enrages an actor." },
			{ "dash", { "speed!", "up", "seconds" }, { "way" }, { "landing" }, "Throws you forward, back or up." },
			{ "blink", { "through" }, { "to!" }, {}, "Moves you at once: behind the target, to the spot, ahead, or trading places." },
			{ "cast", { "amount", "count", "spread", "height", "area", "seconds" }, { "form!", "from", "to" }, {}, "Casts one of Skyrim's spells from anywhere to anywhere." },
			{ "shoot", { "count", "spread", "height", "part" }, { "from", "to" }, {}, "Shoots arrows from anywhere to anywhere. part: percent of a normal shot." },
			{ "staff", { "count", "spread", "height" }, { "from", "to" }, {}, "Fires the staff in your hand from anywhere, without using its charge." },
			{ "burst", { "size" }, { "form!" }, {}, "Shows an explosion that does nothing by itself." },
			{ "glow", { "seconds!" }, { "form!" }, {}, "Shows an effect on an actor." },
			{ "sound", {}, { "form!" }, {}, "Plays a sound." },
			{ "clutter", { "speed!", "spare", "up" }, { "way" }, { "struck" }, "Throws the loose things lying around. struck: for every enemy they hit, with weight." },
			{ "body", { "speed!", "up" }, {}, { "struck", "landing", "none" }, "Throws the nearest body. none: when there is none." },
			{ "drop", { "count", "height", "spread", "seconds", "speed" }, { "form!" }, { "landing" }, "Makes things fall from above. landing: where each one hits the ground." },
			{ "summon", { "seconds!", "count" }, { "form!" }, {}, "Calls a creature to your side." },
			{ "forget", {}, {}, {}, "Everyone stops fighting and looking for you." },
			{ "noise", { "loudness" }, {}, {}, "Enemies go and look there." },
			{ "disarm", { "speed" }, {}, {}, "Knocks the weapon out of a hand." },
			{ "strip", {}, {}, {}, "Makes one piece of armour fall off." },
			{ "gold", { "amount!" }, {}, { "paid" }, "Gives you gold, or takes it. paid: with gold, how much it was." },
			{ "eat", { "meals" }, {}, { "eaten" }, "Eats food you carry. eaten: with food, how many." },
			{ "remember", {}, {}, {}, "Keeps this moment: where you stand and how well you are." },
			{ "recall", {}, {}, { "none" }, "Goes back to that moment. none: when there is none." },
			{ "resize", { "size!", "seconds!" }, {}, {}, "Makes an actor smaller or bigger." },
			{ "slowtime", { "speed!", "seconds!" }, {}, {}, "Slows the world down to this percent." },
			{ "wear", { "seconds!" }, { "form!" }, {}, "Puts something on an actor's head." },
			{ "soul", { "bonus" }, {}, {}, "Puts the target's soul into a soul gem in your stash." },
			{ "slay", {}, {}, {}, "Kills an actor." },
			{ "ready", {}, {}, {}, "Ends this skill's cooldown." },
			{ "say", {}, { "text!" }, {}, "Shows a line of text." }
		};
		return verbs;
	}

	const std::vector<std::string>& MomentNames()
	{
		static const std::vector<std::string> names{
			"use", "release",                      // casting it, and letting go of the button
			"swing", "hit", "kill", "land",        // an attack: when it starts, for each enemy it hits or kills, and where an arrow lands
			"bash", "block", "hurt",               // "target" is who did it
			"landing", "second", "moment",         // you fell; every second; four times a second
			"eat", "sneak", "jump",                // you ate, crouched or jumped
			"slain", "death"                       // an enemy fell to you, by whatever means; a blow that would have killed you
		};
		return names;
	}

	const std::vector<std::string>& Traits()
	{
		static const std::vector<std::string> names{
			"health", "healthMax", "healthPart", "stamina", "staminaMax", "staminaPart", "magicka", "magickaMax", "magickaPart",  // parts are percent
			"level", "armour", "weight", "size", "speed", "distance", "above",  // weight of what is worn; feet away from you; feet you stand above it
			"attacking", "heavyAttack", "blocking", "casting", "sneaking", "sprinting", "air", "water", "down", "staggered", "dead", "combat",
			"human", "animal", "undead", "daedra", "dragon", "giant", "armoured", "burning", "slowed", "behind", "facing",  // behind: you stand behind it
			"burden", "burdenPart", "gold", "food", "arrows", "weapon", "hidden", "enemies", "fall", "sprint", "still", "drawn", "sinceBlock", "sinceShot", "sinceHurt"  // yours only
		};
		return names;
	}

	namespace
	{
		Steps ReadSteps(const Json& a_json);

		Formula ReadNumber(const Json& a_json, const std::string& a_name)
		{
			if (a_json.is_number())
				return Formula(a_json.get<double>());
			if (a_json.is_boolean())
				return Formula(a_json.get<bool>() ? 1.0 : 0.0);
			if (a_json.is_string())
				return Formula(std::string_view(a_json.get_ref<const std::string&>()));
			throw std::runtime_error("'" + a_name + "' must be a number or a formula");
		}

		/// Whether this list has the name, with or without its "!".
		bool Has(const std::vector<std::string>& a_list, const std::string& a_name) { return Contains(a_list, a_name) || Contains(a_list, a_name + "!"); }

		Step ReadStep(const Json& a_json)
		{
			if (!a_json.is_object() || !a_json.contains("do") || !a_json["do"].is_string())
				throw std::runtime_error("every step needs a \"do\"");
			Step out;
			out.verb = a_json["do"].get<std::string>();
			const auto& all = Verbs();
			const auto  verb = std::find_if(all.begin(), all.end(), [&](const auto& v) { return v.id == out.verb; });
			if (verb == all.end())
				throw std::runtime_error("unknown step '" + out.verb + "'");
			const auto& any = AnyVerb();
			for (const auto& [name, value] : a_json.items()) {
				if (name == "do")
					continue;
				if (out.verb == "pick" && name == "options") {
					for (const auto& option : value)
						out.options.push_back(ReadSteps(option.is_array() ? option : Json::array({ option })));
				} else if (Has(verb->steps, name)) {
					out.then[name] = ReadSteps(value);
				} else if (Has(verb->words, name) || Has(any.words, name)) {
					if (!value.is_string())
						throw std::runtime_error("'" + name + "' must be a text");
					out.words[name] = value.get<std::string>();
				} else if (Has(verb->numbers, name) || Has(any.numbers, name)) {
					out.numbers[name] = ReadNumber(value, name);
				} else {
					throw std::runtime_error("'" + out.verb + "' has no '" + name + "'");
				}
			}
			const auto needs = [&](const std::vector<std::string>& a_list, const auto& a_given) {
				for (const auto& each : a_list)
					if (each.back() == '!' && !a_given.contains(each.substr(0, each.size() - 1)))
						throw std::runtime_error("'" + out.verb + "' needs '" + each.substr(0, each.size() - 1) + "'");
			};
			needs(verb->numbers, out.numbers);
			needs(verb->words, out.words);
			needs(verb->steps, out.then);
			if (out.verb == "pick" && out.options.empty())
				throw std::runtime_error("'pick' needs 'options'");
			return out;
		}

		Steps ReadSteps(const Json& a_json)
		{
			if (!a_json.is_array())
				throw std::runtime_error("steps must be a list");
			auto out = std::make_shared<std::vector<Step>>();
			for (const auto& step : a_json)
				out->push_back(ReadStep(step));
			return out;
		}

		void ForEachStep(const Steps& a_steps, const std::function<void(const Step&)>& a_work)
		{
			if (!a_steps)
				return;
			for (const auto& step : *a_steps) {
				a_work(step);
				for (const auto& [name, steps] : step.then)
					ForEachStep(steps, a_work);
				for (const auto& steps : step.options)
					ForEachStep(steps, a_work);
			}
		}
	}

	const std::vector<std::string>& SceneNames()
	{
		static const std::vector<std::string> names{ "damage", "area", "projectiles", "level", "cost", "hit", "heavy", "left", "i", "found", "fall", "weight", "gold", "food", "taken", "melee", "magic", "blow", "slam", "reserve" };
		return names;
	}

	const std::map<std::string, std::vector<std::string>>& WordChoices()
	{
		static const std::map<std::string, std::vector<std::string>> choices{
			{ "each", { "near", "front", "others", "corpses" } }, { "on", { "target", "self" } }, { "at", { "self", "target", "aim", "ahead", "above", "behind" } },
			{ "element", { "physical", "fire", "frost", "shock", "poison" } }, { "what", { "health", "stamina", "magicka", "resource", "armour", "speed", "damage", "attackSpeed", "fireResist", "frostResist", "shockResist", "poisonResist", "magicResist", "paralysis", "fear", "calm", "rage" } },
			{ "from", { "self", "target", "spot", "above", "behind" } }, { "to", { "aim", "target", "spot", "self", "behind", "ahead", "swap", "away", "near" } },
			{ "way", { "forward", "back", "up", "move", "aim", "target", "spot" } }
		};
		return choices;
	}

	Moments ReadMoments(const Json& a_json)
	{
		Moments out;
		for (const auto& name : MomentNames())
			if (const auto it = a_json.find(name); it != a_json.end())
				out[name] = ReadSteps(*it);
		return out;
	}

	void Walk(const Moments& a_moments, const std::function<void(const Step&)>& a_look)
	{
		for (const auto& [name, steps] : a_moments)
			ForEachStep(steps, a_look);
	}

	void Learn(const Moments& a_moments, Vocabulary& a_out)
	{
		for (const auto& [moment, steps] : a_moments)
			ForEachStep(steps, [&](const Step& a_step) {
				if (a_step.verb == "mark")
					a_out.marks.insert(a_step.words.at("name"));
				if (a_step.verb == "let")
					a_out.lets.insert(a_step.words.at("name"));
			});
	}

	std::string CheckMoments(const Moments& a_moments, const Vocabulary& a_known)
	{
		std::string problem;
		const auto  known = [&](const std::string& a_name) {
			const auto dot = a_name.find('.');
			if (dot == std::string::npos)
				return Contains(SceneNames(), a_name) || a_known.gauges.contains(a_name);
			const auto part = a_name.substr(0, dot), name = a_name.substr(dot + 1);
			if (part == "self" || part == "target")
				return Contains(Traits(), name) || a_known.marks.contains(name);
			return (part == "v" && a_known.values.contains(name)) || (part == "let" && a_known.lets.contains(name));
		};
		for (const auto& entry : a_moments)
			ForEachStep(entry.second, [&](const Step& a_step) {
				const auto fail = [&](const std::string& a_what) {
					if (problem.empty())
						problem = entry.first + ": " + a_step.verb + ": " + a_what;
				};
				for (const auto& [id, formula] : a_step.numbers)
					for (const auto& name : formula.Names())
						if (!known(name))
							fail("unknown name '" + name + "' in " + id);
				for (const auto& [id, word] : a_step.words) {
					const auto choices = WordChoices().find(id);
					if (choices != WordChoices().end() && !Contains(choices->second, word) && !(id == "each" && word.starts_with("marked:") && a_known.marks.contains(word.substr(7))))
						fail("unknown " + id + " '" + word + "'");
				}
				if (a_step.verb == "gauge" && !a_known.gauges.contains(a_step.words.at("name")))
					fail("unknown gauge '" + a_step.words.at("name") + "'");
				if (a_step.verb == "unmark" && !a_known.marks.contains(a_step.words.at("name")))
					fail("nothing puts on the mark '" + a_step.words.at("name") + "'");
				if (a_step.verb == "boon" && !a_known.stats.contains(a_step.words.at("stat")))
					fail("unknown stat '" + a_step.words.at("stat") + "'");
			});
		return problem;
	}

	// ---- Running them ---------------------------------------------------------------------------

	void Runner::SetGauges(std::vector<Gauge> a_gauges) { _gauges = std::move(a_gauges); }

	void Runner::Later(double a_seconds, std::function<void()> a_work)
	{
		_world.After(a_seconds, [this, life = _life, work = std::move(a_work)] {
			if (life == _life)
				work();
		});
	}

	double Runner::Work(const Formula& a_formula, const Scene& a_scene) const
	{
		const auto look = [&](const std::string& a_name) -> double {
			if (const auto it = a_scene.numbers.find(a_name); it != a_scene.numbers.end())
				return it->second;
			const auto dot = a_name.find('.');
			if (dot != std::string::npos) {
				const auto part = a_name.substr(0, dot), name = a_name.substr(dot + 1);
				if (part == "v") {
					const auto it = a_scene.values ? a_scene.values->find(name) : std::map<std::string, double>::const_iterator{};
					return a_scene.values && it != a_scene.values->end() ? it->second : 0;
				}
				if (part == "let")
					return 0;
				const Who who = part == "self" ? World::kPlayer : a_scene.target;
				return !who ? 0 : Contains(Traits(), name) ? _world.Trait(who, name) : Marks(who, name);
			}
			if (a_scene.skill) {
				if (a_name == "level")
					return a_scene.skill->level;
				if (const auto it = a_scene.skill->stats.find(a_name); it != a_scene.skill->stats.end())
					return it->second;
			}
			return GetGauge(a_name);
		};
		return a_formula(look, [this] { return _world.Roll(); });
	}

	void Runner::Run(const Steps& a_steps, Scene a_scene)
	{
		if (!a_steps || _depth > 12)
			return;
		++_depth;
		for (const auto& step : *a_steps)
			Perform(a_steps, step, a_scene, false);
		--_depth;
	}

	void Runner::Moment(const std::string& a_moment, const Scene& a_scene)
	{
		if (!a_scene.skill || !a_scene.skill->skill)
			return;
		const auto run = [&](const Moments& a_moments, const std::map<std::string, double>& a_values) {
			const auto it = a_moments.find(a_moment);
			if (it == a_moments.end())
				return;
			Scene scene = a_scene;
			scene.values = &a_values;
			scene.keep = a_scene.skill;
			Run(it->second, std::move(scene));
		};
		run(a_scene.skill->skill->moments, a_scene.skill->skill->values);
		for (const auto& support : a_scene.skill->helpers)
			run(support.support->moments, support.values);
	}

	void Runner::Perform(const Steps& a_list, const Step& a_step, Scene& a_scene, bool a_now)
	{
		const auto number = [&](const char* a_id, double a_default) {
			const auto it = a_step.numbers.find(a_id);
			return it == a_step.numbers.end() ? a_default : Work(it->second, a_scene);
		};
		if (!a_now) {
			const double after = number("after", 0), every = number("every", 0);
			const int    times = std::clamp(static_cast<int>(std::lround(number("times", 1))), 0, 100);
			for (int i = 0; i < times; ++i) {
				const double wait = after + i * every;
				if (wait <= 0) {
					if (times > 1)
						a_scene.numbers["i"] = i;
					Perform(a_list, a_step, a_scene, true);
				} else {
					Later(wait, [this, a_list, step = &a_step, scene = a_scene, i, times]() mutable {
						if (times > 1)
							scene.numbers["i"] = i;
						Perform(a_list, *step, scene, true);
					});
				}
			}
			return;
		}
		const auto wanted = [&](const Scene& a_in) {
			if (_rehearsing)
				return true;
			const auto condition = a_step.numbers.find("if");
			if (condition != a_step.numbers.end() && Work(condition->second, a_in) == 0)
				return false;
			const auto chance = a_step.numbers.find("chance");
			return chance == a_step.numbers.end() || _world.Roll() * 100 < Work(chance->second, a_in);
		};
		const auto at = a_step.words.find("at");
		const auto each = a_step.words.find("each");
		if (each == a_step.words.end()) {
			if (at == a_step.words.end()) {
				if (wanted(a_scene))
					Do(a_list, a_step, a_scene);
				return;
			}
			Scene scene = a_scene;
			scene.spot = _world.Place(a_scene, at->second, number("distance", 0));
			if (wanted(scene))
				Do(a_list, a_step, scene);
			return;
		}
		Scene scene = a_scene;
		if (at != a_step.words.end())
			scene.spot = _world.Place(a_scene, at->second, number("distance", 0));
		const double     range = number("range", 10);
		std::vector<Who> found;
		if (each->second.starts_with("marked:")) {
			for (const auto& [key, mark] : _marks)
				if (key.second == each->second.substr(7) && mark.until > _world.Now() && _world.Trait(key.first, "dead") == 0 && (!a_step.numbers.contains("range") || _world.Trait(key.first, "distance") <= range))
					found.push_back(key.first);
		} else {
			found = _world.Find(scene, each->second, range);
		}
		const auto most = static_cast<std::size_t>(std::max(0.0, number("most", 1000)));
		std::size_t done = 0;
		scene.numbers["found"] = static_cast<double>(found.size());
		for (const auto who : found) {
			if (done >= most)
				break;
			scene.target = who;
			if (!wanted(scene))
				continue;
			++done;
			Scene copy = scene;
			Do(a_list, a_step, copy);
		}
	}

	void Runner::Do(const Steps&, const Step& a_step, Scene& a_scene)
	{
		const auto number = [&](const char* a_id, double a_default) {
			const auto it = a_step.numbers.find(a_id);
			return it == a_step.numbers.end() ? a_default : Work(it->second, a_scene);
		};
		const auto& verb = a_step.verb;
		const auto  on = a_step.words.find("on");
		const Who   who = on != a_step.words.end() && on->second == "self" ? World::kPlayer : a_scene.target;
		if (verb == "all")
			return Run(a_step.then.at("steps"), a_scene);
		if (verb == "pick")
			return Run(a_step.options[std::min(a_step.options.size() - 1, static_cast<std::size_t>(_world.Roll() * static_cast<double>(a_step.options.size())))], a_scene);
		if (verb == "let") {
			a_scene.numbers["let." + a_step.words.at("name")] = number("value", 0);
			return;
		}
		if (verb == "mark")
			return who ? Mark(who, a_step.words.at("name"), number("add", 1), number("seconds", 0), number("stacks", 1000)) : void();
		if (verb == "unmark") {
			_marks.erase({ who, a_step.words.at("name") });
			return;
		}
		if (verb == "gauge")
			return AddGauge(a_step.words.at("name"), number("add", 0));
		if (verb == "boon")
			return Boon(a_scene.skill && a_scene.skill->skill ? a_scene.skill->skill->id : "", a_step.words.at("stat"), number("amount", 0), number("seconds", 0), number("stacks", 1));
		if (verb == "barrier") {
			_barrier = std::max(Barrier(), number("amount", 0));
			_barrierUntil = _world.Now() + number("seconds", 0);
			return _world.Changed();
		}
		Deed deed{ &a_step, {} };
		for (const auto& [id, formula] : a_step.numbers)
			if (!Contains(AnyVerb().numbers, id))
				deed.numbers[id] = Work(formula, a_scene);
		for (const char* id : { "range", "distance" })
			if (const auto it = a_step.numbers.find(id); it != a_step.numbers.end())
				deed.numbers[id] = Work(it->second, a_scene);
		if (who == a_scene.target)
			return _world.Act(a_scene, deed);
		Scene scene = a_scene;
		scene.target = who;
		_world.Act(scene, deed);
	}

	void Runner::Tick()
	{
		const double now = _world.Now(), passed = now - std::exchange(_lastTick, now);
		bool         changed = false;
		for (const auto& gauge : _gauges) {
			const auto it = _levels.find(gauge.id);
			if (it == _levels.end() || it->second.count <= 0 || now < it->second.until || gauge.decay <= 0)
				continue;
			const double before = it->second.count;
			it->second.count = std::max(0.0, before - gauge.decay * std::max(0.0, passed));
			changed |= std::floor(before) != std::floor(it->second.count) || it->second.count == 0;
		}
		for (auto& [key, list] : _boons)
			changed |= std::erase_if(list, [&](const auto& b) { return b.until <= now; }) > 0;
		std::erase_if(_marks, [&](const auto& m) { return m.second.until <= now; });
		if (_barrier > 0 && now >= _barrierUntil) {
			_barrier = 0;
			changed = true;
		}
		if (changed)
			_world.Changed();
	}

	void Runner::Clear()
	{
		++_life;
		_levels.clear();
		_marks.clear();
		_boons.clear();
		_barrier = _barrierUntil = 0;
		_lastTick = _world.Now();
	}

	void Runner::Mark(Who a_who, const std::string& a_name, double a_add, double a_seconds, double a_most)
	{
		auto& mark = _marks[{ a_who, a_name }];
		if (mark.until <= _world.Now())
			mark.count = 0;
		mark.count = std::clamp(mark.count + a_add, 0.0, std::max(0.0, a_most));
		mark.until = _world.Now() + a_seconds;
	}

	double Runner::Marks(Who a_who, const std::string& a_name) const
	{
		const auto it = _marks.find({ a_who, a_name });
		return it == _marks.end() || it->second.until <= _world.Now() ? 0 : it->second.count;
	}

	void Runner::AddGauge(const std::string& a_id, double a_amount)
	{
		const auto gauge = std::find_if(_gauges.begin(), _gauges.end(), [&](const auto& g) { return g.id == a_id; });
		if (gauge == _gauges.end() || !gauge->enabled)
			return;
		auto&        level = _levels[a_id];
		const double before = level.count;
		level.count = std::clamp(before + a_amount, 0.0, gauge->max);
		if (a_amount > 0)
			level.until = _world.Now() + gauge->keep;
		if (level.count != before)
			_world.Changed();
	}

	double Runner::GetGauge(const std::string& a_id) const
	{
		const auto it = _levels.find(a_id);
		return it == _levels.end() ? 0 : it->second.count;
	}

	void Runner::Boon(const std::string& a_source, const std::string& a_stat, double a_amount, double a_seconds, double a_most)
	{
		auto& list = _boons[{ a_source, a_stat }];
		// At the limit, a new one takes the place of the one that would run out first.
		if (list.size() >= static_cast<std::size_t>(std::max(1.0, a_most)))
			list.erase(std::min_element(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.until < b.until; }));
		list.push_back({ a_amount, _world.Now() + a_seconds });
		_world.Changed();
	}

	std::map<std::string, double> Runner::Stats() const
	{
		std::map<std::string, double> out;
		for (const auto& [key, list] : _boons)
			for (const auto& boon : list)
				out[key.second] += boon.amount;
		for (const auto& gauge : _gauges)
			for (const auto& [stat, amount] : gauge.each)
				if (const double level = std::floor(GetGauge(gauge.id)); level > 0)
					out[stat] += amount * level;
		return out;
	}

	double Runner::Barrier() const { return _world.Now() < _barrierUntil ? _barrier : 0; }

	double Runner::UseBarrier(double a_damage)
	{
		const double used = std::min(Barrier(), a_damage);
		_barrier -= used;
		if (used > 0)
			_world.Changed();
		return used;
	}
}
