#pragma once

#include "Sounds.h"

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
		RE::NiPoint3 velocity;  // horizontal, this frame

		// A foot came down this frame.
		bool  stepped = false;
		float stepAge = 1.0F;        // since the last one
		float stepDistance = 0.0F;   // moved since then
		float eventlessTime = 0.0F;  // moving without a footstep event

		// Slides: where the actor and the movement input were heading a moment ago.
		RE::NiPoint3 momentum;
		RE::NiPoint2 inputMomentum;
		float        releaseTime = 1.0F;  // since the movement keys were held
		float        slideCooldown = 0.0F;
		float        sprintAge = 10.0F;  // since the actor was last sprinting

		// GearShuffle.
		float turnRate = 0.0F;  // smoothed, radians per second
		float turned = 0.0F;
		float turnCooldown = 0.0F;
		float stride = 0.0F;
		float strideScale = 1.0F;  // how long the current stride is, redrawn for each
		float gearRefresh = 0.0F;
		float metal = 0.0F;  // worn weight of metal armor
		bool  clothUp = false;
		float moveTime = 0.0F;   // since the last start
		float topSpeed = 0.0F;   // recent, while moving
		float sinceLean = 10.0F;
		RE::BSSoundHandle clothSound, gearSound;  // the last one-shot of each, replaced by the next
		RE::BSSoundHandle turnCloth, turnGear;    // turns apart, or a step or landing would cut them off
		Sounds::Loop      clothLoop;               // while moving

		// FoliageRustle: meshes currently touched, and the rustle loop.
		std::vector<std::uint32_t> touching;
		Sounds::Loop               rustle;
		float                      hitCooldown = 0.0F;
		float                      creakCooldown = 0.0F;
		float                      creakDistance = 0.0F;
		float                      leavesCooldown = 0.0F;
		std::size_t                leavesPlayed = 2;  // of the shake's two sounds
		float                      leavesAge = 0.0F;
		std::size_t                leavesTake = 0;
		float                      leavesVolume = 0.0F;
		float                      leavesHeight = 0.0F;
		RE::NiPoint3               leavesBase;

		// Wet gear.
		float             deepest = 0.0F;  // the deepest water since last dry
		float             dryTime = 0.0F;  // since leaving it
		float             wetTime = 100.0F;  // position in the drip; dry past its end
		RE::BSSoundHandle drip;

		// How long the actor has been all but still. Wall and trunk hits wait for kStopTime of it, as
		// physics steps can leave single frames without movement.
		float                  slowTime = 0.0F;
		bool                   missLogged = false;  // this stop found no wall
		static constexpr float kStopTime = 0.05F;

		float seen = 0.0F;  // time since last updated, to forget actors that left

		void StopDrip()
		{
			if (drip.IsValid()) {
				drip.FadeOutAndRelease(300);
				drip = {};
			}
		}

		void StopLoops()
		{
			rustle.Stop();
			clothLoop.Stop();
			StopDrip();
		}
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

	// The load order's movement speeds, once forms exist.
	void LoadSpeeds();

	// How loud plants and pebbles are for how fast the player moves: 1 at a full run, less when slower.
	float PaceFactor(RE::Actor& a_actor, const State& a_state);

	// Called once per frame from the player's update.
	void Update(float a_delta);

	// Forgets every actor, after a load.
	void Reset();
}
