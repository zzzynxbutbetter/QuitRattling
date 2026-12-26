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
		kStickSnap,
		kHitConcreteWalk,
		kHitConcreteRun,
		kHitConcreteSprint,
		kHitWoodWalk,
		kHitWoodRun,
		kHitWoodSprint,
		kHitMetalLight,
		kHitMetalHeavy,
		kClothMove,  // a loop while moving
		kGearMove,   // a soft-edged rattle per step
		kPebbles,
		kSlideConcrete,
		kSlideWood,
		kSlideMetal,
		kSlideDirt,
		kSlideGravel,
		kSprintSlideConcrete,  // longer ones, in the same order of ground
		kSprintSlideWood,
		kSprintSlideMetal,
		kSprintSlideDirt,
		kSprintSlideGravel,
		kWoodDebris,
		kMetalDebris,
		kGlassDebris,
		kTrash,
		kMeat,  // corpses
		kWoodCreak,
		kMetalPop,  // metal floors
		kGlassSprint,  // glass at a sprint
		kDrip,  // water running off, by how deep it was; see Wet.cpp
		kDripWaist,
		kDripShallow,
		kSquelch,  // a wet footstep
		kLeaves,  // the first of kLeafTakes rustles from overhead
		kTotal = kLeaves + 8
	};

	inline constexpr std::size_t kLeafTakes = std::to_underlying(Sound::kTotal) - std::to_underlying(Sound::kLeaves);

	// Looks up the descriptors in QuitRattling.esl. Returns how many of the player's were found.
	std::size_t Load();

	// The player's own sounds are not positioned in the world; anyone else's follow them.
	// a_volume is 0 to 1. A sound in a_channel is faded out and replaced, so the two don't stack.
	// With a_at, it comes from that place for everyone, the player too.
	void Play(Sound a_sound, const RE::Actor& a_actor, float a_volume, float a_pitch = 1.0F,
		RE::BSSoundHandle* a_channel = nullptr, const RE::NiPoint3* a_at = nullptr);

	// A looping sound, faded in; change its volume and end it through the handle.
	// A looping sound that eases towards a volume, starting and ending as needed. Now and then another
	// variant takes over with a crossfade, so that it never sounds like one file repeating.
	struct Loop
	{
		RE::BSSoundHandle handle;
		RE::BSSoundHandle previous;       // the variant being faded out
		float             blend = 1.0F;   // how far the crossfade to handle has got
		float             waited = 0.0F;  // for handle to be heard
		bool              swapping = false;
		float             level = 0.0F;
		float             age = 0.0F;   // since the last swap
		float             life = 0.0F;  // when to swap
		bool              playing = false;

		// a_rise and a_fall are how fast the volume follows, per second. a_shape scales it unsmoothed.
		void Update(Sound a_sound, const RE::Actor& a_actor, float a_target, float a_delta, float a_rise,
			float a_fall, float a_shape = 1.0F, std::uint16_t a_release = 600);
		void Stop(std::uint16_t a_release = 600);  // milliseconds
	};

	void SetVolume(RE::BSSoundHandle& a_handle, float a_volume);
}
