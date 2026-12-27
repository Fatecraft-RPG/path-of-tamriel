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
		static Task Run(Mod& m);
		/// Holds a key or mouse button down, as if the player did it.
		static Task Press(RE::INPUT_DEVICE a_device, std::uint32_t a_code, float a_seconds = 0.1f);
		static inline bool queued = true;  // whether Skyrim takes our buttons in its own queue
	};
}
