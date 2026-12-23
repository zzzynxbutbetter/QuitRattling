#pragma once

// See ARCHITECTURE.md#SoundPlayback
namespace Sounds
{
	// Order must match SOUNDS in tools/build_plugin_data.py: it is each record's form ID.
	enum class Sound : std::uint32_t
	{
		kClothUp,
		kClothDown,
		kGearLeather,
		kGearMetal,
		kRustleLight,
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
		kTotal
	};

	// Looks up the descriptors in QuitRattling.esl. Returns how many were found.
	std::size_t Load();

	// Plays at a_position, following a_follow when given. a_volume is 0 to 1.
	void Play(Sound a_sound, const RE::NiPoint3& a_position, const RE::NiAVObject* a_follow, float a_volume, float a_pitch = 1.0F);
}
