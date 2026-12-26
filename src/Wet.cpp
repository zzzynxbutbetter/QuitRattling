#include "Wet.h"

#include "Settings.h"

namespace Wet
{
	namespace
	{
		constexpr float kWading = 10.0F;  // water above the feet, units
		constexpr float kWaist = 40.0F;
		constexpr float kSoaked = 80.0F;
		constexpr float kSettle = 0.25F;  // seconds dry before it counts, against bobbing at the edge
		constexpr float kSeconds = 20.0F;
		// Where in the 20 seconds each depth starts. Must match DRIP_STARTS in tools/build_plugin_data.py.
		constexpr float kOffsets[] = { 0.0F, 5.0F, 12.0F };
	}

	void Update(RE::Actor& a_actor, Actors::State& a_state)
	{
		const auto& settings = Settings::values;
		const auto  depth = a_actor.GetRelevantWaterHeight() - a_actor.GetPosition().z;
		if (depth > kWading) {
			a_state.deepest = std::max(a_state.deepest, depth);
			a_state.dryTime = 0.0F;
			a_state.wetTime = kSeconds;
			a_state.StopDrip();
			return;
		}

		if (a_state.deepest > 0.0F) {
			a_state.dryTime += a_state.frameTime;
			if (a_state.dryTime < kSettle) {
				return;
			}
			const std::size_t tier = a_state.deepest >= kSoaked ? 0 : a_state.deepest >= kWaist ? 1 : 2;
			if (settings.debug) {
				REX::INFO("Out of water {:08X}, deepest {:.0f}", a_actor.GetFormID(), a_state.deepest);
			}
			a_state.deepest = 0.0F;
			a_state.wetTime = kOffsets[tier];
			if (settings.dripOn) {
				const auto sound = static_cast<Sounds::Sound>(std::to_underlying(Sounds::Sound::kDrip) + tier);
				Sounds::Play(sound, a_actor, Actors::Scale(a_actor, settings.drip), 1.0F, &a_state.drip);
			}
		}

		if (a_state.wetTime >= kSeconds) {
			return;
		}
		a_state.wetTime += a_state.frameTime;
		if (settings.squelchOn && a_state.stepped && !a_state.inAir) {
			const auto wet = std::pow(std::max(1.0F - a_state.wetTime / kSeconds, 0.0F), 1.3F);
			Sounds::Play(Sounds::Sound::kSquelch, a_actor, Actors::Scale(a_actor, settings.squelch * wet));
		}
	}
}
