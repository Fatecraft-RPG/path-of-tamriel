#pragma once

#include "pot/state.h"

namespace pot
{
	struct Cost
	{
		std::string key;
		long long   need{ 0 };
	};

	struct CraftPlan
	{
		std::string            refusal;  // empty if the craft can go ahead
		std::vector<Cost>      cost;
		std::vector<Candidate> odds;      // what the next random modifier could be
		std::vector<std::pair<const Outcome*, double>> outcomes;  // final craft only, in percent
		std::vector<Cost>      gives;     // certain results
		int                    adds{ 0 };  // how many random modifiers it adds
		std::string            skill;      // Skyrim skill the craft trains
	};

	struct CraftResult
	{
		std::string                refusal;
		std::vector<std::uint64_t> changed, removed;
		std::vector<Cost>          spent, gained;
		std::string                outcome;  // id of the final craft's outcome
		std::string                skill;
	};

	/// Every crafting rule. Plan() and Craft() share the same checks, so the screen can never promise something the
	/// craft then refuses. A refused craft spends nothing, changes nothing and draws nothing from the random stream.
	class Crafter
	{
	public:
		Crafter(const Content& a_content, const Settings& a_settings, const Catalogue& a_catalogue, State& a_state, const Character& a_character) :
			_content(a_content), _settings(a_settings), _catalogue(a_catalogue), _state(a_state), _character(a_character) {}

		/// Actions, as JSON:
		///   {"type":"currency","currency":id,"tier":n,"item":uid}
		///   {"type":"shard","modifier":id,"tier":n,"item":uid}
		///   {"type":"augment","augment":id,"tier":n,"item":uid,"socket":n}
		///   {"type":"combine","key":wallet key,"count":n}
		///   {"type":"temper","item":uid}   {"type":"reforge","item":uid}
		///   {"type":"salvage","items":[uid…]}
		///   {"type":"inscribe-skill","skill":id,"tome":level}
		///   {"type":"inscribe-support","support":id,"grade":n}
		[[nodiscard]] CraftPlan   Plan(const Json& a_action) const;
		[[nodiscard]] CraftResult Craft(const Json& a_action);

		/// How many of one tier make one of the next, at the character's skill.
		[[nodiscard]] int CombineRate(std::string_view a_key) const;
		/// Highest level of a skill the character qualifies for.
		[[nodiscard]] int QualifiedLevel(const Skill& a_skill) const;

	private:
		[[nodiscard]] const Item* ItemOf(const Json& a_action) const;
		[[nodiscard]] std::string PlanCurrency(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanShard(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanAugment(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanCombine(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanTemper(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanReforge(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanSalvage(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanInscribeSkill(const Json& a_action, CraftPlan& a_plan) const;
		[[nodiscard]] std::string PlanInscribeSupport(const Json& a_action, CraftPlan& a_plan) const;

		[[nodiscard]] std::string Untouchable(const Item& a_item) const;
		[[nodiscard]] Window      WindowOf(const Currency& a_currency, int a_tier) const;
		void                      ApplyCurrency(const Currency& a_currency, int a_tier, Item& a_item, const CraftPlan& a_plan, CraftResult& a_result);
		void                      ApplyOutcome(const Outcome& a_outcome, Item& a_item);
		void                      Gain(CraftResult& a_result, const std::string& a_key, long long a_count);
		[[nodiscard]] bool        InUse(std::uint64_t a_uid) const;

		const Content&   _content;
		const Settings&  _settings;
		const Catalogue& _catalogue;
		State&           _state;
		const Character& _character;
	};
}
