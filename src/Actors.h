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
		float turnRate = 0.0F;  // smoothed, radians per second
		float turned = 0.0F;
		float turnCooldown = 0.0F;
		float stride = 0.0F;
		float strideScale = 1.0F;  // how long the current stride is, redrawn for each
		float gearRefresh = 0.0F;
		float metal = 0.0F;  // worn weight of metal armor
		bool  clothUp = false;
		bool  gearDue = false;  // the step's rattle is still to come
		RE::BSSoundHandle clothSound, gearSound;  // the last of each, replaced by the next

		// FoliageRustle: meshes currently touched, and the rustle loop.
		std::vector<std::uint32_t> touching;
		RE::BSSoundHandle          loop;
		std::uint32_t              loopSound = 0;
		float                      loopLevel = 0.0F;
		bool                       looping = false;
		float                      switchTime = 0.0F;  // how long the other loop has been wanted
		float                      snapCooldown = 0.0F;
		float                      hitCooldown = 0.0F;

		// How long the actor has been all but still. Wall and trunk hits wait for kStopTime of it, as
		// physics steps can leave single frames without movement.
		float                  slowTime = 0.0F;
		bool                   missLogged = false;  // this stop found no wall
		static constexpr float kStopTime = 0.05F;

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
