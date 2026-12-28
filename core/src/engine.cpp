#include "pot/engine.h"

#include <algorithm>
#include <cmath>

namespace pot
{
	namespace
	{
		/// A file name from what the player typed, so a filter name can never point outside its folder.
		std::string Slug(std::string_view a_text)
		{
			std::string out;
			for (const char ch : a_text) {
				if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
					out += ch;
				else if (ch >= 'A' && ch <= 'Z')
					out += static_cast<char>(ch - 'A' + 'a');
				else if (!out.empty() && out.back() != '-')
					out += '-';
			}
			while (!out.empty() && out.back() == '-')
				out.pop_back();
			return out.substr(0, 48);
		}

		Json Ok(Json a_extra = Json::object())
		{
			a_extra["ok"] = true;
			return a_extra;
		}

		std::uint64_t Uid(const Json& a_json, const char* a_key) { return Get<std::uint64_t>(a_json, a_key, 0); }
	}

	Engine::Engine(std::filesystem::path a_root) :
		_root(std::move(a_root))
	{
		Reload();
		NewGame(1);
	}

	// ---- Files ----------------------------------------------------------------------------------

	Json Engine::ReadUser(const std::string& a_file, Problems& a_problems) const
	{
		const auto text = ReadFile(_root / "user" / a_file);
		if (!text)
			return Json::object();
		try {
			auto json = ParseJsonc(*text);
			if (json.is_object())
				return json;
			a_problems.push_back({ "user/" + a_file, "must be an object" });
		} catch (const std::exception& e) {
			a_problems.push_back({ "user/" + a_file, e.what() });
		}
		return Json::object();
	}

	bool Engine::SaveUser(const std::string& a_file, const Json& a_json)
	{
		const auto path = _root / "user" / a_file;
		if (WriteFile(path, a_json.dump(1, '\t')))
			return true;
		if (_listener.log)
			_listener.log("could not write user/" + a_file);
		return false;
	}

