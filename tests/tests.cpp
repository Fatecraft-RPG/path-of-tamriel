// Tests for the rules engine, run against the content the mod ships with.
#include "pot/engine.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>

#include <unistd.h>

using namespace pot;
namespace fs = std::filesystem;

namespace
{
	int g_failed = 0, g_checks = 0;

	void Check(bool a_ok, const std::string& a_what, int a_line)
	{
		++g_checks;
		if (!a_ok) {
			++g_failed;
			std::cout << "FAILED line " << a_line << ": " << a_what << "\n";
		}
	}
#define CHECK(x) Check(static_cast<bool>(x), #x, __LINE__)
#define CHECK_EQ(a, b)                                                                       \
	do {                                                                                     \
		const auto         got = (a);                                                        \
		const auto         want = (b);                                                       \
		std::ostringstream text;                                                             \
		text << #a " is '" << got << "', expected '" << want << "'";                          \
		Check(got == want, text.str(), __LINE__);                                            \
	} while (false)

	std::vector<Base> TestBases(const Content& a_content)
	{
		std::vector<Base> bases;
		for (const auto& cls : a_content.classes.All())
			for (int tier = 0; tier < kTierCount; ++tier) {
				if (cls.anyTier && tier != 0)
					continue;
				Base b;
				b.key = cls.id + "-" + std::to_string(tier);
				b.tier = cls.anyTier ? -1 : tier;
				b.name = (cls.anyTier ? "" : a_content.tiers[static_cast<std::size_t>(tier)].name + " ") + cls.name;
				b.cls = b.family = cls.id;
				bases.push_back(b);
			}
		return bases;
	}

	/// A fresh copy of the shipped data, so tests may write to its user folder.
	struct Fixture
	{
		fs::path root;
		Fixture()
		{
			static int count = 0;
			root = fs::temp_directory_path() / ("pot-tests-" + std::to_string(::getpid()) + "-" + std::to_string(count++));
			fs::remove_all(root);
			fs::create_directories(root);
			fs::copy(POT_DATA, root, fs::copy_options::recursive);
		}
		~Fixture() { fs::remove_all(root); }
	};

	struct Game : Fixture
	{
		Engine engine;
		Game() : engine(root)
		{
			engine.SetCatalogue(TestBases(engine.GetContent()));
			engine.NewGame(42);
			Skills(100);
		}
		void Skills(double a_level)
		{
			Character c;
			c.level = 50;
			for (const char* id : { "OneHanded", "TwoHanded", "Archery", "Block", "HeavyArmor", "LightArmor", "Smithing", "Enchanting", "Alchemy", "Destruction", "Restoration" })
				c.skills[id] = a_level;
			engine.SetCharacter(c);
		}
		std::uint64_t Make(const std::string& a_class, int a_tier, Rarity a_rarity = Rarity::Normal, int a_sockets = 0)
		{
			Item item;
			const auto* cls = engine.GetContent().classes.Find(a_class);
			item.base = a_class + "-" + std::to_string(cls->anyTier ? 0 : a_tier);
			item.name = engine.GetCatalogue().Find(item.base)->name;
			item.cls = a_class;
			item.tier = a_tier;
			item.level = 50;
			item.rarity = a_rarity;
			item.sockets.resize(static_cast<std::size_t>(a_sockets));
			const auto uid = engine.Register(item);
			carried.insert(uid);
			engine.SetCarried(carried);
			return uid;
		}
		Item& At(std::uint64_t a_uid) { return engine.GetState().items.at(a_uid); }
		void  Give(const std::string& a_key, long long a_count = 100) { engine.GetState().Add(a_key, a_count); }
		Json  Do(const Json& a_action) { return engine.Handle({ { "op", "craft.do" }, { "action", a_action } }); }
		Json  Use(const std::string& a_currency, int a_tier, std::uint64_t a_item) { return Do({ { "type", "currency" }, { "currency", a_currency }, { "tier", a_tier }, { "item", a_item } }); }
		Json  Ask(Json a_request) { return engine.Handle(a_request); }

		std::set<std::uint64_t> carried;
	};

	std::string Error(const Json& a_reply) { return a_reply.value("ok", false) ? "" : a_reply.value("error", "?"); }

	int Sides(const Item& a_item, const Content& a_content, bool a_prefix) { return SideCount(a_item, a_prefix, a_content); }

	// ---- Data -------------------------------------------------------------------------------

	void TestContentIsClean()
	{
		Game g;
		for (const auto& p : g.engine.GetProblems())
			Check(false, p.where + ": " + p.message, __LINE__);
		const auto& c = g.engine.GetContent();
		CHECK_EQ(c.currencies.All().size(), 12u);
		int divine = 0;
		for (const auto& x : c.currencies.All())
			divine += x.side == "divine";
		CHECK_EQ(divine, 7);
		// The ladder is one unbroken run of levels.
		for (int t = 1; t < kTierCount; ++t)
			CHECK_EQ(c.tiers[static_cast<std::size_t>(t)].levelMax + 1, c.tiers[static_cast<std::size_t>(t - 1)].levelMin);
		for (const auto& cls : c.classes.All())
			if (!cls.basic.empty())
				CHECK(c.skills.Find(cls.basic));
		// Every string the filter, currencies and stats point to exists.
		for (const auto& m : c.modifiers.All())
			Check(c.stats.Find(m.stat)->text.find("{0}") != std::string::npos, m.stat + " doesn't show its number", __LINE__);
	}

	void TestEveryItemCanBeFullyCrafted()
	{
		// "A player can choose all four modifiers exactly": every kind of gear needs at least two craftable prefixes and
		// two suffixes in every tier, and random rolls need them inside the currency's window.
		Game        g;
		const auto& c = g.engine.GetContent();
		for (const auto& cls : c.classes.All()) {
			for (int tier = 0; tier < kTierCount; ++tier) {
				for (const bool prefix : { true, false }) {
					std::set<std::string> kinds;
					int                   count = 0;
					for (const auto& m : c.modifiers.All())
						if (m.HasShard() && m.prefix == prefix && Fits(m, cls) && m.tiers[static_cast<std::size_t>(tier)])
							count += m.exclusive.empty() || kinds.insert(m.exclusive).second;
					Check(count >= 2, cls.id + " tier " + std::to_string(tier) + (prefix ? " prefixes" : " suffixes"), __LINE__);
				}
			}
		}
	}

	/// The plugin has to carry out what the skill language promises, down to every word.
	void TestGuideIsComplete()
	{
		const auto guide = ReadFile(std::string(POT_CORE) + "/../docs/skill-language.md");
		if (!guide)
			return;
		const auto named = [&](std::string a_name) {
			if (a_name.ends_with("!"))
				a_name.pop_back();
			Check(guide->find("`" + a_name + "`") != std::string::npos, "docs/skill-language.md explains '" + a_name + "'", __LINE__);
		};
		std::vector<Verb> verbs = Verbs();
		verbs.push_back(AnyVerb());
		for (const auto& verb : verbs) {
			if (*verb.id)
				named(verb.id);
			for (const auto* list : { &verb.numbers, &verb.words, &verb.steps })
				for (const auto& name : *list)
					named(name);
		}
		for (const auto* list : { &Traits(), &MomentNames(), &SceneNames() })
			for (const auto& name : *list)
				named(name);
		for (const auto& [field, words] : WordChoices())
			for (const auto& word : words)
				named(word);

		// Its example has to work as it stands.
		const auto from = guide->find("```json\n") + 8;
		Game       g;
		std::ofstream(g.root / "addons" / "guide.jsonc") << guide->substr(from, guide->find("\n```", from) - from);
		CHECK_EQ(Error(g.Ask({ { "op", "reload" } })), "");
		CHECK(g.engine.GetProblems().empty());
		CHECK(g.engine.GetContent().skills.Find("boot-to-the-face") != nullptr);
	}

