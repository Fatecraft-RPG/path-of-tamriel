// The rules engine for a web browser, with a made-up character and stash, so the screens can be seen and tried without
// Skyrim. Everything the screens do here runs the same rules as in the game.
#include "pot/engine.h"

#include <emscripten.h>

using namespace pot;

namespace
{
	std::unique_ptr<Engine> g_engine;
	std::set<std::uint64_t> g_carried;

	/// Stands in for the gear the plugin finds in the loaded game.
	std::vector<Base> Bases(const Content& a_content)
	{
		std::vector<Base> bases;
		for (const auto& cls : a_content.classes.All()) {
			for (int tier = kWorstTier; tier >= 0; --tier) {
				Base b;
				b.key = cls.id + "-" + std::to_string(tier);
				b.tier = cls.anyTier ? -1 : tier;
				auto noun = cls.name;
				for (std::size_t i = 1; i < noun.size(); ++i)
					if (noun[i - 1] == ' ')
						noun[i] = static_cast<char>(std::toupper(noun[i]));
				b.name = cls.anyTier ? noun : a_content.tiers[static_cast<std::size_t>(tier)].name + " " + noun;
				b.cls = b.family = cls.id;
				const int strength = kWorstTier - tier;
				if (cls.group == "weapon" && !cls.anyTier)
					b.stats = { { "damage", (cls.hand == "both" ? 15 : 7) + strength * (cls.hand == "both" ? 2 : 1) }, { "speed", cls.hand == "both" ? 0.75 : 1 } };
				else if (cls.group == "armour" || cls.group == "offhand")
					b.stats = { { "armour", Contains(cls.tags, "body") ? 20 + strength * 3 : 10 + strength } };
				bases.push_back(std::move(b));
				if (cls.anyTier)
					break;
			}
		}
		return bases;
	}

	std::uint64_t Make(const std::string& a_class, int a_tier, Rarity a_rarity, int a_sockets = 0)
	{
		const LootRoller roller(g_engine->GetContent(), g_engine->GetSettings(), g_engine->GetCatalogue());
		auto             item = roller.RollGear(58, 0, g_engine->GetState().lootRng, a_tier, a_class, a_rarity);
		if (!item)
			return 0;
		item->sockets.resize(static_cast<std::size_t>(a_sockets));
		const auto uid = g_engine->Register(std::move(*item));
		g_carried.insert(uid);
		return uid;
	}

	Json Do(Json a_request) { return g_engine->Handle(a_request); }
}

extern "C"
{
	EMSCRIPTEN_KEEPALIVE void pot_start(int a_seed)
	{
		g_engine = std::make_unique<Engine>("/data");
		g_carried.clear();
		g_engine->SetCatalogue(Bases(g_engine->GetContent()));
		g_engine->NewGame(static_cast<std::uint64_t>(a_seed));
		g_engine->GetListener().items = [](const auto&, const auto& a_removed) {
			for (const auto uid : a_removed)
				g_carried.erase(uid);
			g_engine->SetCarried(g_carried);
		};
		Character character;
		character.level = 58;
		character.skills = { { "OneHanded", 71 }, { "TwoHanded", 40 }, { "Archery", 55 }, { "Block", 62 }, { "Smithing", 78 }, { "HeavyArmor", 74 }, { "LightArmor", 30 }, { "Alchemy", 52 },
			{ "Destruction", 66 }, { "Restoration", 48 }, { "Enchanting", 60 } };
		g_engine->SetCharacter(character);

		const auto sword = Make("sword", 4, Rarity::Rare, 3), shield = Make("shield-heavy", 4, Rarity::Magic, 2);
		Make("greatsword", 5, Rarity::Rare, 1);
		Make("bow", 6, Rarity::Magic);
		Make("mace", 4, Rarity::Normal);
		Make("staff", 5, Rarity::Rare, 2);
		for (const char* cls : { "helmet-heavy", "body-heavy", "gloves-heavy", "boots-heavy", "robe", "ring", "ring", "amulet", "dagger", "war-axe", "crossbow", "boots-light" })
			Make(cls, -1, g_engine->GetState().lootRng.Chance(35) ? Rarity::Rare : Rarity::Magic);
		for (const char* cls : { "sword", "helmet-light", "gloves-light", "body-light" })
			Make(cls, -1, Rarity::Normal);
		g_engine->SetCarried(g_carried);

		// Four hundred kills' worth of loot, so the stash looks like a stash.
		for (int i = 0; i < 400; ++i) {
			const int level = 12 + i / 8;
			for (auto& drop : g_engine->RollLoot("enemy", level)) {
				if (drop.key.empty())
					g_engine->Forget(drop.uid);
				else if (drop.uid)
					g_engine->Collect(drop.uid);
				else
					g_engine->GetState().Add(drop.key, drop.count);
			}
		}
		auto& state = g_engine->GetState();
		state.skills = { { "firebolt", 9 }, { "ice-spike", 6 }, { "fireball", 7 }, { "fast-healing", 5 } };
		state.supports = { { "giants-grip", 3 }, { "twin-paths", 2 }, { "forge-heart", 4 }, { "red-thirst", 1 }, { "frugal-hand", 2 }, { "breaking-wave", 3 } };
		Do({ { "op", "loadout.weapon" }, { "loadout", 0 }, { "hand", "main" }, { "item", sword } });
		Do({ { "op", "loadout.weapon" }, { "loadout", 0 }, { "hand", "off" }, { "item", shield } });
		Do({ { "op", "loadout.skill" }, { "loadout", 0 }, { "slot", "main" }, { "skill", "firebolt" } });
		Do({ { "op", "loadout.skill" }, { "loadout", 0 }, { "slot", "power" }, { "skill", "fast-healing" } });
		Do({ { "op", "loadout.skill" }, { "loadout", 0 }, { "slot", "middle" }, { "skill", "fireball" } });
		Do({ { "op", "loadout.support" }, { "loadout", 0 }, { "hand", "main" }, { "socket", 0 }, { "support", "twin-paths" } });
		Do({ { "op", "loadout.support" }, { "loadout", 0 }, { "hand", "main" }, { "socket", 1 }, { "support", "forge-heart" } });
	}

	EMSCRIPTEN_KEEPALIVE const char* pot_handle(const char* a_text)
	{
		static std::string out;
		const auto         request = Json::parse(a_text, nullptr, false);
		const auto         op = Get<std::string>(request, "op", "");
		if (op == "preview.loot") {
			std::vector<LootLine> lines;
			for (const auto& drop : g_engine->RollLoot("boss-chest", 58)) {
				LootLine line;
				line.ref = std::to_string(lines.size());
				line.uid = drop.uid;
				line.key = drop.key;
				line.count = drop.count;
				lines.push_back(std::move(line));
			}
			auto view = g_engine->LootView(lines);
			view["type"] = "loot";
			view["title"] = "Chest";
			view["more"] = 0;
			view["owned"] = false;
			out = view.dump();
		} else {
			if (op == "debug.item") {
				auto answer = g_engine->Handle(request);
				if (answer.value("ok", false))
					g_carried.insert(answer["created"].get<std::uint64_t>());
				out = answer.dump();
			} else {
				out = g_engine->Handle(request).dump();
			}
		}
		return out.c_str();
	}
}
