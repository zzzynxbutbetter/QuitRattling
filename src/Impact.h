#pragma once

#include "Actors.h"

// See ARCHITECTURE.md#ImpactSlide
namespace Impact
{
	enum class Ground
	{
		kConcrete,
		kWood,
		kMetal,
		kDirt,
		kGravel,
		kSmooth  // polished floor
	};

	// What the actor stands on; nothing in water, in the air, or off 1.10.163.
	// Smooth is only answered when a_squeak allows it.
	std::optional<Ground> GroundBelow(RE::Actor& a_actor, const RE::NiPoint3& a_position, bool a_squeak = false);

	void Update(RE::Actor& a_actor, Actors::State& a_state);
}
