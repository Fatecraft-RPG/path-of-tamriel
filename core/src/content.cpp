#include "pot/content.h"

#include <algorithm>
#include <set>
#include <cmath>
#include <stdexcept>

namespace pot
{
	// ---- Settings -------------------------------------------------------------------------------

	void Settings::LoadSchema(const Json& a_schema, Problems& a_problems)
	{
		_groups.clear();
		_entries.clear();
		_index.clear();
		for (const auto& group : a_schema.value("groups", Json::array())) {
			Group g{ Get<std::string>(group, "id", ""), Get<std::string>(group, "label", ""), Get<std::string>(group, "help", ""), Get(group, "personal", false) };
			for (const auto& item : group.value("settings", Json::array())) {
				Entry e;
				e.id = Get<std::string>(item, "id", "");
				e.group = g.id;
				e.type = Get<std::string>(item, "type", "");
				e.label = Get<std::string>(item, "label", e.id);
				e.help = Get<std::string>(item, "help", "");
				e.min = Get(item, "min", 0.0);
				e.max = Get(item, "max", 0.0);
				e.step = Get(item, "step", 1.0);
				e.options = Get(item, "options", std::vector<std::string>{});
				e.advanced = Get(item, "advanced", false);
				e.restart = Get(item, "restart", false);
				e.def = item.value("default", Json());
				Json              checked;
				const std::string error = Check(e, e.def, checked);
				if (e.id.empty() || !error.empty()) {
					a_problems.push_back({ "settings.jsonc: " + e.id, error.empty() ? "a setting needs an id" : error });
					continue;
				}
				_index[e.id] = _entries.size();
				_entries.push_back(std::move(e));
			}
			_groups.push_back(std::move(g));
		}
	}

	void Settings::LoadUser(const Json& a_user, Problems& a_problems)
	{
		_user.clear();
		if (!a_user.is_object())
			return;
		for (const auto& [id, value] : a_user.items()) {
			const auto error = Set(id, value);
			if (!error.empty())
				a_problems.push_back({ "user/settings.json: " + id, error });
		}
	}

	const Settings::Entry* Settings::Find(std::string_view a_id) const
	{
		const auto it = _index.find(a_id);
		return it == _index.end() ? nullptr : &_entries[it->second];
	}

	const Json& Settings::Value(std::string_view a_id) const
	{
		if (const auto it = _user.find(a_id); it != _user.end())
			return it->second;
		const auto* entry = Find(a_id);
		if (!entry)
			throw std::logic_error("unknown setting " + std::string(a_id));
		return entry->def;
	}

	double      Settings::Num(std::string_view a_id) const { return Value(a_id).get<double>(); }
	int         Settings::Int(std::string_view a_id) const { return static_cast<int>(std::lround(Num(a_id))); }
	bool        Settings::Flag(std::string_view a_id) const { return Value(a_id).get<bool>(); }
	std::string Settings::Text(std::string_view a_id) const { return Value(a_id).get<std::string>(); }

	std::string Settings::Check(const Entry& a_entry, const Json& a_value, Json& a_out)
	{
		if (a_entry.type == "toggle") {
			if (!a_value.is_boolean())
				return "must be true or false";
			a_out = a_value;
			return {};
		}
		if (a_entry.type == "number" || a_entry.type == "integer" || a_entry.type == "key") {
			if (!a_value.is_number())
				return "must be a number";
			double v = a_value.get<double>();
			if (!std::isfinite(v))
				return "must be a number";
			if (a_entry.type != "number")
				v = std::round(v);
			if (a_entry.max > a_entry.min && (v < a_entry.min || v > a_entry.max))
				return "must be between " + FormatNumber(a_entry.min) + " and " + FormatNumber(a_entry.max);
			a_out = v;
			return {};
		}
		if (a_entry.type == "choice") {
			if (!a_value.is_string() || !Contains(a_entry.options, a_value.get<std::string>()))
				return "must be one of the listed options";
			a_out = a_value;
			return {};
		}
		if (a_entry.type == "text" || a_entry.type == "color") {
			if (!a_value.is_string())
				return "must be text";
			a_out = a_value;
			return {};
		}
		return "unknown setting type '" + a_entry.type + "'";
	}

