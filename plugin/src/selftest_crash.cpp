// Only while the mod tests itself: if the game breaks, the log says where.
#include "selftest_kit.h"

#include <Windows.h>

namespace pot::game::selftest
{
	namespace
	{
		std::vector<REL::IDDB::mapping_t> g_functions;  // Skyrim's functions by where they are

		std::string Name(std::uint64_t a_address)
		{
			HMODULE module = nullptr;
			if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(a_address), &module) || !module)
				return std::format("{:X}", a_address);
			char path[MAX_PATH]{};
			GetModuleFileNameA(module, path, MAX_PATH);
			const std::string_view whole = path;
			const auto             offset = a_address - reinterpret_cast<std::uint64_t>(module);
			auto                   out = std::format("{}+{:X}", whole.substr(whole.find_last_of('\\') + 1), offset);
			if (module == GetModuleHandleW(nullptr) && !g_functions.empty()) {
				const auto next = std::upper_bound(g_functions.begin(), g_functions.end(), offset, [](std::uint64_t a, const auto& b) { return a < b.offset; });
				if (next != g_functions.begin())
					out += std::format(" (id {} +{:X})", std::prev(next)->id, offset - std::prev(next)->offset);
			}
			return out;
		}

		LONG CALLBACK Broke(EXCEPTION_POINTERS* a_what)
		{
			static std::atomic<int> told{ 0 };
			const auto              code = a_what->ExceptionRecord->ExceptionCode;
			if ((code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_PRIV_INSTRUCTION) || told++ >= 4)
				return EXCEPTION_CONTINUE_SEARCH;
			logs::info("SELFTEST BROKE: error {:X} at {} on thread {}", static_cast<std::uint32_t>(code), Name(a_what->ContextRecord->Rip), GetCurrentThreadId());
			if (code == EXCEPTION_ACCESS_VIOLATION)
				logs::info("SELFTEST BROKE: address {:X}", static_cast<std::uint64_t>(a_what->ExceptionRecord->ExceptionInformation[1]));
			auto frame = *a_what->ContextRecord;
			for (int i = 0; i < 24 && frame.Rip; ++i) {
				DWORD64 base = 0;
				if (auto* function = RtlLookupFunctionEntry(frame.Rip, &base, nullptr)) {
					void*   data = nullptr;
					DWORD64 establisher = 0;
					RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, frame.Rip, function, &frame, &data, &establisher, nullptr);
				} else if (i == 0) {
					// A call into nowhere: the way back is on top of the stack.
					frame.Rip = *reinterpret_cast<DWORD64*>(frame.Rsp);
					frame.Rsp += 8;
				} else {
					break;
				}
				if (frame.Rip)
					logs::info("SELFTEST BROKE: called from {}", Name(frame.Rip));
			}
			spdlog::default_logger()->flush();
			return EXCEPTION_CONTINUE_SEARCH;
		}
	}

	void WatchForCrashes()
	{
		const REL::Offset2ID functions;
		g_functions.assign(functions.begin(), functions.end());
		AddVectoredExceptionHandler(1, Broke);
	}
}
