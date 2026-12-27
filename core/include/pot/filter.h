#pragma once

#include "pot/state.h"

namespace pot
{
	struct FilterStyle
	{
		std::string color, size, particle, sound;
	};

	struct FilterVerdict
	{
		bool        show{ true };
		FilterStyle style;
		int         rule{ -1 };     // index of the rule that decided, -1 for the default
		int         priority{ 0 };  // earlier rules sort higher
	};

	/// A loot filter: the first enabled rule that matches decides. Stored as a plain file that can be shared.
	class Filter
	{
	public:
		/// Unknown conditions are reported and make their rule match nothing, so a typo can't hide everything.
		static Filter Parse(const Json& a_json, Problems& a_problems);

		[[nodiscard]] FilterVerdict Check(const Item& a_item, const Content& a_content, const Character& a_character) const;
		[[nodiscard]] FilterVerdict Check(std::string_view a_key, long long a_count, const Content& a_content, const Character& a_character) const;
		[[nodiscard]] const Json&   Source() const { return _json; }

		/// The conditions, styles and choices the filter screen offers.
		[[nodiscard]] static Json Describe(const Content& a_content);

	private:
		struct Subject
		{
			std::string        category, key, id, cls, group;
			const Item*        item{ nullptr };
			int                tier{ -1 };
			long long          count{ 1 };
		};
		[[nodiscard]] FilterVerdict Run(const Subject& a_subject, const Content& a_content, const Character& a_character) const;
		[[nodiscard]] static bool   Matches(const Json& a_when, const Subject& a_subject, const Content& a_content, const Character& a_character);

		struct Rule
		{
			bool        enabled{ true }, show{ true }, broken{ false };
			Json        when;
			FilterStyle style;
		};
		std::vector<Rule> _rules;
		bool              _defaultShow{ true };
		FilterStyle       _defaultStyle;
		Json              _json;
	};
}
