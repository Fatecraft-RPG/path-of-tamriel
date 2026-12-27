#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace pot
{
	using Json = nlohmann::json;

	/// Something wrong in a content or settings file. Shown in the log and in the Settings screen.
	struct Problem
	{
		std::string where;
		std::string message;
	};
	using Problems = std::vector<Problem>;

	/// PCG32. Its state is saved, so reloading a save gives the same next result.
	class Rng
	{
	public:
		explicit Rng(std::uint64_t a_seed = 0x853c49e6748fea9bULL) { Seed(a_seed); }

		void                        Seed(std::uint64_t a_seed);
		std::uint32_t               Next();
		/// Uniform in [0, a_bound). a_bound must be above 0.
		std::uint32_t               Below(std::uint32_t a_bound);
		/// Uniform in [a_min, a_max], both included.
		int                         Between(int a_min, int a_max);
		/// Uniform in [0, 1).
		double                      Unit();
		bool                        Chance(double a_percent) { return Unit() * 100.0 < a_percent; }
		/// Index picked in proportion to the weights, or -1 if none is above 0.
		int                         Weighted(const std::vector<double>& a_weights);

		[[nodiscard]] std::uint64_t State() const { return _state; }
		void                        SetState(std::uint64_t a_state) { _state = a_state; }

	private:
		std::uint64_t _state{ 0 };
	};

	/// Parses JSON that may hold // and /* */ comments and trailing commas, so files are easy to edit by hand.
	/// Throws std::runtime_error with the line number.
	[[nodiscard]] Json                       ParseJsonc(std::string_view a_text);
	[[nodiscard]] std::optional<std::string> ReadFile(const std::filesystem::path& a_path);
	/// Writes to a temporary file first, so a crash can't leave half a file.
	bool                                     WriteFile(const std::filesystem::path& a_path, std::string_view a_text);

	[[nodiscard]] std::string FormatNumber(double a_value);
	/// Replaces {0}, {1}… in a_pattern.
	[[nodiscard]] std::string Format(std::string_view a_pattern, const std::vector<std::string>& a_values);
	[[nodiscard]] bool        Contains(const std::vector<std::string>& a_list, std::string_view a_value);

	/// a_json[a_key] if it is there with a usable type, otherwise a_default.
	template <class T>
	[[nodiscard]] T Get(const Json& a_json, const char* a_key, T a_default)
	{
		if (!a_json.is_object())
			return a_default;
		const auto it = a_json.find(a_key);
		if (it == a_json.end() || it->is_null())
			return a_default;
		try {
			return it->template get<T>();
		} catch (const Json::exception&) {
			return a_default;
		}
	}
}
