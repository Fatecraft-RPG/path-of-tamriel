#include "pot/util.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace pot
{
	namespace
	{
		constexpr std::uint64_t kMultiplier = 6364136223846793005ULL;
		constexpr std::uint64_t kIncrement = 1442695040888963407ULL;
	}

	void Rng::Seed(std::uint64_t a_seed)
	{
		_state = 0;
		Next();
		_state += a_seed;
		Next();
	}

	std::uint32_t Rng::Next()
	{
		const auto old = _state;
		_state = old * kMultiplier + kIncrement;
		const auto xorshifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
		const auto rot = static_cast<std::uint32_t>(old >> 59u);
		return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
	}

	std::uint32_t Rng::Below(std::uint32_t a_bound)
	{
		if (a_bound == 0)
			throw std::logic_error("Rng::Below needs a bound above 0");
		const std::uint32_t threshold = (0u - a_bound) % a_bound;
		for (;;) {
			const auto value = Next();
			if (value >= threshold)
				return value % a_bound;
		}
	}

	int Rng::Between(int a_min, int a_max)
	{
		if (a_max <= a_min)
			return a_min;
		return a_min + static_cast<int>(Below(static_cast<std::uint32_t>(a_max - a_min) + 1u));
	}

	double Rng::Unit()
	{
		return static_cast<double>(Next()) / 4294967296.0;
	}

	int Rng::Weighted(const std::vector<double>& a_weights)
	{
		double total = 0;
		int    last = -1;
		for (std::size_t i = 0; i < a_weights.size(); ++i) {
			if (a_weights[i] > 0) {
				total += a_weights[i];
				last = static_cast<int>(i);
			}
		}
		if (last < 0)
			return -1;
		double pick = Unit() * total;
		for (std::size_t i = 0; i < a_weights.size(); ++i) {
			if (a_weights[i] <= 0)
				continue;
			pick -= a_weights[i];
			if (pick < 0)
				return static_cast<int>(i);
		}
		return last;
	}

	Json ParseJsonc(std::string_view a_text)
	{
		if (a_text.starts_with("\xEF\xBB\xBF"))
			a_text.remove_prefix(3);

		// Comments and trailing commas become spaces, so line numbers in errors stay right.
		std::string clean(a_text);
		bool        inString = false;
		std::size_t comma = std::string::npos;
		for (std::size_t i = 0; i < clean.size(); ++i) {
			const char c = clean[i];
			if (inString) {
				if (c == '\\')
					++i;
				else if (c == '"')
					inString = false;
				continue;
			}
			if (c == '/' && i + 1 < clean.size() && (clean[i + 1] == '/' || clean[i + 1] == '*')) {
				const bool line = clean[i + 1] == '/';
				while (i < clean.size()) {
					if (line && clean[i] == '\n')
						break;
					if (!line && clean[i] == '*' && i + 1 < clean.size() && clean[i + 1] == '/') {
						clean[i] = clean[i + 1] = ' ';
						++i;
						break;
					}
					if (clean[i] != '\n')
						clean[i] = ' ';
					++i;
				}
				continue;
			}
			if (c == '"') {
				inString = true;
				comma = std::string::npos;
			} else if (c == ',') {
				comma = i;
			} else if (c == '}' || c == ']') {
				if (comma != std::string::npos)
					clean[comma] = ' ';
				comma = std::string::npos;
			} else if (!std::isspace(static_cast<unsigned char>(c))) {
				comma = std::string::npos;
			}
		}
		try {
			return Json::parse(clean);
		} catch (const Json::parse_error& e) {
			const auto end = clean.begin() + static_cast<std::ptrdiff_t>(std::min(e.byte, clean.size()));
			const auto line = 1 + std::count(clean.begin(), end, '\n');
			throw std::runtime_error("line " + std::to_string(line) + ": " + e.what());
		}
	}

	std::optional<std::string> ReadFile(const std::filesystem::path& a_path)
	{
		std::ifstream file(a_path, std::ios::binary);
		if (!file)
			return std::nullopt;
		std::ostringstream out;
		out << file.rdbuf();
		return out.str();
	}

	bool WriteFile(const std::filesystem::path& a_path, std::string_view a_text)
	{
		std::error_code ec;
		std::filesystem::create_directories(a_path.parent_path(), ec);
		auto temp = a_path;
		temp += ".tmp";
		{
			std::ofstream file(temp, std::ios::binary | std::ios::trunc);
			if (!file)
				return false;
			file.write(a_text.data(), static_cast<std::streamsize>(a_text.size()));
			if (!file)
				return false;
		}
		std::filesystem::rename(temp, a_path, ec);
		if (ec) {
			std::filesystem::remove(a_path, ec);
			std::filesystem::rename(temp, a_path, ec);
		}
		return !ec;
	}

	std::string FormatNumber(double a_value)
	{
		const double rounded = std::round(a_value * 100.0) / 100.0;
		if (rounded == std::floor(rounded) && std::abs(rounded) < 1e15)
			return std::to_string(static_cast<long long>(rounded));
		char buffer[64];
		std::snprintf(buffer, sizeof(buffer), "%.2f", rounded);
		std::string text(buffer);
		while (text.back() == '0')
			text.pop_back();
		return text;
	}

	std::string Format(std::string_view a_pattern, const std::vector<std::string>& a_values)
	{
		std::string out;
		out.reserve(a_pattern.size() + 16);
		for (std::size_t i = 0; i < a_pattern.size(); ++i) {
			if (a_pattern[i] == '{' && i + 2 < a_pattern.size() && a_pattern[i + 2] == '}' && a_pattern[i + 1] >= '0' && a_pattern[i + 1] <= '9') {
				const auto index = static_cast<std::size_t>(a_pattern[i + 1] - '0');
				if (index < a_values.size())
					out += a_values[index];
				i += 2;
			} else {
				out += a_pattern[i];
			}
		}
		return out;
	}

	bool Contains(const std::vector<std::string>& a_list, std::string_view a_value)
	{
		return std::find(a_list.begin(), a_list.end(), a_value) != a_list.end();
	}
}
