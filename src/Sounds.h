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
	// a_volume is 0 to 1.
	void Play(Sound a_sound, const RE::Actor& a_actor, float a_volume, float a_pitch = 1.0F);

	// A looping sound, faded in; change its volume and end it through the handle.
	bool Start(Sound a_sound, const RE::Actor& a_actor, float a_volume, RE::BSSoundHandle& a_handle);
	void SetVolume(RE::BSSoundHandle& a_handle, float a_volume);
	void Stop(RE::BSSoundHandle& a_handle);
}