	void TestPluginKnowsEveryStep()
	{
		const auto read = [](const char* a_file) { return ReadFile(std::string(POT_CORE) + "/../plugin/src/" + a_file); };
		const auto deeds = read("deeds.cpp"), world = read("world.cpp");
		if (!deeds || !world)
			return;
		const auto all = [](const std::string& a_text, const std::regex& a_pattern, std::size_t a_group = 1) {
			std::set<std::string> out;
			for (std::sregex_iterator it(a_text.begin(), a_text.end(), a_pattern), end; it != end; ++it)
				out.insert((*it)[a_group]);
			return out;
		};
		const auto body = [&](const std::string& a_name) {
			const auto from = deeds->find("Mod::" + a_name + "(");
			return from == std::string::npos ? std::string() : deeds->substr(from, deeds->find("\n\t}\n", from) - from);
		};
		const std::regex asked(R"re(a_deed\.(?:Num|Word|Then|numbers\.contains)\("(\w+)")re");
		const auto       lanes = all(body("Lanes"), asked);
		const std::regex table(R"re(\{ "(\w+)", &Mod::(Do\w+) \})re");
		std::map<std::string, std::string> functions;
		for (std::sregex_iterator it(deeds->begin(), deeds->end(), table), end; it != end; ++it)
			functions[(*it)[1]] = (*it)[2];
		Check(functions.size() > 25, "deeds found", __LINE__);
		for (const auto& verb : Verbs()) {
			const auto it = functions.find(verb.id);
			if (it == functions.end())
				continue;
			const auto text = body(it->second);
			Check(!text.empty(), std::string("the plugin has code for ") + verb.id, __LINE__);
			auto uses = all(text, asked);
			if (text.find("Lanes(") != std::string::npos)
				uses.insert(lanes.begin(), lanes.end());
			std::set<std::string> known;
			for (const auto* list : { &verb.numbers, &verb.words, &verb.steps })
				for (auto name : *list) {
					if (name.ends_with("!"))
						name.pop_back();
					known.insert(name);
					Check(uses.contains(name), std::string(verb.id) + " listens to '" + name + "'", __LINE__);
				}
			for (const auto& name : uses)
				Check(known.contains(name) || Contains(AnyVerb().numbers, name) || Contains(AnyVerb().words, name), std::string(verb.id) + " may say '" + name + "'", __LINE__);
		}
		const auto traits = all(*world, std::regex(R"re(\{ "(\w+)", \[\]\(Mod&)re"));
		for (const auto& trait : Traits())
			Check(traits.contains(trait), "the plugin knows the trait " + trait, __LINE__);
	}

