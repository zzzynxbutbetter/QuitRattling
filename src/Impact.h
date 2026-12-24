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
		kGravel
	};

	// What the actor stands on; nothing in water, in the air, or off 1.10.163.
	std::optional<Ground> GroundBelow(RE::Actor& a_actor, const RE::NiPoint3& a_position);

	void Update(RE::Actor& a_actor, Actors::State& a_state);
}