	std::map<std::string, Json> Engine::ReadFolder(const std::string& a_folder, Problems& a_problems) const
	{
		std::map<std::string, Json> out;
		for (const bool own : { false, true }) {
			const auto      dir = own ? _root / "user" / a_folder : _root / a_folder;
			std::error_code ec;
			for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
				const auto ext = entry.path().extension();
				if (ext != ".json" && ext != ".jsonc")
					continue;
				const auto id = entry.path().stem().string();
				const auto text = ReadFile(entry.path());
				try {
					auto json = ParseJsonc(text.value_or(""));
					if (!json.is_object())
						throw std::runtime_error("must be an object");
					json["own"] = own;
					out[id] = std::move(json);
				} catch (const std::exception& e) {
					a_problems.push_back({ a_folder + "/" + id, e.what() });
				}
			}
		}
		return out;
	}

	void Engine::Reload()
	{
		_problems.clear();
		Problems problems;
		Settings settings;
		Json     schema = Json::object();
		if (const auto text = ReadFile(_root / "settings.jsonc")) {
			try {
				schema = ParseJsonc(*text);
			} catch (const std::exception& e) {
				problems.push_back({ "settings.jsonc", e.what() });
			}
		} else {
			problems.push_back({ "settings.jsonc", "the file is missing" });
		}
		settings.LoadSchema(schema, problems);
		settings.LoadUser(ReadUser("settings.json", problems), problems);
		_settings = std::move(settings);
		_overrides = ReadUser("overrides.json", problems);
		_problems = std::move(problems);
		LoadContent();
		LoadFilter();
		if (_listener.log)
			for (const auto& p : _problems)
				_listener.log(p.where + ": " + p.message);
	}

	void Engine::LoadContent()
	{
		_content = Content::Load(_root, _overrides, _problems);
		GetLoadouts().Normalise();
	}

	void Engine::LoadFilter()
	{
		const auto filters = ReadFolder("filters", _problems);
		const auto it = filters.find(_settings.Text("filter.active"));
		_filter = Filter::Parse(it == filters.end() ? Json::object() : it->second, _problems);
		if (it == filters.end())
			_problems.push_back({ "filters", "there is no filter called '" + _settings.Text("filter.active") + "', so everything is shown" });
	}

	// ---- Save -----------------------------------------------------------------------------------

	void Engine::NewGame(std::uint64_t a_seed)
	{
		_state = State();
		_state.craftRng.Seed(a_seed);
		_state.lootRng.Seed(a_seed ^ 0x9E3779B97F4A7C15ULL);
		_carried.clear();
		GetLoadouts().Normalise();
	}

	void Engine::LoadGame(const Json& a_save)
	{
		_state = State::FromJson(a_save);
		_carried.clear();
		GetLoadouts().Normalise();
	}

	std::uint64_t Engine::Register(Item a_item)
	{
		auto&      slot = _state.NewItem();
		const auto uid = slot.uid;
		slot = std::move(a_item);
		slot.uid = uid;
		if (const auto* cls = _content.classes.Find(slot.cls); cls && cls->HoldsSkills())
			slot.setups.resize(_state.loadouts.size());
		for (auto& setup : slot.setups)
			setup.supports.resize(slot.sockets.size());
		return uid;
	}

	std::uint64_t Engine::Register(Bundle a_bundle)
	{
		const auto uid = _state.nextUid++;
		_state.bundles[uid] = std::move(a_bundle);
		return uid;
	}

	std::uint64_t Engine::Adopt(const Base& a_base, int a_level, Rarity a_rarity)
	{
		const LootRoller roller(_content, _settings, _catalogue);
		Item             item = roller.Plain(a_base, _content.TierForLevel(a_level), a_level);
		if (a_rarity == Rarity::Unique)
			item.rarity = a_rarity;
		else
			roller.MakeRarity(item, a_rarity, _state.lootRng);
		return Register(std::move(item));
	}

	std::optional<Bundle> Engine::Collect(std::uint64_t a_uid)
	{
		const auto it = _state.bundles.find(a_uid);
		if (it == _state.bundles.end())
			return std::nullopt;
		auto bundle = std::move(it->second);
		_state.bundles.erase(it);
		_state.Add(bundle.key, bundle.count);
		return bundle;
	}

	void Engine::Forget(std::uint64_t a_uid)
	{
		_state.bundles.erase(a_uid);
		if (!_state.items.contains(a_uid))
			return;
		_state.items.erase(a_uid);
		_carried.erase(a_uid);
		GetLoadouts().Normalise();
	}

	std::vector<Drop> Engine::RollLoot(std::string_view a_source, int a_areaLevel, double a_rarityBonus)
	{
		const LootRoller roller(_content, _settings, _catalogue);
		auto             drops = roller.Roll(a_source, a_areaLevel, _state.lootRng, a_rarityBonus);
		for (auto& drop : drops) {
			if (drop.key.empty())
				drop.uid = drop.item.uid = Register(drop.item);
			else if (const auto kind = ParseKey(drop.key).kind; kind != "gold" && kind != "soulgem")
				drop.uid = Register(Bundle{ drop.key, drop.count });
		}
		return drops;
	}

	// ---- Views ----------------------------------------------------------------------------------

	Json Engine::ItemView(const Item& a_item) const
	{
		const auto* cls = _content.classes.Find(a_item.cls);
		const auto* base = _catalogue.Find(a_item.base);
		Json        mods = Json::array();
		for (const auto& roll : a_item.mods) {
			const auto* m = _content.modifiers.Find(roll.id);
			Json        view{ { "id", roll.id }, { "name", m ? m->name : roll.id }, { "text", ModText(roll, _content) }, { "tier", roll.tier }, { "side", !m || m->prefix ? "prefix" : "suffix" }, { "beyond", roll.beyond } };
			if (m && m->tiers[roll.tier])
				view["range"] = { m->tiers[roll.tier]->min, m->tiers[roll.tier]->max };
			mods.push_back(std::move(view));
		}
		Json sockets = Json::array();
		for (const auto& socket : a_item.sockets) {
			Json        view = Json::object();
			const auto* augment = _content.augments.Find(socket.augment);
			if (!socket.augment.empty()) {
				view = { { "augment", socket.augment }, { "tier", socket.tier }, { "name", augment ? augment->name : socket.augment }, { "text", "" } };
				if (augment && cls)
					if (const auto it = augment->effects.find(cls->group); it != augment->effects.end())
						view["text"] = Format(_content.stats.Find(it->second.stat)->text, { FormatNumber(it->second.values[static_cast<std::size_t>(socket.tier)]) });
			}
			sockets.push_back(std::move(view));
		}
		Json inUse = Json::array();
		for (std::size_t i = 0; i < _state.loadouts.size(); ++i)
			if (a_item.uid && (_state.loadouts[i].main == a_item.uid || _state.loadouts[i].off == a_item.uid))
				inUse.push_back(i);
		const auto*  outcome = _content.outcomes.Find(a_item.fate);
		const double needs = cls && !cls->useSkill.empty() ? Requirement(a_item, _settings) : 0;
		return { { "uid", a_item.uid }, { "name", DisplayName(a_item, _content) }, { "baseName", a_item.name }, { "base", a_item.base }, { "class", a_item.cls },
			{ "className", cls ? cls->name : a_item.cls }, { "group", cls ? cls->group : "" }, { "hand", cls ? cls->hand : "" }, { "tags", cls ? cls->tags : std::vector<std::string>{} },
			{ "tier", a_item.tier }, { "tierName", _content.tiers[static_cast<std::size_t>(a_item.tier)].name }, { "level", a_item.level }, { "rarity", ToString(a_item.rarity) },
			{ "locked", a_item.locked }, { "fate", outcome ? Json{ { "id", outcome->id }, { "name", outcome->name }, { "description", outcome->description } } : Json() },
			{ "temper", a_item.temper }, { "temperMax", _settings.Int("temper.steps") }, { "useSkill", cls ? cls->useSkill : "" }, { "requirement", needs },
			{ "usable", !cls || cls->useSkill.empty() || _character.Skill(cls->useSkill) + 1e-9 >= needs }, { "mods", mods }, { "perSide", SideLimit(a_item, _settings) },
			{ "sockets", sockets }, { "maxSockets", cls ? MaxSockets(*cls, _settings) : 0 }, { "setups", Json(a_item)["setups"] }, { "inUse", inUse }, { "stats", base ? base->stats : Json::object() } };
	}

	Json Engine::WalletEntry(const std::string& a_key) const
	{
		const auto key = ParseKey(a_key);
		Json       out{ { "key", a_key }, { "kind", key.kind }, { "id", key.id }, { "tier", key.tier }, { "name", KeyName(a_key, _content) }, { "count", _state.Count(a_key) } };
		if ((key.kind == "currency" || key.kind == "shard") && key.tier > 0)
			out["rate"] = MakeCrafter().CombineRate(a_key);
		return out;
	}

	Json Engine::LoadoutView() const
	{
		const Loadouts loadouts(_content, _settings, _state, _character);
		Json           out = Json::array();
		for (int i = 0; i < static_cast<int>(_state.loadouts.size()); ++i) {
			const auto& l = _state.loadouts[static_cast<std::size_t>(i)];
			Json        slots = Json::object();
			for (const char* slot : kSlots) {
				const auto r = loadouts.Resolve(i, slot);
				slots[slot] = r.skill ? Json{ { "skill", r.skill->id }, { "level", r.level }, { "stats", r.stats }, { "supports", r.supports }, { "problem", r.problem.empty() ? "" : _content.String("refuse." + r.problem) } } : Json();
			}
			out.push_back({ { "main", l.main }, { "off", l.off }, { "power", l.power }, { "middle", l.middle }, { "slots", slots }, { "always", l.always },
				{ "reserved", { { "magicka", loadouts.Reserved(i, "magicka") }, { "stamina", loadouts.Reserved(i, "stamina") }, { "health", loadouts.Reserved(i, "health") } } } });
		}
		return { { "active", _state.active }, { "list", out } };
	}

	Json Engine::StateView() const
	{
		Json items = Json::array();
		for (const auto uid : _carried)
			if (const auto it = _state.items.find(uid); it != _state.items.end())
				items.push_back(ItemView(it->second));
		Json wallet = Json::array();
		for (const auto& [key, count] : _state.wallet)
			wallet.push_back(WalletEntry(key));
		Json           skills = Json::array();
		const Crafter  crafter = MakeCrafter();
		for (const auto& skill : _content.skills.All())
			if (skill.enabled)
				skills.push_back({ { "id", skill.id }, { "level", _state.skills.contains(skill.id) ? _state.skills.at(skill.id) : 0 }, { "qualified", crafter.QualifiedLevel(skill) } });
		return { { "items", items }, { "wallet", wallet }, { "skills", skills }, { "supports", _state.supports }, { "loadouts", LoadoutView() },
			{ "character", { { "level", _character.level }, { "skills", _character.skills } } } };
	}

	Json Engine::PlanView(const CraftPlan& a_plan) const
	{
		const auto costs = [&](const std::vector<Cost>& a_costs) {
			Json out = Json::array();
			for (const auto& c : a_costs)
				out.push_back({ { "key", c.key }, { "name", KeyName(c.key, _content) }, { "count", c.need }, { "have", _state.Count(c.key) } });
			return out;
		};
		Json odds = Json::array();
		for (const auto& c : a_plan.odds) {
			const auto& range = *c.modifier->tiers[static_cast<std::size_t>(c.tier)];
			const auto  lo = FormatNumber(range.min), hi = FormatNumber(range.max);
			odds.push_back({ { "id", c.modifier->id }, { "name", c.modifier->name }, { "side", c.modifier->prefix ? "prefix" : "suffix" }, { "tier", c.tier }, { "percent", c.percent },
				{ "text", Format(_content.stats.Find(c.modifier->stat)->text, { lo == hi ? lo : lo + "–" + hi }) } });
		}
		Json outcomes = Json::array();
		for (const auto& [outcome, percent] : a_plan.outcomes)
			outcomes.push_back({ { "id", outcome->id }, { "name", outcome->name }, { "description", outcome->description }, { "percent", percent } });
		return { { "refusal", a_plan.refusal }, { "reason", a_plan.refusal.empty() ? "" : _content.String("refuse." + a_plan.refusal) }, { "cost", costs(a_plan.cost) }, { "gives", costs(a_plan.gives) },
			{ "odds", odds }, { "outcomes", outcomes }, { "adds", a_plan.adds }, { "skill", a_plan.skill } };
	}

	Json Engine::LootView(const std::vector<LootLine>& a_lines) const
	{
		struct Row
		{
			Json   json;
			int    priority;
			int    rarity;
			double value;
		};
		std::vector<Row> rows;
		int              hidden = 0;
		for (auto line : a_lines) {
			if (const auto it = _state.bundles.find(line.uid); it != _state.bundles.end()) {
				line.key = it->second.key;
				line.count = it->second.count;
			}
			FilterVerdict verdict;
			Json          row{ { "ref", line.ref }, { "name", line.name }, { "count", line.count }, { "rarity", "" }, { "tier", -1 }, { "kind", line.kind } };
			int           rarity = -1;
			if (const auto it = _state.items.find(line.uid); line.uid && it != _state.items.end()) {
				verdict = _filter.Check(it->second, _content, _character);
				row["name"] = DisplayName(it->second, _content);
				row["rarity"] = ToString(it->second.rarity);
				row["tier"] = it->second.tier;
				row["kind"] = "gear";
				row["sockets"] = it->second.sockets.size();
				rarity = static_cast<int>(it->second.rarity);
			} else if (!line.key.empty()) {
				verdict = _filter.Check(line.key, line.count, _content, _character);
				const auto key = ParseKey(line.key);
				row["name"] = KeyName(line.key, _content);
				row["kind"] = key.kind;
				row["tier"] = key.kind == "tome" || key.kind == "soulgem" ? -1 : key.tier;
			} else {
				verdict = _filter.Check("other:" + line.kind, line.count, _content, _character);
			}
			if (!verdict.show) {
				++hidden;
				continue;
			}
			row["color"] = verdict.style.color;
			row["size"] = verdict.style.size;
			row["sound"] = verdict.style.sound;
			row["particle"] = verdict.style.particle;
			rows.push_back({ std::move(row), verdict.priority, rarity, line.value });
		}
		std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
			if (a.priority != b.priority)
				return a.priority > b.priority;
			if (a.rarity != b.rarity)
				return a.rarity > b.rarity;
			return a.value > b.value;
		});
		Json out = Json::array();
		for (auto& row : rows)
			out.push_back(std::move(row.json));
		return { { "lines", out }, { "hidden", hidden } };
	}

	std::map<std::string, double> Engine::Totals(const std::vector<std::uint64_t>& a_worn) const
	{
		std::vector<const Item*> items;
		for (const auto uid : a_worn)
			if (const auto it = _state.items.find(uid); it != _state.items.end())
				items.push_back(&it->second);
		return SumStats(items, _content);
	}

	void Engine::ApplyStats(ResolvedSkill& a_skill, const std::map<std::string, double>& a_totals) const
	{
		const auto total = [&](const char* a_stat) {
			const auto it = a_totals.find(a_stat);
			return it == a_totals.end() ? 0.0 : it->second;
		};
		if (!a_skill.skill)
			return;
		auto&      s = a_skill.stats;
		const bool spell = Contains(a_skill.skill->tags, "spell");
		if (spell)
			s["damage"] *= 1.0 + total("spellDamage") / 100.0;
		s["damage"] *= std::max(0.0, 1.0 + total("skillDamage") / 100.0);
		for (const char* element : { "fire", "frost", "shock", "poison", "magic" })
			if (Contains(a_skill.skill->tags, element))
				s["damage"] *= 1.0 + total((std::string(element) + "SkillDamage").c_str()) / 100.0;
		s["cost"] *= std::max(0.0, 1.0 - total("skillCost") / 100.0);
		s["cooldown"] /= 1.0 + std::max(0.0, total("cooldownRate")) / 100.0;
		s["interval"] = _settings.Num("skills.castInterval") / (1.0 + std::max(-90.0, total(spell ? "castSpeed" : "attackSpeed") + s["speed"]) / 100.0);
		s["area"] *= 1.0 + total("skillArea") / 100.0;
		// Skyrim rolls the gear's critical hits itself when the weapon does the hitting.
		if (!Contains({ "swing", "shot" }, a_skill.skill->trigger))
			s["critChance"] += total("critChance");
	}

	// ---- Requests -------------------------------------------------------------------------------

	Crafter Engine::MakeCrafter() const { return Crafter(_content, _settings, _catalogue, _state, _character); }

	Json Engine::Refuse(const std::string& a_id) const { return { { "ok", false }, { "error", a_id }, { "message", _content.String("refuse." + a_id) } }; }

	Json Engine::Handle(const Json& a_request)
	{
		const auto op = Get<std::string>(a_request, "op", "");
		Json       out;
		try {
			out = Dispatch(op, a_request);
		} catch (const std::exception& e) {
			if (_listener.log)
				_listener.log("request '" + op + "' failed: " + e.what());
			out = { { "ok", false }, { "error", "internal" }, { "message", e.what() } };
		}
		if (a_request.is_object() && a_request.contains("id"))
			out["id"] = a_request["id"];
		return out;
	}

	Json Engine::Dispatch(const std::string& a_op, const Json& a_request)
	{
		if (a_op == "content")
			return Ok({ { "content", _content.Describe() }, { "filterOptions", Filter::Describe(_content) }, { "crafting", { { "augmentLocked", _settings.Flag("crafting.augmentLocked") } } } });
		if (a_op == "state")
			return Ok({ { "state", StateView() } });
		if (a_op == "problems") {
			Json list = Json::array();
			for (const auto& p : _problems)
				list.push_back({ { "where", p.where }, { "message", p.message } });
			return Ok({ { "problems", list } });
		}
		if (a_op == "reload") {
			Reload();
			if (_listener.content)
				_listener.content();
			if (_listener.settings)
				_listener.settings();
			return Ok();
		}
		const auto family = a_op.substr(0, a_op.find('.'));
		if (family == "craft")
			return CraftOps(a_op, a_request);
		if (family == "loadout")
			return LoadoutOps(a_op, a_request);
		if (family == "settings")
			return SettingsOps(a_op, a_request);
		if (family == "filter")
			return FilterOps(a_op, a_request);
		if (family == "edit")
			return ContentOps(a_op, a_request);
		if (family == "debug")
			return DebugOps(a_op, a_request);
		return Refuse("unknown-action");
	}

	bool Engine::NeedsStation(const Json& a_action) const
	{
		const auto rule = _settings.Text("crafting.station");
		if (_atStation || rule == "nothing")
			return false;
		return rule == "everything" || Contains({ "currency", "shard", "augment", "temper", "reforge" }, Get<std::string>(a_action, "type", ""));
	}

	Json Engine::CraftOps(const std::string& a_op, const Json& a_request)
	{
		auto       crafter = MakeCrafter();
		const auto action = a_request.value("action", Json::object());
		// Items lying in the world are not the player's to craft on.
		const auto carried = [&](std::uint64_t a_uid) { return a_uid == 0 || _carried.contains(a_uid); };

		if (a_op == "craft.plan") {
			auto plan = crafter.Plan(action);
			if (plan.refusal.empty() && NeedsStation(action))
				plan.refusal = "needs-station";
			return Ok({ { "plan", PlanView(plan) } });
		}

		if (a_op == "craft.options") {
			// Why each material the player owns can or can't be used on this item.
			Json       out = Json::object();
			const auto uid = Uid(a_request, "item");
			for (const auto& [text, count] : _state.wallet) {
				const auto key = ParseKey(text);
				Json       try_;
				if (key.kind == "currency")
					try_ = { { "type", "currency" }, { "currency", key.id }, { "tier", key.tier }, { "item", uid } };
				else if (key.kind == "shard")
					try_ = { { "type", "shard" }, { "modifier", key.id }, { "tier", key.tier }, { "item", uid } };
				else
					continue;
				out[text] = crafter.Plan(try_).refusal;
			}
			for (const char* type : { "temper", "reforge" })
				out[type] = crafter.Plan({ { "type", type }, { "item", uid } }).refusal;
			return Ok({ { "options", out } });
		}

		if (a_op == "craft.do") {
			if (!carried(Uid(action, "item")))
				return Refuse("no-item");
			for (const auto uid : Get(action, "items", std::vector<std::uint64_t>{}))
				if (!carried(uid))
					return Refuse("no-item");
			if (NeedsStation(action))
				return Refuse("needs-station");
			const auto result = crafter.Craft(action);
			if (!result.refusal.empty())
				return Refuse(result.refusal);
			for (const auto uid : result.removed)
				_carried.erase(uid);
			GetLoadouts().Normalise();
			Json items = Json::array(), wallet = Json::array(), gained = Json::array();
			for (const auto uid : result.changed)
				if (const auto it = _state.items.find(uid); it != _state.items.end())
					items.push_back(ItemView(it->second));
			for (const auto* list : { &result.spent, &result.gained })
				for (const auto& c : *list)
					wallet.push_back(WalletEntry(c.key));
			for (const auto& c : result.gained)
				gained.push_back({ { "key", c.key }, { "name", KeyName(c.key, _content) }, { "count", c.need } });
			if (_listener.items)
				_listener.items(result.changed, result.removed);
			if (_listener.trained && !result.skill.empty())
				_listener.trained(result.skill);
			const auto* outcome = _content.outcomes.Find(result.outcome);
			return Ok({ { "items", items }, { "removed", result.removed }, { "wallet", wallet }, { "gained", gained }, { "loadouts", LoadoutView() },
				{ "outcome", outcome ? Json{ { "name", outcome->name }, { "description", outcome->description } } : Json() } });
		}
		return Refuse("unknown-action");
	}

	Json Engine::LoadoutOps(const std::string& a_op, const Json& a_request)
	{
		auto        loadouts = GetLoadouts();
		const int   index = Get(a_request, "loadout", _state.active);
		std::string refusal;
		if (a_op == "loadout.weapon") {
			const auto uid = Uid(a_request, "item");
			if (uid && !_carried.contains(uid))
				return Refuse("no-item");
			if (const auto it = _state.items.find(uid); it != _state.items.end() && !ItemView(it->second)["usable"].get<bool>())
				return Refuse("requirement");
			refusal = loadouts.SetWeapon(index, Get<std::string>(a_request, "hand", "main"), uid);
		} else if (a_op == "loadout.skill") {
			refusal = loadouts.SetSkill(index, Get<std::string>(a_request, "slot", "main"), Get<std::string>(a_request, "skill", ""));
		} else if (a_op == "loadout.support") {
			refusal = loadouts.SetSupport(index, Get<std::string>(a_request, "hand", "main"), Get(a_request, "socket", -1), Get<std::string>(a_request, "support", ""));
		} else if (a_op == "loadout.always") {
			refusal = loadouts.SetAlways(index, Get<std::string>(a_request, "skill", ""), Get(a_request, "on", true));
		} else if (a_op == "loadout.activate") {
			refusal = loadouts.Activate(index);
		} else if (a_op == "loadout.check") {
			// Which supports could go in this hand, for the picker.
			const auto* item = loadouts.Holding(index, Get<std::string>(a_request, "hand", "main"));
			Json        out = Json::object();
			for (const auto& [id, grade] : _state.supports)
				if (const auto* support = _content.supports.Find(id); support && item && static_cast<std::size_t>(index) < item->setups.size())
					out[id] = loadouts.AnyCompatible(*support, *item, item->setups[static_cast<std::size_t>(index)]);
			return Ok({ { "compatible", out } });
		} else {
			refusal = "unknown-action";
		}
		if (!refusal.empty())
			return Refuse(refusal);
		if (_listener.loadouts)
			_listener.loadouts();
		Json items = Json::array();
		for (const auto& l : _state.loadouts)
			for (const auto uid : { l.main, l.off })
				if (const auto it = _state.items.find(uid); it != _state.items.end())
					items.push_back(ItemView(it->second));
		return Ok({ { "loadouts", LoadoutView() }, { "items", items } });
	}

	Json Engine::SettingsOps(const std::string& a_op, const Json& a_request)
	{
		const auto done = [&]() -> Json {
			const bool saved = SaveUser("settings.json", _settings.ToUser());
			GetLoadouts().Normalise();
			if (_listener.settings)
				_listener.settings();
			return Ok({ { "saved", saved }, { "groups", _settings.Describe() } });
		};
		if (a_op == "settings.get") {
			Problems ignored;
			Json     presets = Json::array();
			for (const auto& [id, preset] : ReadFolder("presets", ignored))
				presets.push_back({ { "id", id }, { "name", Get<std::string>(preset, "name", id) }, { "help", Get<std::string>(preset, "help", "") }, { "own", preset["own"] } });
			return Ok({ { "groups", _settings.Describe() }, { "presets", presets } });
		}
		if (a_op == "settings.set") {
			const auto id = Get<std::string>(a_request, "setting", "");
			if (auto error = _settings.Set(id, a_request.value("value", Json())); !error.empty())
				return { { "ok", false }, { "error", "invalid" }, { "message", error } };
			if (id == "filter.active")
				LoadFilter();
			return done();
		}
		if (a_op == "settings.reset") {
			const auto id = Get<std::string>(a_request, "setting", "");
			const auto group = Get<std::string>(a_request, "group", "");
			if (!id.empty()) {
				_settings.Reset(id);
			} else {
				for (const auto& g : _settings.Describe())
					if (group.empty() || g["id"] == group)
						for (const auto& s : g["settings"])
							_settings.Reset(s["id"].get<std::string>());
			}
			LoadFilter();
			return done();
		}
		if (a_op == "settings.preset") {
			Problems   ignored;
			const auto presets = ReadFolder("presets", ignored);
			const auto it = presets.find(Get<std::string>(a_request, "preset", ""));
			if (it == presets.end())
				return Refuse("no-preset");
			// Keys and screen settings are the player's own, so a preset leaves them alone.
			for (const auto& g : _settings.Describe())
				if (!g["personal"].get<bool>())
					for (const auto& s : g["settings"])
						_settings.Reset(s["id"].get<std::string>());
			Json       rejected = Json::array();
			const auto values = it->second.value("settings", Json::object());
			for (const auto& [id, value] : values.items())
				if (auto error = _settings.Set(id, value); !error.empty())
					rejected.push_back(id + ": " + error);
			LoadFilter();
			auto out = done();
			out["rejected"] = rejected;
			return out;
		}
		if (a_op == "settings.save-preset") {
			const auto name = Get<std::string>(a_request, "name", "");
			const auto slug = Slug(name);
			if (slug.empty())
				return Refuse("needs-name");
			Json values = Json::object();
			for (const auto& g : _settings.Describe())
				if (!g["personal"].get<bool>())
					for (const auto& s : g["settings"])
						if (s["changed"].get<bool>())
							values[s["id"].get<std::string>()] = s["value"];
			if (!SaveUser("presets/" + slug + ".json", { { "name", name }, { "help", "" }, { "settings", values } }))
				return Refuse("cannot-write");
			return Ok({ { "preset", slug } });
		}
		return Refuse("unknown-action");
	}

	Json Engine::FilterOps(const std::string& a_op, const Json& a_request)
	{
		Problems   problems;
		const auto filters = ReadFolder("filters", problems);
		const auto id = Get<std::string>(a_request, "filter", _settings.Text("filter.active"));
		if (a_op == "filter.list") {
			Json list = Json::array();
			for (const auto& [key, filter] : filters)
				list.push_back({ { "id", key }, { "name", Get<std::string>(filter, "name", key) }, { "help", Get<std::string>(filter, "help", "") }, { "own", filter["own"] } });
			return Ok({ { "filters", list }, { "active", _settings.Text("filter.active") } });
		}
		if (a_op == "filter.get") {
			const auto it = filters.find(id);
			return it == filters.end() ? Refuse("no-filter") : Ok({ { "file", it->first }, { "filter", it->second } });
		}
		if (a_op == "filter.select") {
			if (!filters.contains(id))
				return Refuse("no-filter");
			_settings.Set("filter.active", id);
			SaveUser("settings.json", _settings.ToUser());
			LoadFilter();
			return Ok();
		}
		if (a_op == "filter.save") {
			auto       json = a_request.value("content", Json::object());
			const auto name = Get<std::string>(json, "name", "");
			const auto slug = Slug(name);
			if (slug.empty() || !json.is_object())
				return Refuse("needs-name");
			json.erase("own");
			// A mistake is reported before anything is written, so a bad filter never replaces a good one.
			Problems found;
			(void)Filter::Parse(json, found);
			if (!found.empty())
				return { { "ok", false }, { "error", "invalid" }, { "message", found.front().where + ": " + found.front().message } };
			if (!SaveUser("filters/" + slug + ".json", json))
				return Refuse("cannot-write");
			_settings.Set("filter.active", slug);
			SaveUser("settings.json", _settings.ToUser());
			LoadFilter();
			return Ok({ { "active", slug } });
		}
		if (a_op == "filter.delete") {
			const auto it = filters.find(id);
			if (it == filters.end() || !it->second["own"].get<bool>())
				return Refuse("no-filter");
			std::error_code ec;
			for (const char* ext : { ".json", ".jsonc" })
				std::filesystem::remove(_root / "user" / "filters" / (it->first + ext), ec);
			if (_settings.Text("filter.active") == it->first && !std::filesystem::exists(_root / "filters" / (it->first + ".jsonc"), ec))
				_settings.Reset("filter.active");
			SaveUser("settings.json", _settings.ToUser());
			LoadFilter();
			return Ok({ { "active", _settings.Text("filter.active") } });
		}
		if (a_op == "filter.preview") {
			// Rolls a pile of loot and runs it through the filter being edited, so changes show at once.
			const Filter     filter = Filter::Parse(a_request.value("content", Json::object()), problems);
			const LootRoller roller(_content, _settings, _catalogue);
			Rng              rng(Get<std::uint64_t>(a_request, "seed", 7));
			const int        level = std::clamp(Get(a_request, "level", _character.level), 1, 100);
			Json             lines = Json::array();
			for (int i = 0; i < 12; ++i) {
				for (const auto& drop : roller.Roll(_content.lootSources.All().empty() ? "" : _content.lootSources.All().front().id, level, rng, 0)) {
					const bool gear = drop.key.empty();
					const auto v = gear ? filter.Check(drop.item, _content, _character) : filter.Check(drop.key, drop.count, _content, _character);
					lines.push_back({ { "name", gear ? DisplayName(drop.item, _content) : KeyName(drop.key, _content) }, { "count", drop.count }, { "rarity", gear ? ToString(drop.item.rarity) : "" }, { "kind", gear ? "gear" : ParseKey(drop.key).kind },
						{ "show", v.show }, { "color", v.style.color }, { "size", v.style.size }, { "particle", v.style.particle }, { "rule", v.rule } });
				}
			}
			Json texts = Json::array();
			for (const auto& p : problems)
				texts.push_back(p.where + ": " + p.message);
			return Ok({ { "lines", lines }, { "problems", texts } });
		}
		return Refuse("unknown-action");
	}

	Json Engine::ContentOps(const std::string& a_op, const Json& a_request)
	{
		const auto table = Get<std::string>(a_request, "table", "");
		const auto id = Get<std::string>(a_request, "entry", "");
		if (a_op == "edit.tables") {
			Json out = Json::array();
			for (const auto& entry : _content.editable.value("tables", Json::array())) {
				Json view = entry;
				view["changed"] = _overrides.value(Get<std::string>(entry, "id", ""), Json::object()).size();
				out.push_back(std::move(view));
			}
			return Ok({ { "tables", out } });
		}
		const auto raw = _content.raw.find(table);
		if (raw == _content.raw.end())
			return Refuse("unknown-action");
		if (a_op == "edit.list")
			return Ok({ { "entries", raw->second }, { "changed", _overrides.value(table, Json::object()) } });
		if (a_op == "edit.set" || a_op == "edit.reset") {
			Json next = _overrides;
			if (a_op == "edit.set") {
				const auto change = a_request.value("change", Json::object());
				if (id.empty() || !change.is_object())
					return Refuse("unknown-action");
				for (const auto& entry : _content.editable.value("tables", Json::array()))
					if (Get<std::string>(entry, "id", "") == table)
						for (const auto& field : entry.value("fields", Json::array())) {
							const auto it = change.find(Get<std::string>(field, "id", ""));
							if (it == change.end() || !it->is_number())
								continue;
							const double value = it->get<double>();
							if (value < Get(field, "min", -1e9) || value > Get(field, "max", 1e9))
								return { { "ok", false }, { "error", "invalid" }, { "message", _content.String(field.contains("max") ? "refuse.out-of-range" : "refuse.too-low") } };
						}
				next[table][id].merge_patch(change);
			} else if (id.empty()) {
				next.erase(table);
			} else if (next.contains(table)) {
				next[table].erase(id);
			}
			if (next.contains(table) && next[table].empty())
				next.erase(table);

			// Load with the change first. If it causes a new problem, the change is refused and nothing is kept.
			Problems before, after;
			(void)Content::Load(_root, _overrides, before);
			auto       content = Content::Load(_root, next, after);
			const auto where = table + "/" + id;
			for (const auto& p : after)
				if (std::none_of(before.begin(), before.end(), [&](const Problem& q) { return q.where == p.where && q.message == p.message; }))
					return { { "ok", false }, { "error", "invalid" }, { "message", p.where == where ? p.message : p.where + ": " + p.message } };
			_overrides = std::move(next);
			_content = std::move(content);
			GetLoadouts().Normalise();
			const bool saved = SaveUser("overrides.json", _overrides);
			if (_listener.content)
				_listener.content();
			return Ok({ { "saved", saved }, { "entries", _content.raw[table] }, { "changed", _overrides.value(table, Json::object()) } });
		}
		return Refuse("unknown-action");
	}

	Json Engine::DebugOps(const std::string& a_op, const Json& a_request)
	{
		if (!_settings.Flag("debug.tools"))
			return Refuse("debug-off");
		if (a_op == "debug.give") {
			const auto key = Get<std::string>(a_request, "key", "");
			if (const auto kind = ParseKey(key).kind; !Contains({ "currency", "shard", "augment", "scrap", "tome", "soulgem", "gold" }, kind))
				return Refuse("unknown-material");
			_state.Add(key, std::clamp(Get(a_request, "count", 1), 1, 100000));
			return Ok({ { "wallet", Json::array({ WalletEntry(key) }) } });
		}
		if (a_op == "debug.give-all") {
			const int count = std::clamp(Get(a_request, "count", 20), 1, 100000);
			for (int tier = 0; tier < kTierCount; ++tier) {
				for (const auto& c : _content.currencies.All())
					if (c.enabled && (c.tiered || tier == 0))
						_state.Add(MakeKey("currency", c.id, c.tiered ? tier : -1), count);
				for (const auto& m : _content.modifiers.All())
					if (m.HasShard() && m.tiers[static_cast<std::size_t>(tier)])
						_state.Add(MakeKey("shard", m.id, tier), count);
				for (const auto& a : _content.augments.All())
					if (a.enabled)
						_state.Add(MakeKey("augment", a.id, tier), count);
				_state.Add(MakeKey("scrap", "", tier), count * 5);
			}
			for (int level = 1; level <= _settings.Int("skills.maxLevel"); ++level)
				_state.Add(MakeKey("tome", "", level), count);
			for (const auto& gem : _content.soulGems.All())
				_state.Add(MakeKey("soulgem", "", gem.grade), count);
			return Ok({ { "state", StateView() } });
		}
		if (a_op == "debug.item") {
			const LootRoller roller(_content, _settings, _catalogue);
			const auto       rarityText = Get<std::string>(a_request, "rarity", "");
			auto             item = roller.RollGear(std::clamp(Get(a_request, "level", _character.level), 1, 100), 0, _state.lootRng, Get(a_request, "tier", -1), Get<std::string>(a_request, "class", ""),
				rarityText.empty() ? std::nullopt : std::optional(RarityFrom(rarityText)));
			if (!item)
				return Refuse("no-item");
			const auto uid = Register(std::move(*item));
			_carried.insert(uid);
			if (_listener.items)
				_listener.items({ uid }, {});
			return Ok({ { "items", Json::array({ ItemView(_state.items.at(uid)) }) }, { "created", uid } });
		}
		if (a_op == "debug.loot") {
			// What a source gives on average, for balancing.
			const LootRoller            roller(_content, _settings, _catalogue);
			const auto                  source = Get<std::string>(a_request, "source", "");
			const int                   level = std::clamp(Get(a_request, "level", _character.level), 1, 100);
			const int                   kills = std::clamp(Get(a_request, "kills", 1000), 1, 20000);
			Rng                         rng(Get<std::uint64_t>(a_request, "seed", 1));
			std::map<std::string, long long> kinds, rarities, tiers;
			for (int i = 0; i < kills; ++i) {
				for (const auto& drop : roller.Roll(source, level, rng, 0)) {
					const bool gear = drop.key.empty();
					kinds[gear ? "gear" : ParseKey(drop.key).kind] += drop.count;
					if (gear) {
						++rarities[ToString(drop.item.rarity)];
						++tiers[std::to_string(drop.item.tier)];
					}
				}
			}
			return Ok({ { "kills", kills }, { "kinds", kinds }, { "rarities", rarities }, { "tiers", tiers } });
		}
		return Refuse("unknown-action");
	}
}
