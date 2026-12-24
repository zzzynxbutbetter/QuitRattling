#include "Footsteps.h"

#include "Settings.h"

namespace Footsteps
{
	namespace
	{
		using Result = RE::BSEventNotifyControl;
		using Sink = RE::BSTEventSink<RE::BSAnimationGraphEvent>;
		using Source = RE::BSTEventSource<RE::BSAnimationGraphEvent>;
		using ProcessEvent_t = Result(Sink*, const RE::BSAnimationGraphEvent&, Source*);

		// Slot 3 of an actor's vtables is its animation event sink, checked against the 1.10.163 executable.
		constexpr std::size_t kSinkVtable = 3;

		REL::Relocation<ProcessEvent_t> originalPlayer;
		REL::Relocation<ProcessEvent_t> originalActor;

		// Events can come from animation job threads.
		std::mutex                        lock;
		std::unordered_set<std::uint32_t> stepped;

		// FootLeft, FootRight, FootSprintLeft and the like; FootFX ones only throw up particles.
		bool IsFootfall(std::string_view a_tag)
		{
			const auto starts = [&](std::string_view a_word) {
				return a_tag.size() >= a_word.size() && _strnicmp(a_tag.data(), a_word.data(), a_word.size()) == 0;
			};
			return (starts("Foot") && !starts("FootFX")) || starts("JumpDown");
		}

		void Note(Sink* a_sink, const RE::BSAnimationGraphEvent& a_event)
		{
			if (!IsFootfall(a_event.tag.c_str())) {
				return;
			}
			const auto actor = static_cast<RE::TESObjectREFR*>(a_sink);
			const std::scoped_lock guard{ lock };
			stepped.insert(actor->GetFormID());
		}

		Result PlayerEvent(Sink* a_sink, const RE::BSAnimationGraphEvent& a_event, Source* a_source)
		{
			Note(a_sink, a_event);
			return originalPlayer(a_sink, a_event, a_source);
		}

		Result ActorEvent(Sink* a_sink, const RE::BSAnimationGraphEvent& a_event, Source* a_source)
		{
			Note(a_sink, a_event);
			return originalActor(a_sink, a_event, a_source);
		}
	}

	void Install()
	{
		REL::Relocation<std::uintptr_t> player{ RE::VTABLE::PlayerCharacter[kSinkVtable] };
		originalPlayer = player.write_vfunc(1, PlayerEvent);
		REL::Relocation<std::uintptr_t> actor{ RE::VTABLE::Actor[kSinkVtable] };
		originalActor = actor.write_vfunc(1, ActorEvent);
		REX::INFO("Footstep events hooked");
	}

	bool Take(RE::TESFormID a_actor)
	{
		const std::scoped_lock guard{ lock };
		return stepped.erase(a_actor) > 0;
	}
}