	void TestSettingsUsedInCodeExist()
	{
		Fixture          f;
		Engine           engine(f.root);
		const std::regex pattern(R"(\.(?:Num|Int|Flag|Text)\((?:a_action == "to-magic" \? )?"([a-zA-Z0-9.-]+)\")");
		int              found = 0;
		for (const auto& dir : { std::string(POT_CORE), std::string(POT_CORE) + "/../plugin/src" }) {
			if (!fs::exists(dir))
				continue;
			for (const auto& entry : fs::recursive_directory_iterator(dir)) {
				if (!entry.is_regular_file())
					continue;
				const auto text = *ReadFile(entry.path());
				for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) {
					const std::string id = (*it)[1];
					if (id.back() == '.')
						continue;  // built from parts, checked below
					if (std::string_view(text).substr(0, static_cast<std::size_t>(it->position())).ends_with("a_deed"))
						continue;  // a number of a step, checked in TestPluginKnowsEveryStep
					++found;
					Check(engine.GetSettings().Has(id), "setting " + id + " used in " + entry.path().filename().string(), __LINE__);
				}
			}
		}
		CHECK(found > 40);
		for (const char* kind : { "gear", "currency", "shard", "scrap", "tome", "soulgem", "augment", "gold" })
			CHECK(engine.GetSettings().Has(std::string("loot.share.") + kind));
		for (const char* rarity : { "normal", "magic", "rare", "unique" })
			CHECK(engine.GetSettings().Has(std::string("salvage.") + rarity));
	}

	void TestEveryRefusalHasText()
	{
		Fixture          f;
		Engine           engine(f.root);
		const std::regex pattern(R"re((?:return|refusal =|Refuse\()\s*(?:[^;"]*\? )?"([a-z]+(?:-[a-z]+)*)"(?: : "([a-z-]+)")?)re");
		std::set<std::string> ids;
		for (const char* file : { "craft.cpp", "skills.cpp", "engine.cpp" }) {
			const auto text = *ReadFile(fs::path(POT_CORE) / "src" / file);
			for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) {
				ids.insert((*it)[1]);
				if ((*it)[2].matched)
					ids.insert((*it)[2]);
			}
		}
		CHECK(ids.size() > 35);
		for (const auto& id : ids)
			Check(engine.GetContent().strings.contains("refuse." + id), "text for refusal " + id, __LINE__);
	}

	void TestJsonc()
	{
		const auto json = ParseJsonc("// top\n{ \"a\": 1, /* x */ \"b\": [1, 2,], \"url\": \"http://x\", }");
		CHECK_EQ(json["b"].size(), 2u);
		CHECK_EQ(json["url"].get<std::string>(), "http://x");
		try {
			(void)ParseJsonc("{\n\"a\": 1\n\"b\": 2 }");
			CHECK(false);
		} catch (const std::exception& e) {
			CHECK(std::string(e.what()).find("3") != std::string::npos);
		}
	}

	// ---- Crafting ---------------------------------------------------------------------------

	void TestCurrencies()
	{
		Game        g;
		const auto& c = g.engine.GetContent();
		for (const char* id : { "breath", "touch", "favour", "formula", "blessing", "whim", "bargain" })
			for (int t = 0; t < kTierCount; ++t)
				g.Give(MakeKey("currency", id, t));
		for (const char* id : { "rest", "bond", "hunger", "luck", "brand" })
			g.Give(MakeKey("currency", id));

		for (int i = 0; i < 60; ++i) {
			const int  tier = i % 10;
			const auto uid = g.Make(i % 2 ? "sword" : "body-heavy", tier);
			CHECK_EQ(Error(g.Use("breath", tier, uid)), "");
			CHECK(g.At(uid).rarity == Rarity::Magic);
			CHECK_EQ(g.At(uid).mods.size(), 1u);
			CHECK_EQ(Error(g.Use("touch", tier, uid)), "");
			CHECK_EQ(g.At(uid).mods.size(), 2u);
			CHECK_EQ(Sides(g.At(uid), c, true), 1);
			CHECK_EQ(Error(g.Use("touch", tier, uid)), "no-room");
			CHECK_EQ(Error(g.Use("whim", tier, uid)), "");
			CHECK_EQ(g.At(uid).mods.size(), 2u);
			CHECK_EQ(Error(g.Use("favour", tier, uid)), "");
			CHECK(g.At(uid).rarity == Rarity::Rare);
			CHECK_EQ(g.At(uid).mods.size(), 3u);
			CHECK(!g.At(uid).title.empty());
			CHECK_EQ(Error(g.Use("blessing", tier, uid)), "");
			CHECK_EQ(Sides(g.At(uid), c, true), 2);
			CHECK_EQ(Sides(g.At(uid), c, false), 2);
			CHECK_EQ(Error(g.Use("blessing", tier, uid)), "no-room");
			CHECK_EQ(Error(g.Use("bargain", tier, uid)), "");
			CHECK_EQ(g.At(uid).mods.size(), 4u);
			std::set<std::string> ids;
			for (const auto& m : g.At(uid).mods) {
				CHECK(ids.insert(m.id).second);
				CHECK(m.tier >= tier);
				const auto& range = *c.modifiers.Find(m.id)->tiers[static_cast<std::size_t>(m.tier)];
				CHECK(m.value >= range.min && m.value <= range.max);
			}
			CHECK_EQ(Error(g.Use("hunger", -1, uid)), "");
			CHECK_EQ(g.At(uid).mods.size(), 3u);
			CHECK(g.At(uid).rarity == Rarity::Rare);
			CHECK_EQ(Error(g.Use("rest", -1, uid)), "");
			CHECK(g.At(uid).rarity == Rarity::Normal && g.At(uid).mods.empty());
			CHECK_EQ(Error(g.Use("formula", tier, uid)), "");
			CHECK(Sides(g.At(uid), c, true) == 2 && Sides(g.At(uid), c, false) == 2);
			g.Give(MakeKey("currency", "bargain", tier), 1);
		}
	}

	void TestWindows()
	{
		Game        g;
		const auto& c = g.engine.GetContent();
		const int   expected[10][2]{ { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }, { 4, 8 }, { 5, 9 }, { 6, 9 }, { 7, 9 }, { 8, 9 }, { 9, 9 } };
		for (int t = 0; t < kTierCount; ++t) {
			const auto uid = g.Make("sword", t);
			const auto plan = g.Ask({ { "op", "craft.plan" }, { "action", { { "type", "currency" }, { "currency", "breath" }, { "tier", t }, { "item", uid } } } })["plan"];
			int        best = 99, worst = -1;
			double     total = 0;
			for (const auto& o : plan["odds"]) {
				best = std::min(best, o["tier"].get<int>());
				worst = std::max(worst, o["tier"].get<int>());
				total += o["percent"].get<double>();
			}
			CHECK_EQ(best, expected[t][0]);
			CHECK_EQ(worst, expected[t][1]);
			CHECK(std::abs(total - 100) < 1e-6);
		}
		// A better currency can't put a modifier above the item's own tier.
		const auto uid = g.Make("sword", 6, Rarity::Rare);
		for (const auto& o : Candidates(g.At(uid), { 0, 4 }, c, g.engine.GetSettings()))
			CHECK(o.tier >= 6);
		// And it doesn't work on a worse item at all, unless that rule is off.
		const auto plain = g.Make("sword", 8);
		g.Give("currency:breath:5");
		CHECK_EQ(Error(g.Use("breath", 5, plain)), "above-station");
		CHECK(g.Ask({ { "op", "settings.set" }, { "setting", "crafting.currencyNeedsItemTier" }, { "value", false } })["ok"].get<bool>());
		CHECK_EQ(Error(g.Use("breath", 5, plain)), "");
	}

	void TestOddsMatchRolls()
	{
		// The odds shown are the odds used: roll many times and compare.
		Game       g;
		const auto uid = g.Make("sword", 0, Rarity::Magic);
		const auto odds = Candidates(g.At(uid), { 0, 4 }, g.engine.GetContent(), g.engine.GetSettings());
		std::map<std::string, int> seen;
		Rng                        rng(5);
		constexpr int              n = 60000;
		for (int i = 0; i < n; ++i) {
			Item copy = g.At(uid);
			AddRandom(copy, { 0, 4 }, g.engine.GetContent(), g.engine.GetSettings(), rng);
			++seen[copy.mods[0].id + std::to_string(copy.mods[0].tier)];
		}
		for (const auto& o : odds) {
			const double actual = 100.0 * seen[o.modifier->id + std::to_string(o.tier)] / n;
			Check(std::abs(actual - o.percent) < 0.5, o.modifier->id + " odds", __LINE__);
		}
	}

	void TestRefusalsCostNothing()
	{
		Game g;
		for (const auto& c : g.engine.GetContent().currencies.All())
			g.Give(MakeKey("currency", c.id, c.tiered ? 9 : -1), 5);
		g.Give("shard:sharp:9", 5);
		g.Give("augment:ember:9", 5);
		const auto normal = g.Make("sword", 9), rare = g.Make("sword", 9, Rarity::Rare), armour = g.Make("body-heavy", 9), locked = g.Make("sword", 9, Rarity::Rare, 5);
		g.At(locked).locked = true;
		g.At(locked).mods = { { "sharp", 9, 5, false } };
		const auto unique = g.Make("sword", 9, Rarity::Unique);
		const std::vector<std::pair<Json, std::string>> cases{
			{ { { "type", "nonsense" } }, "unknown-action" },
			{ { { "type", "currency" }, { "currency", "nope" }, { "item", normal } }, "unknown-material" },
			{ { { "type", "currency" }, { "currency", "breath" }, { "tier", 9 }, { "item", 9999 } }, "no-item" },
			{ { { "type", "currency" }, { "currency", "breath" }, { "tier", 9 }, { "item", rare } }, "needs-normal" },
			{ { { "type", "currency" }, { "currency", "touch" }, { "tier", 9 }, { "item", rare } }, "needs-magic" },
			{ { { "type", "currency" }, { "currency", "blessing" }, { "tier", 9 }, { "item", normal } }, "needs-rare" },
			{ { { "type", "currency" }, { "currency", "rest" }, { "item", normal } }, "needs-magic-or-rare" },
			{ { { "type", "currency" }, { "currency", "hunger" }, { "item", rare } }, "no-modifiers" },
			{ { { "type", "currency" }, { "currency", "luck" }, { "item", rare } }, "no-modifiers" },
			{ { { "type", "currency" }, { "currency", "blessing" }, { "tier", 9 }, { "item", locked } }, "locked" },
			{ { { "type", "currency" }, { "currency", "brand" }, { "item", locked } }, "locked" },
			{ { { "type", "currency" }, { "currency", "blessing" }, { "tier", 9 }, { "item", unique } }, "unique" },
			{ { { "type", "currency" }, { "currency", "bond" }, { "item", g.Make("ring", 9) } }, "no-sockets-here" },
			{ { { "type", "currency" }, { "currency", "breath" }, { "tier", 8 }, { "item", normal } }, "above-station" },
			{ { { "type", "currency" }, { "currency", "breath" }, { "tier", 8 }, { "item", g.Make("sword", 8) } }, "missing-materials" },
			{ { { "type", "shard" }, { "modifier", "sharp" }, { "tier", 9 }, { "item", armour } }, "does-not-fit" },
			{ { { "type", "shard" }, { "modifier", "sharp" }, { "tier", 9 }, { "item", normal } }, "needs-magic-or-rare" },
			{ { { "type", "shard" }, { "modifier", "sharp" }, { "tier", 8 }, { "item", rare } }, "above-item" },
			{ { { "type", "shard" }, { "modifier", "dawnforged" }, { "tier", 4 }, { "item", rare } }, "unknown-material" },
			{ { { "type", "augment" }, { "augment", "ember" }, { "tier", 9 }, { "item", normal }, { "socket", 0 } }, "no-socket" },
			{ { { "type", "combine" }, { "key", "currency:rest" }, { "count", 1 } }, "cannot-combine" },
			{ { { "type", "combine" }, { "key", "currency:breath:0" }, { "count", 1 } }, "best-tier" },
			{ { { "type", "temper" }, { "item", g.Make("ring", 9) } }, "cannot-temper" },
			{ { { "type", "reforge" }, { "item", g.Make("sword", 0) } }, "best-tier" },
			{ { { "type", "salvage" }, { "items", Json::array() } }, "no-item" },
		};
		const auto before = g.engine.SaveGame().dump();
		for (const auto& [action, expected] : cases)
			CHECK_EQ(Error(g.Do(action)), expected);
		CHECK(g.engine.SaveGame().dump() == before);  // wallet, items and both random streams are untouched
	}

	void TestStation()
	{
		Game       g;
		const auto sword = g.Make("sword", 5);
		g.Give("currency:breath:5");
		g.Give("currency:breath:6");
		const Json use{ { "type", "currency" }, { "currency", "breath" }, { "tier", 5 }, { "item", sword } };
		const Json combine{ { "type", "combine" }, { "key", "currency:breath:6" }, { "count", 1 } };
		const auto planned = [&](const Json& a_action) { return g.Ask({ { "op", "craft.plan" }, { "action", a_action } })["plan"]["refusal"].get<std::string>(); };
		const auto rule = [&](const char* a_value) { CHECK(g.Ask({ { "op", "settings.set" }, { "setting", "crafting.station" }, { "value", a_value } })["ok"]); };

		g.engine.SetStation(false);
		CHECK_EQ(planned(use), "needs-station");
		CHECK_EQ(g.Do(use)["error"].get<std::string>(), "needs-station");
		CHECK_EQ(g.engine.GetState().Count("currency:breath:5"), 100);
		CHECK(g.Do(combine)["ok"]);
		rule("everything");
		CHECK_EQ(g.Do(combine)["error"].get<std::string>(), "needs-station");
		rule("nothing");
		CHECK_EQ(planned(use), "");
		rule("items");
		g.engine.SetStation(true);
		CHECK(g.Do(use)["ok"]);
	}

	void TestExactChoiceRoute()
	{
		// Four chosen modifiers through fragments alone, then an upgrade of one of them.
		Game       g;
		const auto uid = g.Make("sword", 3);
		for (const char* id : { "breath", "favour" })
			g.Give(MakeKey("currency", id, 3));
		g.Give("currency:hunger", 100);
		CHECK_EQ(Error(g.Use("breath", 3, uid)), "");
		CHECK_EQ(Error(g.Use("favour", 3, uid)), "");
		while (!g.At(uid).mods.empty())
			CHECK_EQ(Error(g.Use("hunger", -1, uid)), "");
		for (const char* id : { "sharp", "weighty", "of-the-quick-hand", "of-thirst" }) {
			g.Give(MakeKey("shard", id, 5));
			CHECK_EQ(Error(g.Do({ { "type", "shard" }, { "modifier", id }, { "tier", 5 }, { "item", uid } })), "");
		}
		g.Give("shard:burning:5");
		CHECK_EQ(Error(g.Do({ { "type", "shard" }, { "modifier", "ember" }, { "tier", 5 }, { "item", uid } })), "no-prefix-room");
		CHECK_EQ(Error(g.Do({ { "type", "shard" }, { "modifier", "sharp" }, { "tier", 5 }, { "item", uid } })), "not-better");
		g.Give("shard:sharp:3");
		CHECK_EQ(Error(g.Do({ { "type", "shard" }, { "modifier", "sharp" }, { "tier", 3 }, { "item", uid } })), "");
		CHECK_EQ(g.At(uid).mods.size(), 4u);
		CHECK_EQ(g.At(uid).mods[0].tier, 3);
	}

	void TestSocketsAndAugments()
	{
		Game       g;
		const auto uid = g.Make("sword", 5, Rarity::Unique);
		g.Give("currency:bond", 31);
		for (int i = 0; i < 5; ++i)
			CHECK_EQ(Error(g.Use("bond", -1, uid)), "");
		CHECK_EQ(g.engine.GetState().Count("currency:bond"), 0);  // 1 + 2 + 4 + 8 + 16
		g.Give("currency:bond", 100);
		CHECK_EQ(Error(g.Use("bond", -1, uid)), "sockets-full");
		g.Give("augment:ember:5");
		g.Give("augment:ember:4");
		const auto put = [&](int a_tier) { return Error(g.Do({ { "type", "augment" }, { "augment", "ember" }, { "tier", a_tier }, { "item", uid }, { "socket", 2 } })); };
		CHECK_EQ(put(4), "above-item");
		CHECK_EQ(put(5), "");
		CHECK_EQ(put(5), "not-better");
		CHECK(g.engine.Totals({ uid }).at("fireHit") > 0);
		// Body armour takes two, other armour one, and jewellery none until the setting says so.
		const auto body = g.Make("body-heavy", 5), boots = g.Make("boots-light", 5), ring = g.Make("ring", 5);
		CHECK_EQ(Error(g.Use("bond", -1, body)), "");
		CHECK_EQ(Error(g.Use("bond", -1, body)), "");
		CHECK_EQ(Error(g.Use("bond", -1, body)), "sockets-full");
		CHECK_EQ(Error(g.Use("bond", -1, boots)), "");
		CHECK_EQ(Error(g.Use("bond", -1, boots)), "sockets-full");
		CHECK_EQ(Error(g.Do({ { "type", "augment" }, { "augment", "ember" }, { "tier", 5 }, { "item", body }, { "socket", 1 } })), "");
		CHECK_EQ(Error(g.Use("bond", -1, ring)), "no-sockets-here");
		g.Ask({ { "op", "settings.set" }, { "setting", "sockets.jewellery" }, { "value", 1 } });
		CHECK_EQ(Error(g.Use("bond", -1, ring)), "");
	}

	void TestCombineTemperReforgeSalvage()
	{
		Game g;
		g.Skills(20);
		g.Give("currency:breath:9", 9);
		CHECK_EQ(Error(g.Do({ { "type", "combine" }, { "key", "currency:breath:9" }, { "count", 2 } })), "");
		CHECK_EQ(g.engine.GetState().Count("currency:breath:9"), 1);
		CHECK_EQ(g.engine.GetState().Count("currency:breath:8"), 2);
		g.Skills(75);
		g.Give("currency:breath:9", 2);
		CHECK_EQ(Error(g.Do({ { "type", "combine" }, { "key", "currency:breath:9" }, { "count", 1 } })), "");
		CHECK_EQ(g.engine.GetState().Count("currency:breath:9"), 0);

		const auto uid = g.Make("sword", 9, Rarity::Rare);
		g.At(uid).mods = { { "sharp", 9, 7, false } };
		g.Give("scrap:9", 1000);
		g.Give("scrap:8", 1000);
		for (int i = 0; i < 6; ++i)
			CHECK_EQ(Error(g.Do({ { "type", "temper" }, { "item", uid } })), "");
		CHECK_EQ(Error(g.Do({ { "type", "temper" }, { "item", uid } })), "fully-tempered");
		CHECK_EQ(Error(g.Do({ { "type", "reforge" }, { "item", uid } })), "");
		CHECK_EQ(g.At(uid).tier, 8);
		CHECK_EQ(g.At(uid).name, "Steel Sword");
		CHECK_EQ(g.At(uid).mods[0].tier, 9);  // modifiers keep their old tier

		g.Ask({ { "op", "loadout.weapon" }, { "loadout", 0 }, { "hand", "main" }, { "item", uid } });
		CHECK_EQ(Error(g.Do({ { "type", "salvage" }, { "items", { uid } } })), "in-use");
		g.Ask({ { "op", "loadout.weapon" }, { "loadout", 0 }, { "hand", "main" }, { "item", 0 } });
		const auto before = g.engine.GetState().Count("scrap:8");
		CHECK_EQ(Error(g.Do({ { "type", "salvage" }, { "items", { uid } } })), "");
		CHECK_EQ(g.engine.GetState().Count("scrap:8"), before + 5);
		CHECK(!g.engine.GetState().items.contains(uid));
	}

	void TestFinalCraft()
	{
		Game g;
		g.Give("currency:brand", 5000);
		std::set<std::string> seen;
		for (int i = 0; i < 400; ++i) {
			const auto uid = g.Make("sword", 3, Rarity::Rare);
			g.At(uid).mods = { { "sharp", 3, 40, false }, { "weighty", 3, 25, false }, { "of-the-quick-hand", 3, 13, false }, { "of-thirst", 3, 7, false } };
			const auto reply = g.Use("brand", -1, uid);
			CHECK_EQ(Error(reply), "");
			const auto& item = g.At(uid);
			CHECK(item.locked);
			seen.insert(item.fate);
			if (item.fate == "overfilled")
				CHECK_EQ(item.mods.size(), 5u);
			if (item.fate == "withered")
				CHECK_EQ(item.mods.size(), 3u);
			if (item.fate == "risen")
				CHECK_EQ(item.mods[0].value, 50);
			CHECK_EQ(Error(g.Use("brand", -1, uid)), "locked");
		}
		CHECK_EQ(seen.size(), g.engine.GetContent().outcomes.All().size());
		// Uniques take it too, but never gain or reroll modifiers.
		const auto plan = g.Ask({ { "op", "craft.plan" }, { "action", { { "type", "currency" }, { "currency", "brand" }, { "item", g.Make("sword", 3, Rarity::Unique) } } } })["plan"];
		CHECK_EQ(plan["refusal"].get<std::string>(), "");
		for (const auto& o : plan["outcomes"])
			CHECK(o["id"] != "overfilled" && o["id"] != "remade");
	}

	// ---- Skills -----------------------------------------------------------------------------

	void TestTomesAndSoulGems()
	{
		Game g;
		g.Skills(45);  // qualifies for level 10
		g.Give("tome:6");
		g.Give("tome:15");
		const auto inscribe = [&](int a_tome) { return Error(g.Do({ { "type", "inscribe-skill" }, { "skill", "firebolt" }, { "tome", a_tome } })); };
		CHECK_EQ(inscribe(6), "");
		CHECK_EQ(g.engine.GetState().skills.at("firebolt"), 6);
		CHECK_EQ(inscribe(6), "not-better");
		CHECK_EQ(inscribe(15), "");
		CHECK_EQ(g.engine.GetState().skills.at("firebolt"), 10);
		CHECK_EQ(inscribe(15), "skill-too-low");
		g.Give("soulgem:1");
		g.Give("soulgem:3");
		const auto support = [&](const char* a_id, int a_grade) { return Error(g.Do({ { "type", "inscribe-support" }, { "support", a_id }, { "grade", a_grade } })); };
		CHECK_EQ(support("second-voice", 1), "soul-gem-too-weak");
		CHECK_EQ(support("twin-paths", 1), "");
		CHECK_EQ(support("twin-paths", 3), "");
		CHECK_EQ(support("twin-paths", 1), "not-better");
	}

	void TestLoadouts()
	{
		Game  g;
		auto& s = g.engine.GetState();
		s.skills = { { "firebolt", 1 }, { "fireball", 5 }, { "fast-healing", 1 } };
		for (const auto& support : g.engine.GetContent().supports.All())
			s.supports[support.id] = 6;
		const auto sword = g.Make("sword", 9, Rarity::Normal, 3), shield = g.Make("shield-heavy", 9, Rarity::Normal, 2), bow = g.Make("bow", 9, Rarity::Normal, 5);
		const auto weapon = [&](int a_l, const char* a_hand, std::uint64_t a_uid) { return Error(g.Ask({ { "op", "loadout.weapon" }, { "loadout", a_l }, { "hand", a_hand }, { "item", a_uid } })); };
		const auto skill = [&](int a_l, const char* a_slot, const char* a_id) { return Error(g.Ask({ { "op", "loadout.skill" }, { "loadout", a_l }, { "slot", a_slot }, { "skill", a_id } })); };
		const auto support = [&](int a_l, const char* a_hand, int a_socket, const char* a_id) { return Error(g.Ask({ { "op", "loadout.support" }, { "loadout", a_l }, { "hand", a_hand }, { "socket", a_socket }, { "support", a_id } })); };

		// An empty hand can cast or punch, but it has no sockets and can't swing a sword.
		s.skills["tavern-rules"] = s.skills["splitting-wound"] = 1;
		CHECK_EQ(skill(0, "main", "splitting-wound"), "no-weapon");
		CHECK_EQ(skill(0, "main", "firebolt"), "");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "main").skill->id, "firebolt");
		CHECK_EQ(skill(0, "main", "tavern-rules"), "");
		CHECK_EQ(skill(0, "off", "tavern-rules"), "");
		CHECK_EQ(support(0, "main", 0, "giants-grip"), "no-weapon");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "main").problem, "");
		CHECK(!s.loadouts[0].bare);
		CHECK_EQ(weapon(1, "main", sword), "");
		CHECK_EQ(weapon(1, "main", 0), "");
		CHECK(s.loadouts[1].bare);
		CHECK(!g.engine.GetLoadouts().Resolve(1, "main").skill);
		{
			const auto again = State::FromJson(s.ToJson());
			CHECK_EQ(again.loadouts[0].emptyMain, "tavern-rules");
			CHECK_EQ(again.loadouts[0].emptyOff, "tavern-rules");
			CHECK(again.loadouts[1].bare);
		}
		CHECK_EQ(weapon(0, "main", shield), "off-hand-only");
		CHECK_EQ(weapon(0, "off", bow), "two-handed");
		CHECK_EQ(weapon(0, "main", sword), "");
		CHECK_EQ(weapon(0, "off", shield), "");

		// A plain attack takes supports too, but only ones that suit an attack.
		CHECK_EQ(support(0, "main", 0, "giants-grip"), "");
		CHECK_EQ(support(0, "main", 1, "twin-paths"), "not-compatible");
		const auto basic = g.engine.GetLoadouts().Resolve(0, "main");
		CHECK_EQ(basic.skill->id, "strike");
		CHECK(std::abs(basic.stats.at("damage") - 140) < 1e-9);

		CHECK_EQ(skill(0, "main", "firebolt"), "");
		CHECK_EQ(skill(0, "off", "ice-spike"), "not-owned");
		CHECK_EQ(skill(0, "off", "fireball"), "");
		CHECK_EQ(support(0, "main", 1, "twin-paths"), "");
		CHECK_EQ(support(0, "off", 0, "twin-paths"), "already-used");  // once per loadout
		CHECK_EQ(support(0, "off", 0, "wide-horizon"), "");
		CHECK_EQ(support(0, "off", 5, "red-thirst"), "no-socket");
		CHECK_EQ(support(0, "main", 2, "twin-paths"), "");  // moves within the hand
		CHECK(g.At(sword).setups[0].supports[1].empty());

		CHECK_EQ(weapon(1, "main", sword), "");
		CHECK(!s.loadouts[1].bare);
		CHECK_EQ(weapon(1, "main", 0), "");

		const auto r = g.engine.GetLoadouts().Resolve(0, "main");
		CHECK_EQ(r.stats.at("projectiles"), 4);
		CHECK(std::abs(r.stats.at("damage") - 25 * 1.4 * 0.7) < 1e-9);

		// The same weapon can carry something else in the other loadout.
		CHECK_EQ(weapon(1, "main", sword), "");
		CHECK_EQ(skill(1, "main", "fireball"), "");
		CHECK_EQ(support(1, "main", 0, "twin-paths"), "");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "main").skill->id, "firebolt");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(1, "main").skill->id, "fireball");

		// An augment takes the socket and pushes the support out.
		g.Give("augment:ember:9");
		CHECK_EQ(Error(g.Do({ { "type", "augment" }, { "augment", "ember" }, { "tier", 9 }, { "item", sword }, { "socket", 2 } })), "");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "main").stats.at("projectiles"), 1);
		CHECK_EQ(support(0, "main", 2, "twin-paths"), "socket-has-augment");

		// A two-handed weapon carries both hands' skills and empties the off hand.
		CHECK_EQ(weapon(0, "main", bow), "");
		CHECK_EQ(s.loadouts[0].off, 0u);
		CHECK_EQ(skill(0, "main", "firebolt"), "");
		CHECK_EQ(skill(0, "off", "fireball"), "");
		CHECK_EQ(support(0, "main", 0, "wide-horizon"), "");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "off").supports.size(), 1u);
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "main").supports.size(), 0u);
		CHECK_EQ(skill(0, "power", "fast-healing"), "");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "power").skill->id, "fast-healing");

		CHECK_EQ(Error(g.Ask({ { "op", "loadout.activate" }, { "loadout", 1 } })), "");
		g.engine.GetLoadouts().Cycle();
		CHECK_EQ(s.active, 0);

		// Losing the weapon leaves no dangling reference, and the hands do what they did when they were empty.
		g.engine.Forget(bow);
		CHECK_EQ(s.loadouts[0].main, 0u);
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "main").skill->id, "tavern-rules");
		g.Skills(0);
		CHECK_EQ(weapon(0, "main", g.Make("sword", 3)), "requirement");
	}

	// ---- The skill language -----------------------------------------------------------------

	/// A small arena: the player stands at 0 and enemies stand some feet away on a line.
	struct Arena : World
	{
		struct Body
		{
			float                         at{ 0 };
			std::map<std::string, double> traits;
		};
		std::map<Who, Body>                                       bodies{ { kPlayer, {} } };
		std::vector<std::pair<double, std::function<void()>>>     timers;
		std::vector<std::pair<std::string, std::pair<Who, double>>> done;  // verb, who, amount
		double                                                    now{ 0 }, roll{ 0.5 };
		int                                                       changes{ 0 };
		std::set<std::string>                                     verbs;
		Runner                                                    runner{ *this };

		double Trait(Who a_who, const std::string& a_name) override
		{
			const auto& body = bodies[a_who];
			if (a_name == "distance")
				return std::abs(body.at - bodies[kPlayer].at);
			const auto it = body.traits.find(a_name);
			return it == body.traits.end() ? 0 : it->second;
		}
		std::vector<Who> Find(const Scene& a_scene, const std::string& a_what, double a_range) override
		{
			std::vector<Who> out;
			const float      from = a_what == "others" ? bodies[a_scene.target].at : a_scene.spot.x;
			for (const auto& [who, body] : bodies)
				if (who != kPlayer && std::abs(body.at - from) <= a_range && (a_what != "others" || who != a_scene.target) && (a_what == "corpses") == (Trait(who, "dead") != 0))
					out.push_back(who);
			return out;
		}
		Spot Place(const Scene& a_scene, const std::string& a_where, double a_distance) override
		{
			return { a_where == "target" ? bodies[a_scene.target].at : a_where == "ahead" ? static_cast<float>(a_distance) : 0.0f, 0, 0 };
		}
		Spot Where(Who a_who) override { return { bodies[a_who].at, 0, 0 }; }
		void Act(const Scene& a_scene, const Deed& a_deed) override
		{
			done.push_back({ a_deed.step->verb, { a_scene.target, a_deed.Num("amount") } });
			verbs.insert(a_deed.step->verb);
			// What only the game knows is made up here, so the steps that wait for it run as well.
			for (const char* later : { "landing", "struck", "paid", "eaten", "none" })
				if (const auto steps = a_deed.Then(later)) {
					Scene scene = a_scene;
					scene.numbers["fall"] = 10;
					scene.numbers["weight"] = 5;
					scene.numbers["gold"] = 50;
					scene.numbers["food"] = 3;
					scene.numbers["slam"] = 1;
					After(0.5, [this, steps, scene] { runner.Run(steps, scene); });
				}
		}
		void   After(double a_seconds, std::function<void()> a_work) override { timers.emplace_back(now + a_seconds, std::move(a_work)); }
		double Now() const override { return now; }
		double Roll() override { return roll; }
		void   Changed() override { ++changes; }

		void Pass(double a_seconds)
		{
			const double end = now + a_seconds;
			for (;;) {
				const auto next = std::min_element(timers.begin(), timers.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
				if (next == timers.end() || next->first > end + 1e-9)
					break;
				auto [when, work] = std::move(*next);
				timers.erase(next);
				now = std::max(now, when);
				runner.Tick();
				work();
			}
			now = end;
			runner.Tick();
		}
		void Do(const std::string& a_steps, Scene a_scene = {})
		{
			const auto moments = ReadMoments({ { "use", ParseJsonc(a_steps) } });
			runner.Run(moments.at("use"), std::move(a_scene));
		}
		double Total(const std::string& a_verb, Who a_who) const
		{
			double sum = 0;
			for (const auto& [verb, what] : done)
				if (verb == a_verb && what.first == a_who)
					sum += what.second;
			return sum;
		}
	};

	double Sum(const std::string& a_text)
	{
		return Formula(std::string_view(a_text))([](const std::string& a_name) { return a_name == "x" ? 3.0 : a_name == "self.armour" ? 100.0 : 0.0; }, [] { return 0.25; });
	}

	void TestFormulas()
	{
		CHECK_EQ(Sum("1 + 2 * 3"), 7);
		CHECK_EQ(Sum("(1 + 2) * 3 - -1"), 10);
		CHECK_EQ(Sum("10 - 4 - 3"), 3);
		CHECK_EQ(Sum("x * (1 + self.armour / 200)"), 4.5);
		CHECK_EQ(Sum("if(x >= 3 && !(x != 3), 8, 9)"), 8);
		CHECK_EQ(Sum("x < 3 || nothing"), 0);
		CHECK_EQ(Sum("min(x, 2) + max(x, 2) + floor(2.9) + sqrt(16)"), 11);
		CHECK_EQ(Sum("random(10, 20)"), 12.5);
		CHECK_EQ(Sum("5 / 0 + 7 % 4"), 3);
		for (const char* bad : { "", "1 +", "(1", "foo(1)", "min(1)", "1 2", "a b", "1 + * 2", "min(1, 2" }) {
			bool threw = false;
			try {
				Formula f{ std::string_view(bad) };
			} catch (const std::exception&) {
				threw = true;
			}
			Check(threw, std::string("accepted the formula \"") + bad + "\"", __LINE__);
		}
	}

	void TestSteps()
	{
		Arena a;
		a.bodies[1] = { 5, {} };
		a.bodies[2] = { 8, {} };
		a.bodies[3] = { 30, {} };
		Scene scene;
		scene.target = 1;
		scene.numbers["hit"] = 10;

		a.Do(R"([{ "do": "damage", "amount": "hit * 2" }, { "do": "damage", "each": "others", "range": 5, "amount": "hit" }])", scene);
		CHECK_EQ(a.Total("damage", 1), 20);
		CHECK_EQ(a.Total("damage", 2), 10);
		CHECK_EQ(a.Total("damage", 3), 0);
		a.done.clear();

		// Repeats, waits, and what was stored before the wait.
		a.Do(R"([{ "do": "let", "name": "x", "value": 4 }, { "do": "damage", "amount": "let.x + i", "after": 1, "times": 3, "every": 0.5 }])", scene);
		CHECK_EQ(a.done.size(), 0u);
		a.Pass(1);
		CHECK_EQ(a.Total("damage", 1), 4);
		a.Pass(5);
		CHECK_EQ(a.Total("damage", 1), 15);
		a.done.clear();

		// Marks count up, run out, and find their bearers.
		a.Do(R"([{ "do": "mark", "name": "wounds", "seconds": 3, "times": 4, "stacks": 3 }])", scene);
		CHECK_EQ(a.runner.Marks(1, "wounds"), 3);
		a.Do(R"([{ "do": "damage", "each": "marked:wounds", "amount": "target.wounds" }])");
		CHECK_EQ(a.done.size(), 1u);
		CHECK_EQ(a.Total("damage", 1), 3);
		a.Do(R"([{ "do": "mark", "name": "wounds", "add": "0 - 9", "seconds": 3 }])", scene);
		CHECK_EQ(a.runner.Marks(1, "wounds"), 0);
		a.Do(R"([{ "do": "mark", "name": "wounds", "seconds": 3 }])", scene);
		a.Pass(3.1);
		CHECK_EQ(a.runner.Marks(1, "wounds"), 0);
		a.done.clear();

		// Conditions are looked at when their time comes, and "each" keeps to its limit.
		a.Do(R"([{ "do": "damage", "amount": 1, "if": "target.dead", "after": 1 }])", scene);
		a.bodies[1].traits["dead"] = 1;
		a.Pass(1);
		CHECK_EQ(a.done.size(), 1u);
		a.done.clear();
		a.Do(R"([{ "do": "damage", "amount": "found", "each": "near", "at": "self", "range": 100, "most": 1 }])", scene);
		CHECK_EQ(a.done.size(), 1u);
		CHECK_EQ(a.Total("damage", 2), 2);

		// Temporary stats.
		a.Do(R"([{ "do": "boon", "stat": "armour", "amount": 5, "seconds": 2, "stacks": 3, "times": 5 }, { "do": "boon", "stat": "armour", "amount": 1, "seconds": 9 }])");
		CHECK_EQ(a.runner.Stats().at("armour"), 11);  // the last one pushed out one of the three
		a.Pass(2.5);
		CHECK_EQ(a.runner.Stats()["armour"], 1);

		// Gauges fill, wait, fall, and never leave their range.
		a.runner.SetGauges({ { "rage", "Fury", "", 30, 10, 2, false, true, { { "attackDamage", 1 } } } });
		a.Do(R"([{ "do": "gauge", "name": "rage", "add": 50 }])");
		CHECK_EQ(a.runner.GetGauge("rage"), 30);
		CHECK_EQ(a.runner.Stats().at("attackDamage"), 30);
		a.Pass(1.9);
		CHECK_EQ(a.runner.GetGauge("rage"), 30);
		for (int i = 0; i < 12; ++i)
			a.Pass(0.1);
		CHECK(a.runner.GetGauge("rage") < 30 && a.runner.GetGauge("rage") > 15);
		a.Pass(10);
		CHECK_EQ(a.runner.GetGauge("rage"), 0);

		// The barrier takes damage first, and runs out.
		a.Do(R"([{ "do": "barrier", "amount": 25, "seconds": 3 }])");
		CHECK_EQ(a.runner.UseBarrier(10), 10);
		CHECK_EQ(a.runner.UseBarrier(40), 15);
		a.Do(R"([{ "do": "barrier", "amount": 25, "seconds": 3 }])");
		a.Pass(4);
		CHECK_EQ(a.runner.Barrier(), 0);

		// Clearing forgets the steps still to come.
		a.done.clear();
		a.Do(R"([{ "do": "damage", "amount": 1, "after": 1 }])", scene);
		a.runner.Clear();
		a.Pass(5);
		CHECK_EQ(a.done.size(), 0u);

		// Mistakes are named when the file is read.
		const auto wrong = [](const char* a_steps) {
			try {
				Vocabulary known{ {}, { "rage" }, { "armour" }, { "more" }, {} };
				const auto moments = ReadMoments({ { "hit", ParseJsonc(a_steps) } });
				Learn(moments, known);
				return CheckMoments(moments, known);
			} catch (const std::exception& e) {
				return std::string(e.what());
			}
		};
		CHECK_EQ(wrong(R"([{ "do": "damage", "amount": "hit * v.more + rage" }, { "do": "mark", "name": "a", "seconds": 1 }, { "do": "unmark", "name": "a" }])"), "");
		for (const char* bad : { R"({})", R"([{}])", R"([{ "do": "dance" }])", R"([{ "do": "damage" }])", R"([{ "do": "damage", "amount": "v.less" }])", R"([{ "do": "damage", "amount": 1, "loud": 1 }])",
				 R"([{ "do": "damage", "amount": 1, "element": "cheese" }])", R"([{ "do": "damage", "amount": 1, "each": "marked:nobody" }])", R"([{ "do": "gauge", "name": "x", "add": 1 }])",
				 R"([{ "do": "boon", "stat": "x", "amount": 1, "seconds": 1 }])", R"([{ "do": "unmark", "name": "x" }])", R"([{ "do": "pick" }])", R"([{ "do": "damage", "amount": "target.hat" }])" })
			Check(!wrong(bad).empty(), std::string("accepted the steps ") + bad, __LINE__);
	}

	/// Runs everything every skill and support can do, and checks what the texts promise.
	void TestEverySkill()
	{
		Game        g;
		const auto& c = g.engine.GetContent();
		std::set<std::string> verbs;
		int                   fresh = 0;
		const auto            texts = [&](const std::string& a_id, const std::string& a_text, const auto& a_values, bool a_skill) {
			static const std::regex name(R"(\{(\w+)\})");
			for (std::sregex_iterator it(a_text.begin(), a_text.end(), name), end; it != end; ++it) {
				const std::string what = (*it)[1];
				Check(a_values.contains(what) || (a_skill && Contains({ "damage", "area", "projectiles", "cost", "cooldown" }, what)), a_id + " mentions {" + what + "}, which it doesn't have", __LINE__);
			}
		};
		std::vector<std::pair<const Support*, int>> all;
		for (const auto& support : c.supports.All()) {
			texts(support.id, support.description, support.values, false);
			all.emplace_back(&support, 6);
		}
		for (const auto& skill : c.skills.All()) {
			texts(skill.id, skill.description, skill.values, true);
			if (!skill.enabled)
				continue;
			fresh += !skill.moments.empty();
			Check(!skill.form.empty() || !skill.moments.empty(), skill.id + " does nothing", __LINE__);
			Check(skill.trigger != "always" || (skill.reserve > 0 && skill.reserve <= 50), skill.id + " needs a sensible reserve", __LINE__);
			Check(!skill.requirement.empty() || skill.damage == 0, skill.id + " has no requirement", __LINE__);
			const bool attack = Contains({ "swing", "shot" }, skill.trigger);
			Check(!attack || !skill.weapons.empty(), skill.id + " needs weapons", __LINE__);
			for (const auto& weapon : skill.weapons)
				Check(weapon == "unarmed" || std::any_of(c.classes.All().begin(), c.classes.All().end(), [&](const auto& cls) { return cls.id == weapon || Contains(cls.tags, weapon); }), skill.id + " needs the unknown weapon " + weapon, __LINE__);

			for (const double roll : { 0.0, 0.5, 0.999 }) {
				Arena a;
				a.roll = roll;
				a.runner.SetGauges(c.gauges.All());
				a.bodies[Arena::kPlayer].traits = { { "health", 80 }, { "healthMax", 100 }, { "healthPart", 80 }, { "magicka", 50 }, { "stamina", 50 }, { "gold", 900 }, { "speed", 5 }, { "hidden", roll == 0.5 }, { "sinceBlock", 0.5 }, { "sinceShot", 9 }, { "still", 3 }, { "burden", 350 }, { "burdenPart", 110 }, { "enemies", 3 } };
				for (Who who = 1; who < 6; ++who)
					a.bodies[who] = { static_cast<float>(who) * 3, { { "health", 50 }, { "healthMax", 100 }, { "healthPart", roll == 0 ? 10 : 50 }, { "size", 1 }, { "armour", 100 }, { "armoured", 1 }, { "human", 1 }, { "level", 10 }, { "speed", 6 }, { "burning", 1 }, { "dead", who == 5 } } };
				Scene scene;
				auto  resolved = Loadouts::Resolve(skill, 10, all);
				scene.skill = std::make_shared<ResolvedSkill>(std::move(resolved));
				scene.target = 1;
				scene.spot = a.Where(1);
				scene.numbers = { { "hit", 20 }, { "blow", 20 }, { "taken", 15 }, { "melee", roll > 0.4 }, { "heavy", roll > 0.4 }, { "fall", 12 } };
				for (int round = 0; round < 6; ++round) {
					for (const auto& moment : MomentNames())
						a.runner.Moment(moment, scene);
					a.Pass(0.3);
				}
				a.Pass(130);
				Check(a.timers.size() < 5, skill.id + " never ends", __LINE__);
				verbs.insert(a.verbs.begin(), a.verbs.end());
				for (const auto& [verb, what] : a.done)
					Check(std::isfinite(what.second) && std::abs(what.second) < 1e7, skill.id + ": " + verb + " with " + std::to_string(what.second), __LINE__);
			}
		}
		CHECK(fresh > 100);
		// No step is left without a skill that uses it, so none goes untested in the game either.
		for (const auto& verb : Verbs())
			Check(verbs.contains(verb.id) || Contains({ "all", "pick", "let", "mark", "unmark", "gauge", "boon", "barrier" }, verb.id), std::string("no skill uses ") + verb.id, __LINE__);
	}

	void TestAlwaysOn()
	{
		Game  g;
		auto& s = g.engine.GetState();
		const auto always = [&](const char* a_skill, bool a_on) { return Error(g.Ask({ { "op", "loadout.always" }, { "loadout", 0 }, { "skill", a_skill }, { "on", a_on } })); };
		CHECK_EQ(always("do-not-touch", true), "not-owned");
		for (const char* id : { "do-not-touch", "last-save", "warm-welcome", "grave-interest", "soul-tax", "firebolt" })
			s.skills[id] = 3;
		CHECK_EQ(always("firebolt", true), "not-owned");
		CHECK_EQ(always("do-not-touch", true), "");
		CHECK_EQ(always("last-save", true), "");       // 40
		CHECK_EQ(always("warm-welcome", true), "");    // 70
		CHECK_EQ(always("grave-interest", true), "");  // 90
		CHECK_EQ(always("soul-tax", true), "too-much-reserved");
		const auto loadouts = g.engine.GetLoadouts();
		CHECK_EQ(loadouts.Reserved(0, "magicka"), 90);
		CHECK_EQ(loadouts.Reserved(0, "stamina"), 25);
		CHECK_EQ(loadouts.Always(0).size(), 4u);
		CHECK_EQ(always("last-save", false), "");
		CHECK_EQ(always("soul-tax", true), "");
		// It belongs to the loadout, survives saving, and never goes on a button.
		CHECK_EQ(loadouts.Always(1).size(), 0u);
		const auto save = g.engine.SaveGame();
		g.engine.LoadGame(save);
		CHECK_EQ(g.engine.GetLoadouts().Always(0).size(), 4u);
		CHECK_EQ(Error(g.Ask({ { "op", "loadout.skill" }, { "loadout", 0 }, { "slot", "power" }, { "skill", "soul-tax" } })), "wrong-weapon");
		// Swings need a hand, and bare hands need empty ones.
		s.skills["runaway-edge"] = s.skills["tavern-rules"] = 1;
		CHECK_EQ(Error(g.Ask({ { "op", "loadout.skill" }, { "loadout", 0 }, { "slot", "middle" }, { "skill", "runaway-edge" } })), "wrong-weapon");
		CHECK_EQ(Error(g.Ask({ { "op", "loadout.skill" }, { "loadout", 0 }, { "slot", "middle" }, { "skill", "tavern-rules" } })), "");
		CHECK_EQ(Error(g.Ask({ { "op", "loadout.weapon" }, { "loadout", 0 }, { "hand", "main" }, { "item", g.Make("sword", 9) } })), "");
		CHECK_EQ(g.engine.GetLoadouts().Resolve(0, "middle").problem, "wrong-weapon");
		CHECK_EQ(Error(g.Ask({ { "op", "loadout.skill" }, { "loadout", 0 }, { "slot", "main" }, { "skill", "runaway-edge" } })), "");
	}

	// ---- Loot -------------------------------------------------------------------------------

	void TestLoot()
	{
		Game        g;
		const auto& c = g.engine.GetContent();
		int         gear = 0, rares = 0, below = 0;
		std::map<std::string, long long> kinds;
		for (int i = 0; i < 6000; ++i) {
			for (const auto& drop : g.engine.RollLoot("enemy", 45)) {
				if (!drop.key.empty()) {
					CHECK_EQ(drop.uid != 0, ParseKey(drop.key).kind != "gold" && ParseKey(drop.key).kind != "soulgem");
					if (drop.uid && i % 2) {
						const auto had = g.engine.GetState().Count(drop.key);
						CHECK(g.engine.Collect(drop.uid).has_value());
						CHECK_EQ(g.engine.GetState().Count(drop.key), had + drop.count);
						CHECK(!g.engine.Collect(drop.uid));
					}
					const auto key = ParseKey(drop.key);
					++kinds[key.kind];
					if (key.kind == "currency" && c.currencies.Find(key.id)->tiered)
						CHECK(key.tier >= 5 && key.tier <= 8);
					continue;
				}
				++gear;
				CHECK(drop.item.uid != 0);
				CHECK(drop.item.tier >= 5 && drop.item.tier <= 8);
				below += drop.item.tier > 5;
				if (drop.item.rarity == Rarity::Rare) {
					++rares;
					CHECK(drop.item.mods.size() >= 3 && drop.item.mods.size() <= 4);
				}
				for (const auto& m : drop.item.mods)
					CHECK(m.tier >= drop.item.tier);
				g.engine.Forget(drop.item.uid);
			}
		}
		CHECK_EQ(kinds.size(), 7u);
		CHECK(gear > 2000);
		CHECK(std::abs(100.0 * rares / gear - 7) < 1.5);
		CHECK(below > gear / 3 && below < gear * 2 / 3);
		const auto adopted = g.engine.Adopt(*g.engine.GetCatalogue().Find("sword-8"), 12, Rarity::Magic);
		CHECK(g.At(adopted).tier == 8 && !g.At(adopted).mods.empty());
		CHECK_EQ(c.TierForLevel(1), 9);
		CHECK_EQ(c.TierForLevel(89), 1);
		CHECK_EQ(c.TierForLevel(100), 0);
		g.Ask({ { "op", "settings.set" }, { "setting", "loot.quantity" }, { "value", 0 } });
		for (int i = 0; i < 100; ++i)
			CHECK(g.engine.RollLoot("dragon", 45).empty());
	}

	void TestTierGaps()
	{
		Game       g;
		const auto& c = g.engine.GetContent();
		std::vector<Base> bases;
		for (const auto& [cls, tier] : std::vector<std::pair<std::string, int>>{ { "sword", 8 }, { "sword", 5 }, { "bow", 9 } }) {
			Base b;
			b.key = cls + std::to_string(tier);
			b.name = cls;
			b.cls = b.family = cls;
			b.tier = tier;
			bases.push_back(b);
		}
		FillTierGaps(bases, c);
		CHECK_EQ(bases.size(), 20u);  // both classes that exist, in every tier
		Catalogue catalogue;
		catalogue.Set(bases);
		CHECK_EQ(catalogue.InFamily("sword", 7)->name, "Reinforced sword");
		CHECK_EQ(catalogue.InFamily("sword", 7)->key, "sword8@7");
		CHECK_EQ(catalogue.InFamily("sword", 9)->name, "Worn sword");
		CHECK_EQ(catalogue.InFamily("sword", 0)->key, "sword5@0");
		CHECK_EQ(catalogue.InFamily("bow", 0)->name, "Peerless bow");
	}

	void TestFilter()
	{
		Game       g;
		const auto rare = g.Make("sword", 9, Rarity::Rare), plain = g.Make("sword", 9);
		std::vector<LootLine> lines{ { "a", plain, "", "", "", 1, 5 }, { "b", 0, "currency:luck", "", "", 2, 0 }, { "c", rare, "", "", "", 1, 5 }, { "d", 0, "", "potion", "Potion of Health", 1, 20 } };
		auto view = g.engine.LootView(lines);
		CHECK_EQ(view["hidden"].get<int>(), 1);  // a plain Iron sword at level 50
		CHECK_EQ(view["lines"][0]["ref"].get<std::string>(), "c");
		CHECK_EQ(view["lines"][1]["name"].get<std::string>(), "Nocturnal's Luck");
		CHECK_EQ(view["lines"].back()["ref"].get<std::string>(), "d");

		CHECK_EQ(Error(g.Ask({ { "op", "filter.select" }, { "filter", "everything" } })), "");
		CHECK_EQ(g.engine.LootView(lines)["hidden"].get<int>(), 0);

		// A typo is refused instead of hiding things, and a good filter is saved and used.
		Json mine{ { "name", "My ../ Filter" }, { "rules", { { { "action", "hide" }, { "when", { { "rarty", { "rare" } } } } } } }, { "default", { { "action", "show" } } } };
		CHECK_EQ(Error(g.Ask({ { "op", "filter.save" }, { "content", mine } })), "invalid");
		mine["rules"][0]["when"] = { { "rarity", { "rare" } } };
		const auto saved = g.Ask({ { "op", "filter.save" }, { "content", mine } });
		CHECK_EQ(saved.value("active", ""), "my-filter");
		CHECK(fs::exists(g.root / "user" / "filters" / "my-filter.json"));
		CHECK_EQ(g.engine.LootView(lines)["hidden"].get<int>(), 1);
		Engine again(g.root);
		CHECK_EQ(again.GetSettings().Text("filter.active"), "my-filter");
		CHECK_EQ(Error(g.Ask({ { "op", "filter.delete" }, { "filter", "my-filter" } })), "");
		CHECK_EQ(g.engine.GetSettings().Text("filter.active"), "standard");
		CHECK_EQ(Error(g.Ask({ { "op", "filter.delete" }, { "filter", "standard" } })), "no-filter");
		CHECK(g.Ask({ { "op", "filter.preview" }, { "content", mine }, { "level", 40 } })["lines"].size() > 5);
		for (const auto& f : g.Ask({ { "op", "filter.list" } })["filters"]) {
			Problems problems;
			(void)Filter::Parse(g.Ask({ { "op", "filter.get" }, { "filter", f["id"] } })["filter"], problems);
			CHECK(problems.empty());
		}
	}

	// ---- Settings and content editing -------------------------------------------------------

	void TestSettings()
	{
		Game g;
		CHECK_EQ(Error(g.Ask({ { "op", "settings.set" }, { "setting", "combine.rate" }, { "value", 999 } })), "invalid");
		CHECK_EQ(Error(g.Ask({ { "op", "settings.set" }, { "setting", "nope" }, { "value", 1 } })), "invalid");
		CHECK_EQ(Error(g.Ask({ { "op", "settings.set" }, { "setting", "ui.scale" }, { "value", 120 } })), "");
		for (const auto& preset : g.Ask({ { "op", "settings.get" } })["presets"]) {
			const auto reply = g.Ask({ { "op", "settings.preset" }, { "preset", preset["id"] } });
			CHECK_EQ(Error(reply), "");
			CHECK(reply["rejected"].empty());
		}
		CHECK_EQ(g.engine.GetSettings().Num("ui.scale"), 120);  // presets leave the player's own screens alone
		g.Ask({ { "op", "settings.preset" }, { "preset", "relaxed" } });
		CHECK_EQ(g.engine.GetSettings().Int("combine.rate"), 3);
		CHECK_EQ(Error(g.Ask({ { "op", "settings.save-preset" }, { "name", "Mine" } })), "");
		Engine again(g.root);
		CHECK_EQ(again.GetSettings().Int("combine.rate"), 3);
		g.Ask({ { "op", "settings.reset" } });
		CHECK_EQ(g.engine.GetSettings().Int("combine.rate"), 4);
		g.Ask({ { "op", "settings.preset" }, { "preset", "mine" } });
		CHECK_EQ(g.engine.GetSettings().Int("combine.rate"), 3);

		// A broken settings file is reported and the defaults hold.
		std::ofstream(g.root / "user" / "settings.json") << "{ \"combine.rate\": ";
		Engine broken(g.root);
		CHECK_EQ(broken.GetProblems().size(), 1u);
		CHECK_EQ(broken.GetSettings().Int("combine.rate"), 4);
	}

	void TestContentEditing()
	{
		Game       g;
		const auto edit = [&](const char* a_table, const char* a_id, Json a_change) { return Error(g.Ask({ { "op", "edit.set" }, { "table", a_table }, { "entry", a_id }, { "change", a_change } })); };
		CHECK_EQ(edit("currencies", "breath", { { "name", "Morning Breath" } }), "");
		CHECK_EQ(g.engine.GetContent().currencies.Find("breath")->name, "Morning Breath");
		CHECK_EQ(edit("currencies", "breath", { { "action", "explode" } }), "invalid");
		CHECK_EQ(g.engine.GetContent().currencies.Find("breath")->action, "to-magic");
		CHECK_EQ(edit("modifiers", "sharp", { { "weight", -5 } }), "invalid");
		CHECK_EQ(edit("tiers", "3", { { "windowBest", 12 } }), "invalid");
		CHECK_EQ(edit("modifiers", "sharp", { { "enabled", false } }), "");
		Engine again(g.root);
		CHECK(!again.GetContent().modifiers.Find("sharp")->enabled);
		CHECK_EQ(Error(g.Ask({ { "op", "edit.reset" }, { "table", "modifiers" }, { "entry", "sharp" } })), "");
		CHECK(g.engine.GetContent().modifiers.Find("sharp")->enabled);
		for (const auto& table : g.Ask({ { "op", "edit.tables" } })["tables"]) {
			const auto list = g.Ask({ { "op", "edit.list" }, { "table", table["id"] } });
			CHECK_EQ(Error(list), "");
			CHECK(!list["entries"].empty());
		}
		// An add-on can add content of its own.
		std::ofstream(g.root / "addons" / "test.jsonc") << R"({ "modifiers": { "of-testing": { "name": "of Testing", "side": "suffix", "stat": "health", "groups": ["weapon"], "tiers": { "9": [1, 2] } } } })";
		g.Ask({ { "op", "reload" } });
		CHECK(g.engine.GetContent().modifiers.Find("of-testing"));
		CHECK(g.engine.GetProblems().empty());
	}

	void TestSaveRoundTrip()
	{
		Game g;
		g.Ask({ { "op", "settings.set" }, { "setting", "debug.tools" }, { "value", true } });
		g.Ask({ { "op", "debug.give-all" }, { "count", 3 } });
		for (int i = 0; i < 30; ++i)
			CHECK_EQ(Error(g.Ask({ { "op", "debug.item" }, { "level", 5 + i * 3 } })), "");
		const auto save = g.engine.SaveGame();
		// Through text, the way the save file holds it.
		g.engine.LoadGame(Json::parse(save.dump()));
		CHECK(g.engine.SaveGame() == save);
		// The same save gives the same loot.
		const auto first = g.engine.RollLoot("dragon", 60);
		const auto after = g.engine.SaveGame();
		g.engine.LoadGame(save);
		const auto second = g.engine.RollLoot("dragon", 60);
		CHECK_EQ(first.size(), second.size());
		CHECK(g.engine.SaveGame() == after);
		g.engine.LoadGame(Json::object());
		CHECK(g.engine.GetState().items.empty());
		// Requests never throw, whatever they hold.
		for (const auto& bad : { Json(), Json(5), Json::array(), Json{ { "op", 7 } }, Json{ { "op", "craft.do" }, { "action", "x" } }, Json{ { "op", "loadout.support" }, { "socket", "x" } }, Json{ { "op", "edit.set" }, { "table", "skills" } } })
			CHECK(!g.engine.Handle(bad).value("ok", true));
		CHECK_EQ(Error(g.Ask({ { "op", "debug.loot" }, { "source", "enemy" }, { "level", 30 } })), "");
	}
}

