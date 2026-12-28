#pragma once

namespace pot::game
{
	class Mod;

	/// Plays through a large part of docs/test-checklist.md by itself and writes the results to the log. It only runs
	/// when the game is started with POT_SELFTEST=1 in its environment: it starts a new game in a test room and quits
	/// when it is done. See tools/selftest.ps1.
	class SelfTest
	{
	public:
		static void Begin(Mod& a_mod);

	private:
		using Uid = std::uint64_t;
		struct Task;
		static Task Run(Mod& m, std::string a_part);
		/// Uses every skill and support of this part once on real enemies, and writes down what each did.
		static Task Skills(Mod& m, int a_part, int a_parts);
		/// Holds a key or mouse button down, as if the player did it.
		static Task Press(RE::INPUT_DEVICE a_device, std::uint32_t a_code, float a_seconds = 0.1f);
		static void Attack(bool a_left, float a_seconds = 0.1f);
		static Uid  Make(Mod& m, const std::string& a_key, Rarity a_rarity, std::vector<ModRoll> a_mods = {});
		static RE::NiPointer<RE::TESObjectREFR> Place(RE::FormID a_id, float a_ahead, float a_beside = 0);
		/// Someone to fight, with this much health.
		static RE::NiPointer<RE::TESObjectREFR> Fight(float a_ahead, float a_health, float a_beside = 0);
		static inline bool queued = true;  // whether Skyrim takes our buttons in its own queue
	};
}
