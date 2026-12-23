#pragma once

namespace Actors
{
	// What one actor was doing, kept between frames.
	struct State
	{
		RE::NiPoint3 position;
		float        heading = 0.0F;
		bool         valid = false;

		// Movement this frame.
		float        frameTime = 0.0F;
		float        speed = 0.0F;    // smoothed horizontal speed, units per second
		float        peakSpeed = 0.0F;  // highest recent speed, decaying: the speed going into a bump
		RE::NiPoint3 direction;       // unit direction of the last real movement
		float        moved = 0.0F;
		bool         inAir = false;
		bool         wasInAir = false;
		float        airTime = 0.0F;
		bool         sneaking = false;
		bool         wasSneaking = false;
		bool         moving = false;

		// GearShuffle.
		float turned = 0.0F;
		float turnCooldown = 0.0F;
		float stride = 0.0F;
		float gearRefresh = 0.0F;
		float leather = 0.0F;  // worn weight by material
		float metal = 0.0F;
		bool  clothUp = false;

		// FoliageRustle: meshes currently touched, and distance moved since the last rustle.
		std::vector<std::uint32_t> touching;
		float                      rustleDistance = 0.0F;
		float                      snapCooldown = 0.0F;
		float                      hitCooldown = 0.0F;

		float seen = 0.0F;  // time since last updated, to forget actors that left
	};

	[[nodiscard]] inline bool IsPlayer(const RE::Actor& a_actor)
	{
		return &a_actor == static_cast<const RE::Actor*>(RE::PlayerCharacter::GetSingleton());
	}

	// The volume setting for everyone but the player.
	float NpcVolume();

	[[nodiscard]] inline float Scale(const RE::Actor& a_actor, float a_volume)
	{
		return IsPlayer(a_actor) ? a_volume : a_volume * NpcVolume();
	}

	// Called once per frame from the player's update.
	void Update(float a_delta);

	// Forgets every actor, after a load.
	void Reset();
}
