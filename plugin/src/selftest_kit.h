#pragma once

// What both parts of the self-test use.
#include "Mod.h"
#include "selftest.h"

#include <chrono>
#include <coroutine>
#include <thread>

namespace pot::game::selftest
{
	inline int passed = 0, failed = 0;

	inline void Check(std::string_view a_what, bool a_ok, const std::string& a_detail = {})
	{
		++(a_ok ? passed : failed);
		logs::info("SELFTEST {} {}{}{}", a_ok ? "PASS" : "FAIL", a_what, a_detail.empty() ? "" : ": ", a_detail);
	}

	inline void Note(const std::string& a_text) { logs::info("SELFTEST note {}", a_text); }

	/// Continues on the main thread after this much real time, also while the game is paused or loading.
	inline void Resume(std::coroutine_handle<> a_handle, std::function<bool()> a_until, float a_left, bool* a_result)
	{
		constexpr float kStep = 0.1f;
		std::thread([=] {
			std::this_thread::sleep_for(std::chrono::duration<float>(a_until ? kStep : a_left));
			SKSE::GetTaskInterface()->AddTask([=] {
				const bool there = !a_until || a_until();
				if (!there && a_left > kStep)
					return Resume(a_handle, a_until, a_left - kStep, a_result);
				if (a_result)
					*a_result = there;
				a_handle.resume();
			});
		}).detach();
	}

	struct Wait
	{
		float seconds;
		bool  await_ready() const noexcept { return false; }
		void  await_suspend(std::coroutine_handle<> a_handle) const { Resume(a_handle, {}, seconds, nullptr); }
		void  await_resume() const noexcept {}
	};

	struct Until
	{
		std::function<bool()> what;
		float                 seconds;
		bool                  met{ false };
		bool                  await_ready() const noexcept { return false; }
		void                  await_suspend(std::coroutine_handle<> a_handle) { Resume(a_handle, what, seconds, &met); }
		bool                  await_resume() const noexcept { return met; }
	};

	inline void Console(const char* a_command, RE::TESObjectREFR* a_target = nullptr)
	{
		auto* factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
		if (auto* script = factory ? factory->Create() : nullptr) {
			script->SetCommand(a_command);
			script->CompileAndRun(a_target);
			delete script;
		}
	}

	inline void SetIni(const char* a_name, bool a_value)
	{
		for (RE::INISettingCollection* list : { RE::INISettingCollection::GetSingleton(), static_cast<RE::INISettingCollection*>(RE::INIPrefSettingCollection::GetSingleton()) })
			if (auto* setting = list ? list->GetSetting(a_name) : nullptr)
				setting->data.b = a_value;
	}

	/// If the game breaks from here on, the log says where.
	void WatchForCrashes();

	/// Closes whatever has stopped the game, and notes what it was.
	inline bool Unpause()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui->GameIsPaused())
			return false;
		std::string names;
		for (const auto& [name, entry] : ui->menuMap)
			if (entry.menu && entry.menu->OnStack() && entry.menu->PausesGame()) {
				names += std::format(" {}", name.c_str());
				RE::UIMessageQueue::GetSingleton()->AddMessage(name, RE::UI_MESSAGE_TYPE::kHide, nullptr);
			}
		Note("the game had stopped for:" + names);
		return true;
	}

	/// tools/selftest.ps1 takes a picture of the game when it sees this line. Skyrim's own pictures leave the screens out.
	inline void Shot(const char* a_what) { logs::info("SELFTEST shot {}", a_what); }

	/// The page's answer to the last question. The page answers on its own thread.
	inline std::atomic<int> answer{ -1 };

	/// How much of this the actor can have, with everything that is worn.
	inline float Most(RE::Actor* a_actor, RE::ActorValue a_value)
	{
		return a_actor->AsActorValueOwner()->GetPermanentActorValue(a_value) + a_actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary, a_value);
	}

	inline float Now(RE::Actor* a_actor, RE::ActorValue a_value) { return a_actor->AsActorValueOwner()->GetActorValue(a_value); }

	inline std::string Numbers(double a_before, double a_after) { return std::format("{:.1f} -> {:.1f}", a_before, a_after); }
}

namespace pot::game
{
	struct SelfTest::Task
	{
		struct promise_type
		{
			Task                get_return_object() { return {}; }
			std::suspend_never  initial_suspend() noexcept { return {}; }
			std::suspend_never  final_suspend() noexcept { return {}; }
			void                return_void() {}
			void                unhandled_exception()
			{
				try {
					throw;
				} catch (const std::exception& e) {
					selftest::Check("the test ran to its end", false, e.what());
				}
			}
		};
	};
}
