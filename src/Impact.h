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

	// What the actor stands on; nothing in water or in the air.
	std::optional<Ground> GroundBelow(RE::Actor& a_actor, const RE::NiPoint3& a_position);

	void Update(RE::Actor& a_actor, Actors::State& a_state);
}