	std::string Settings::Set(std::string_view a_id, const Json& a_value)
	{
		const auto* entry = Find(a_id);
		if (!entry)
			return "there is no setting with this name";
		Json       checked;
		const auto error = Check(*entry, a_value, checked);
		if (!error.empty())
			return error;
		if (checked == entry->def)
			_user.erase(std::string(a_id));
		else
			_user[std::string(a_id)] = checked;
		return {};
	}

	void Settings::Reset(std::string_view a_id)
	{
		_user.erase(std::string(a_id));
	}

	Json Settings::ToUser() const
	{
		Json out = Json::object();
		for (const auto& [id, value] : _user)
			out[id] = value;
		return out;
	}

	Json Settings::Describe() const
	{
		Json groups = Json::array();
		for (const auto& g : _groups) {
			Json entries = Json::array();
			for (const auto& e : _entries) {
				if (e.group != g.id)
					continue;
				entries.push_back({ { "id", e.id }, { "type", e.type }, { "label", e.label }, { "help", e.help }, { "min", e.min },
					{ "max", e.max }, { "step", e.step }, { "options", e.options }, { "advanced", e.advanced },
					{ "restart", e.restart }, { "default", e.def }, { "value", Value(e.id) }, { "changed", _user.contains(e.id) } });
			}
			groups.push_back({ { "id", g.id }, { "label", g.label }, { "help", g.help }, { "personal", g.personal }, { "settings", entries } });
		}
		return groups;
	}

	// ---- Content --------------------------------------------------------------------------------

	namespace
	{
		using Strings = std::vector<std::string>;

		class Loader
		{
		public:
			Loader(const std::filesystem::path& a_root, const Json& a_user, Problems& a_problems) :
				_root(a_root), _problems(a_problems)
			{
				std::error_code                    ec;
				std::vector<std::filesystem::path> files;
				for (const auto& entry : std::filesystem::directory_iterator(a_root / "addons", ec)) {
					const auto ext = entry.path().extension();
					if (ext == ".json" || ext == ".jsonc")
						files.push_back(entry.path());
				}
				std::sort(files.begin(), files.end());
				for (const auto& path : files)
					_patches.emplace_back("addons/" + path.filename().string(), Read(path));
				_patches.emplace_back("user/overrides.json", a_user);
			}

			Json Read(const std::filesystem::path& a_path)
			{
				const auto name = std::filesystem::relative(a_path, _root).generic_string();
				const auto text = ReadFile(a_path);
				if (!text) {
					_problems.push_back({ name, "the file is missing" });
					return Json::object();
				}
				try {
					return ParseJsonc(*text);
				} catch (const std::exception& e) {
					_problems.push_back({ name, e.what() });
					return Json::object();
				}
			}

			/// The entries of one table, with add-ons and the player's changes merged in by id.
			std::vector<Json> Entries(const std::string& a_file, const std::string& a_table)
			{
				std::vector<Json> out;
				// A name that ends in / is a folder: its files are read in order of name.
				std::vector<std::filesystem::path> files{ _root / "content" / a_file };
				if (a_file.ends_with('/')) {
					files.clear();
					std::error_code ignored;
					for (const auto& file : std::filesystem::directory_iterator(_root / "content" / a_file, ignored))
						if (file.path().extension() == ".jsonc")
							files.push_back(file.path());
					std::sort(files.begin(), files.end());
				}
				std::set<std::string> ids;
				for (const auto& file : files) {
					const Json doc = Read(file);
					for (const auto& entry : doc.value(a_table, Json::array())) {
						const auto id = Get<std::string>(entry, "id", "");
						if (id.empty())
							_problems.push_back({ file.filename().string(), "an entry in '" + a_table + "' has no id" });
						else if (!ids.insert(id).second)
							_problems.push_back({ file.filename().string(), "there are two entries called '" + id + "' in '" + a_table + "'" });
						else
							out.push_back(entry);
					}
				}
				for (const auto& [name, patch] : _patches) {
					if (!patch.is_object() || !patch.contains(a_table))
						continue;
					const auto& changes = patch[a_table];
					if (!changes.is_object()) {
						_problems.push_back({ name, "'" + a_table + "' must list changes by id" });
						continue;
					}
					for (const auto& [id, change] : changes.items()) {
						auto it = std::find_if(out.begin(), out.end(), [&id = id](const Json& e) { return e["id"] == id; });
						if (it == out.end())
							it = out.insert(out.end(), change);
						else
							it->merge_patch(change);
						// The id is what saves refer to, so a change can never rename it.
						if (it->is_object())
							(*it)["id"] = id;
					}
				}
				return out;
			}