int main()
{
	const std::pair<const char*, void (*)()> tests[]{
		{ "content is clean", TestContentIsClean }, { "every item can be fully crafted", TestEveryItemCanBeFullyCrafted }, { "settings used in code exist", TestSettingsUsedInCodeExist }, { "the plugin knows every step", TestPluginKnowsEveryStep }, { "the guide is complete", TestGuideIsComplete },
		{ "every refusal has text", TestEveryRefusalHasText }, { "jsonc", TestJsonc }, { "currencies", TestCurrencies }, { "windows", TestWindows }, { "odds match rolls", TestOddsMatchRolls },
		{ "refusals cost nothing", TestRefusalsCostNothing }, { "station", TestStation }, { "exact choice route", TestExactChoiceRoute }, { "sockets and augments", TestSocketsAndAugments },
		{ "combine, temper, reforge, salvage", TestCombineTemperReforgeSalvage }, { "final craft", TestFinalCraft }, { "tomes and soul gems", TestTomesAndSoulGems }, { "loadouts", TestLoadouts },
		{ "formulas", TestFormulas }, { "steps", TestSteps }, { "every skill", TestEverySkill }, { "always on", TestAlwaysOn },
		{ "loot", TestLoot }, { "tier gaps", TestTierGaps }, { "filter", TestFilter }, { "settings", TestSettings }, { "content editing", TestContentEditing }, { "save round trip", TestSaveRoundTrip },
	};
	for (const auto& [name, run] : tests) {
		const int before = g_failed;
		try {
			run();
		} catch (const std::exception& e) {
			Check(false, std::string("threw: ") + e.what(), 0);
		}
		std::cout << (g_failed == before ? "ok    " : "FAIL  ") << name << "\n";
	}
	std::cout << g_checks << " checks, " << g_failed << " failed\n";
	return g_failed ? 1 : 0;
}
