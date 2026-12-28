#pragma once

#include "pot/state.h"

namespace pot
{
	/// Which input fires a skill.
	inline constexpr const char* kSlots[]{ "main", "off", "power", "middle" };

	/// A skill with its level and supports worked into final numbers.
	struct ResolvedSkill
	{
		const Skill*                  skill{ nullptr };
		int                           level{ 0 };
		std::map<std::string, double> stats;     // damage, cost, cooldown, area, projectiles, reserve, and any stat a support adds
		struct Helper
		{
			const Support*                support;
			std::map<std::string, double> values;  // what its formulas can use, at its grade
		};
		std::vector<std::string>      supports;  // the ones that apply
		std::vector<Helper>           helpers;   // and the same again for running their moments
		std::string                   problem;   // why it can't be used right now, or empty

		[[nodiscard]] double Stat(std::string_view a_id) const
		{
			const auto it = stats.find(std::string(a_id));
			return it == stats.end() ? 0 : it->second;
		}
	};

	/// Loadouts: which weapons are held, which skills fire from where, and which supports sit in which socket.
	class Loadouts
	{
	public:
		Loadouts(const Content& a_content, const Settings& a_settings, State& a_state, const Character& a_character) :
			_content(a_content), _settings(a_settings), _state(a_state), _character(a_character) { Normalise(); }

		/// Each of these returns a refusal, or an empty string when it worked.
		std::string SetWeapon(int a_loadout, std::string_view a_hand, std::uint64_t a_item);
		std::string SetSkill(int a_loadout, std::string_view a_slot, std::string_view a_skill);
		std::string SetSupport(int a_loadout, std::string_view a_hand, int a_socket, std::string_view a_support);
		/// Turns an always-on skill on or off.
		std::string SetAlways(int a_loadout, std::string_view a_skill, bool a_on);
		std::string Activate(int a_loadout);
		void        Cycle();

		[[nodiscard]] ResolvedSkill            Resolve(int a_loadout, std::string_view a_slot) const;
		/// The always-on skills of a loadout, worked out.
		[[nodiscard]] std::vector<ResolvedSkill> Always(int a_loadout) const;
		/// How many percent of a resource they hold back.
		[[nodiscard]] double                   Reserved(int a_loadout, std::string_view a_resource) const;
		[[nodiscard]] static ResolvedSkill     Resolve(const Skill& a_skill, int a_level, const std::vector<std::pair<const Support*, int>>& a_supports);
		[[nodiscard]] static bool              Compatible(const Support& a_support, const Skill& a_skill);
		[[nodiscard]] bool                     CanUse(const Skill& a_skill, std::string_view a_slot, const ItemClass* a_class) const;
		[[nodiscard]] const Item*              Holding(int a_loadout, std::string_view a_hand) const;

		/// Fixes the loadouts after items, sockets or settings changed: drops what no longer fits.
		void Normalise();

		/// Whether a support works with anything this item currently carries.
		[[nodiscard]] bool AnyCompatible(const Support& a_support, const Item& a_item, const Setup& a_setup) const;

	private:
		/// The skill in a hand, or the plain attack of its weapon when it has none.
		[[nodiscard]] const Skill*     HandSkill(const Item& a_item, const Setup& a_setup, bool a_off) const;
		[[nodiscard]] Item*            HoldingMutable(int a_loadout, std::string_view a_hand);
		[[nodiscard]] const ItemClass* ClassOf(const Item* a_item) const { return a_item ? _content.classes.Find(a_item->cls) : nullptr; }
		[[nodiscard]] bool             TwoHanded(int a_loadout) const;

		const Content&   _content;
		const Settings&  _settings;
		State&           _state;
		const Character& _character;
	};

	/// Everything the worn items add up to, by stat id.
	[[nodiscard]] std::map<std::string, double> SumStats(const std::vector<const Item*>& a_worn, const Content& a_content);
	/// The skill value an item needs before it can be worn.
	[[nodiscard]] double Requirement(const Item& a_item, const Settings& a_settings);
}