			void Report(const std::string& a_where, const std::string& a_message) { _problems.push_back({ a_where, a_message }); }

		private:
			std::filesystem::path                     _root;
			Problems&                                 _problems;
			std::vector<std::pair<std::string, Json>> _patches;
		};

		std::string Text(const Json& a_json, const char* a_key) { return Get<std::string>(a_json, a_key, ""); }
		Strings     List(const Json& a_json, const char* a_key) { return Get(a_json, a_key, Strings{}); }
	}

	Content Content::Load(const std::filesystem::path& a_root, const Json& a_userOverrides, Problems& a_problems)
	{
		Content c;
		Loader  load(a_root, a_userOverrides, a_problems);

		const auto read = [&](const char* a_file, const char* a_table, auto&& a_parse) {
			auto entries = load.Entries(a_file, a_table);
			for (const auto& e : entries) {
				const auto where = std::string(a_table) + "/" + Text(e, "id");
				try {
					const std::string error = a_parse(e);
					if (!error.empty())
						load.Report(where, error);
				} catch (const std::exception& ex) {
					load.Report(where, ex.what());
				}
			}
			c.raw[a_table] = std::move(entries);
		};

		for (int i = 0; i < kTierCount; ++i)
			c.tiers[i] = { i, "Tier " + std::to_string(i), (kWorstTier - i) * 10, (kWorstTier - i) * 10 + 9, i, std::min(kWorstTier, i + 4) };
		read("tiers.jsonc", "tiers", [&](const Json& e) -> std::string {
			const int tier = Get(e, "tier", -1);
			if (tier < 0 || tier > kWorstTier)
				return "tier must be 0 to 9";
			auto& t = c.tiers[tier];
			t.name = Get(e, "name", t.name);
			t.levelMin = Get(e, "levelMin", t.levelMin);
			t.levelMax = Get(e, "levelMax", t.levelMax);
			t.windowBest = std::clamp(Get(e, "windowBest", t.windowBest), 0, kWorstTier);
			t.windowWorst = std::clamp(Get(e, "windowWorst", t.windowWorst), 0, kWorstTier);
			return t.windowBest > t.windowWorst ? "windowBest must be the smaller number" : "";
		});

		read("item-classes.jsonc", "classes", [&](const Json& e) -> std::string {
			ItemClass x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.group = Text(e, "group");
			x.hand = Text(e, "hand");
			x.craftSkill = Get<std::string>(e, "craftSkill", "Smithing");
			x.useSkill = Text(e, "useSkill");
			x.basic = Text(e, "basic");
			x.tags = List(e, "tags");
			x.dropWeight = Get(e, "dropWeight", 1.0);
			x.anyTier = Get(e, "anyTier", false);
			if (!Contains({ "weapon", "offhand", "armour", "jewellery" }, x.group))
				return "group must be weapon, offhand, armour or jewellery";
			c.classes.Add(std::move(x));
			return "";
		});

		read("stats.jsonc", "stats", [&](const Json& e) -> std::string {
			Stat x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.text = Get<std::string>(e, "text", "{0} " + x.name);
			x.apply = Get<std::string>(e, "apply", "engine");
			x.actorValue = Text(e, "actorValue");
			x.element = Text(e, "element");
			x.scale = Get(e, "scale", 1.0);
			if (x.apply == "actorValue" && x.actorValue.empty())
				return "apply 'actorValue' needs an actorValue";
			c.stats.Add(std::move(x));
			return "";
		});

		read("modifiers.jsonc", "modifiers", [&](const Json& e) -> std::string {
			Modifier x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.stat = Text(e, "stat");
			x.exclusive = Text(e, "exclusive");
			const auto side = Text(e, "side");
			x.prefix = side == "prefix";
			x.classes = List(e, "classes");
			x.groups = List(e, "groups");
			x.tags = List(e, "tags");
			x.weight = Get(e, "weight", 100.0);
			x.step = Get(e, "step", 1.0);
			x.dropOnly = Get(e, "dropOnly", false);
			x.enabled = Get(e, "enabled", true);
			if (side != "prefix" && side != "suffix")
				return "side must be prefix or suffix";
			if (!c.stats.Find(x.stat))
				return "unknown stat '" + x.stat + "'";
			if (x.classes.empty() && x.groups.empty())
				return "needs classes or groups, or it could never appear";
			for (const auto& cls : x.classes)
				if (!c.classes.Find(cls))
					return "unknown item class '" + cls + "'";
			if (x.step <= 0)
				return "step must be above 0";
			// "tiers" is either a list of [min, max] from tier 9 to 0, or an object by tier number.
			const auto tiers = e.value("tiers", Json());
			int        found = 0;
			const auto put = [&](int a_tier, const Json& a_range) {
				if (a_range.is_array() && a_range.size() == 2) {
					const Range r{ a_range[0].get<double>(), a_range[1].get<double>() };
					if (r.min <= r.max) {
						x.tiers[a_tier] = r;
						++found;
					}
				}
			};
			if (tiers.is_array()) {
				for (int i = 0; i < static_cast<int>(tiers.size()) && i < kTierCount; ++i)
					put(kWorstTier - i, tiers[i]);
			} else if (tiers.is_object()) {
				for (const auto& [key, range] : tiers.items())
					if (key.size() == 1 && key[0] >= '0' && key[0] <= '9')
						put(key[0] - '0', range);
			}
			if (found == 0)
				return "needs at least one tier as [min, max]";
			c.modifiers.Add(std::move(x));
			return "";
		});

		const Strings actions{ "to-magic", "add-magic", "to-rare", "normal-to-rare", "add-rare", "clear", "socket", "reroll-magic", "swap", "remove", "reroll-values", "final" };
		read("currencies.jsonc", "currencies", [&](const Json& e) -> std::string {
			Currency x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.side = Text(e, "side");
			x.action = Text(e, "action");
			x.craftSkill = Get<std::string>(e, "craftSkill", "Alchemy");
			x.description = Text(e, "description");
			x.tiered = Get(e, "tiered", true);
			x.enabled = Get(e, "enabled", true);
			x.dropWeight = Get(e, "dropWeight", 0.0);
			if (!Contains(actions, x.action))
				return "unknown action '" + x.action + "'";
			c.currencies.Add(std::move(x));
			return "";
		});

		read("augments.jsonc", "augments", [&](const Json& e) -> std::string {
			Augment x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.enabled = Get(e, "enabled", true);
			x.dropWeight = Get(e, "dropWeight", 100.0);
			const auto effects = e.value("effects", Json::object());
			for (const auto& [group, effect] : effects.items()) {
				Augment::Effect fx;
				fx.stat = Text(effect, "stat");
				if (!c.stats.Find(fx.stat))
					return "unknown stat '" + fx.stat + "'";
				const auto values = effect.value("values", std::vector<double>{});
				if (values.size() != kTierCount)
					return "values must list ten numbers, from tier 9 to tier 0";
				for (int i = 0; i < kTierCount; ++i)
					fx.values[kWorstTier - i] = values[i];
				x.effects[group] = std::move(fx);
			}
			c.augments.Add(std::move(x));
			return "";
		});

		read("supports.jsonc", "soulGems", [&](const Json& e) -> std::string {
			SoulGem x{ Text(e, "id"), Get<std::string>(e, "name", ""), Get(e, "grade", 0), Get(e, "dropWeight", 0.0) };
			if (x.grade < 1)
				return "grade must be 1 or more";
			c.soulGems.Add(std::move(x));
			return "";
		});

		int maxGrade = 0;
		for (const auto& gem : c.soulGems.All())
			maxGrade = std::max(maxGrade, gem.grade);
		read("supports.jsonc", "supports", [&](const Json& e) -> std::string {
			Support x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.description = Text(e, "description");
			x.needs = List(e, "needs");
			x.excludes = List(e, "excludes");
			x.enabled = Get(e, "enabled", true);
			x.dropWeight = Get(e, "dropWeight", 100.0);
			x.minGrade = Get(e, "minGrade", 1);
			for (const auto& effect : e.value("effects", Json::array())) {
				Support::Effect fx{ Text(effect, "stat"), Text(effect, "op"), Get(effect, "values", std::vector<double>{}) };
				if (!Contains({ "more", "add", "set" }, fx.op))
					return "op must be more, add or set";
				if (static_cast<int>(fx.values.size()) != maxGrade)
					return "each effect needs one value per soul gem grade (" + std::to_string(maxGrade) + ")";
				x.effects.push_back(std::move(fx));
			}
			x.values = Get(e, "values", x.values);
			for (const auto& [name, values] : x.values)
				if (static_cast<int>(values.size()) != maxGrade)
					return "'" + name + "' needs one value per soul gem grade (" + std::to_string(maxGrade) + ")";
			x.moments = ReadMoments(e);
			c.supports.Add(std::move(x));
			return "";
		});

		read("gauges.jsonc", "gauges", [&](const Json& e) -> std::string {
			Gauge x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.color = Get<std::string>(e, "color", "#c8b27a");
			x.max = Get(e, "max", 100.0);
			x.decay = Get(e, "decay", 0.0);
			x.keep = Get(e, "keep", 0.0);
			x.points = Get(e, "points", false);
			x.enabled = Get(e, "enabled", true);
			x.each = Get(e, "each", x.each);
			for (const auto& [stat, amount] : x.each)
				if (!c.stats.Find(stat))
					return "unknown stat '" + stat + "'";
			if (x.max <= 0)
				return "max must be above 0";
			c.gauges.Add(std::move(x));
			return "";
		});

		read("skills/", "skills", [&](const Json& e) -> std::string {
			Skill x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.description = Text(e, "description");
			x.status = Text(e, "status");
			x.tags = List(e, "tags");
			x.weapons = List(e, "weapons");
			x.requirement = Text(e, "requirement");
			x.resource = Get<std::string>(e, "resource", "magicka");
			x.form = Text(e, "form");
			x.slot = Text(e, "slot");
			x.cost = Get(e, "cost", 0.0);
			x.costGrowth = Get(e, "costGrowth", 0.0);
			x.cooldown = Get(e, "cooldown", 0.0);
			x.damage = Get(e, "damage", 0.0);
			x.damageGrowth = Get(e, "damageGrowth", 0.0);
			x.reserve = Get(e, "reserve", 0.0);
			x.area = Get(e, "area", 0.0);
			x.projectiles = Get(e, "projectiles", 0.0);
			x.dropWeight = Get(e, "dropWeight", 100.0);
			x.enabled = Get(e, "enabled", true);
			x.moments = ReadMoments(e);
			x.trigger = Get<std::string>(e, "trigger", "cast");
			x.values = Get(e, "values", x.values);
			x.spend = Get(e, "spend", x.spend);
			if (!Contains({ "magicka", "stamina", "health" }, x.resource))
				return "resource must be magicka, stamina or health";
			if (!Contains({ "cast", "hold", "swing", "shot", "block", "always" }, x.trigger))
				return "trigger must be cast, hold, swing, shot, block or always";
			if (x.trigger == "always" && !Contains(x.tags, "always-on"))
				x.tags.push_back("always-on");
			for (const auto& [gauge, amount] : x.spend)
				if (!c.gauges.Find(gauge))
					return "unknown gauge '" + gauge + "'";
			c.skills.Add(std::move(x));
			return "";
		});

		// Skills may use each other's marks, so their steps are checked once all of them are read.
		Vocabulary known;
		for (const auto& gauge : c.gauges.All())
			known.gauges.insert(gauge.id);
		for (const auto& stat : c.stats.All())
			known.stats.insert(stat.id);
		for (const auto& skill : c.skills.All())
			Learn(skill.moments, known);
		for (const auto& support : c.supports.All())
			Learn(support.moments, known);
		const auto check = [&](const char* a_table, const auto& a_entry) {
			known.values.clear();
			for (const auto& [name, value] : a_entry.values)
				known.values.insert(name);
			if (const auto problem = CheckMoments(a_entry.moments, known); !problem.empty())
				a_problems.push_back({ std::string(a_table) + "/" + a_entry.id, problem });
		};
		for (const auto& skill : c.skills.All())
			check("skills", skill);
		for (const auto& support : c.supports.All())
			check("supports", support);

		const Strings effects{ "nothing", "empower", "extra-modifier", "extra-socket", "scramble", "wither", "weaken" };
		read("final-craft.jsonc", "outcomes", [&](const Json& e) -> std::string {
			Outcome x{ Text(e, "id"), Get<std::string>(e, "name", ""), Text(e, "effect"), Text(e, "description"), Get(e, "weight", 0.0), Get(e, "amount", 0.0), Get(e, "uniques", true) };
			if (!Contains(effects, x.effect))
				return "unknown effect '" + x.effect + "'";
			c.outcomes.Add(std::move(x));
			return "";
		});

		const Strings categories{ "gear", "currency", "shard", "scrap", "tome", "soulgem", "augment", "gold" };
		read("loot.jsonc", "sources", [&](const Json& e) -> std::string {
			LootSource x;
			x.id = Text(e, "id");
			x.name = Get(e, "name", x.id);
			x.rollsMin = Get(e, "rollsMin", 0);
			x.rollsMax = Get(e, "rollsMax", 0);
			x.chance = Get(e, "chance", 100.0);
			x.rarityBonus = Get(e, "rarityBonus", 0.0);
			const auto weights = e.value("weights", Json::object());
			for (const auto& [category, weight] : weights.items()) {
				if (!Contains(categories, category))
					return "unknown loot category '" + category + "'";
				x.weights.emplace_back(category, weight.get<double>());
			}
			if (x.rollsMin > x.rollsMax)
				return "rollsMin is above rollsMax";
			c.lootSources.Add(std::move(x));
			return "";
		});

		c.names = load.Read(a_root / "content" / "names.jsonc");
		c.classification = load.Read(a_root / "content" / "classification.jsonc");
		c.editable = load.Read(a_root / "content" / "editable.jsonc");
		const auto strings = load.Read(a_root / "strings" / "en.jsonc");
		for (const auto& [id, text] : strings.items())
			if (text.is_string())
				c.strings[id] = text.get<std::string>();
		return c;
	}

	Json Content::Describe() const
	{
		Json out;
		for (const auto& [table, entries] : raw)
			out[table] = entries;
		// The screens list modifiers with their text for every tier, so they never format numbers themselves.
		Json texts = Json::object();
		for (const auto& m : modifiers.All()) {
			const auto* stat = stats.Find(m.stat);
			Json        byTier = Json::object();
			for (int tier = 0; tier < kTierCount; ++tier) {
				if (!m.tiers[tier])
					continue;
				const auto lo = FormatNumber(m.tiers[tier]->min), hi = FormatNumber(m.tiers[tier]->max);
				byTier[std::to_string(tier)] = Format(stat->text, { lo == hi ? lo : lo + "–" + hi });
			}
			texts[m.id] = byTier;
		}
		out["modifierTexts"] = texts;
		out["strings"] = strings;
		return out;
	}

	int Content::TierForLevel(int a_level) const
	{
		int best = kWorstTier;
		for (const auto& t : tiers)
			if (a_level >= t.levelMin)
				best = std::min(best, t.tier);
		return best;
	}

	std::string Content::String(std::string_view a_id) const
	{
		const auto it = strings.find(a_id);
		return it == strings.end() ? std::string(a_id) : it->second;
	}
}
