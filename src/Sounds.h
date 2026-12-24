#pragma once

// See ARCHITECTURE.md#SoundPlayback
namespace Sounds
{
	// Order must match SOUNDS in tools/build_plugin_data.py: it is each record's form ID.
	enum class Sound : std::uint32_t
	{
		kClothUp,
		kClothDown,
		kGearMetal,
		kRustleLight,  // the two rustles are loops
		kRustleHeavy,
		kLeavesAbove,
		kStickSnap,
		kHitConcreteWalk,
		kHitConcreteRun,
		kHitConcreteSprint,
		kHitWoodWalk,
		kHitWoodRun,
		kHitWoodSprint,
		kHitMetalLight,
		kHitMetalHeavy,
		kClothMove,  // stretched, soft-edged versions for steps
		kGearMove,
		kTotal
	};

	// Looks up the descriptors in QuitRattling.esl. Returns how many of the player's were found.
	std::size_t Load();

	// The player's own sounds are not positioned in the world; anyone else's follow them.
	// a_volume is 0 to 1. A sound in a_channel is faded out and replaced, so the two don't stack.
	void Play(Sound a_sound, const RE::Actor& a_actor, float a_volume, float a_pitch = 1.0F,
		RE::BSSoundHandle* a_channel = nullptr);

	// A looping sound, faded in; change its volume and end it through the handle.
	constexpr std::uint16_t kSwapFade = 200;  // one loop taking over from another

	bool Start(Sound a_sound, const RE::Actor& a_actor, float a_volume, RE::BSSoundHandle& a_handle);
	void SetVolume(RE::BSSoundHandle& a_handle, float a_volume);
	void Stop(RE::BSSoundHandle& a_handle, std::uint16_t a_fade = 600);  // milliseconds
}
