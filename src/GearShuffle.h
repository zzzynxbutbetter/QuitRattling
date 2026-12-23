#pragma once

#include "Actors.h"

// See ARCHITECTURE.md#GearShuffle
namespace GearShuffle
{
	// a_turn is the heading change this frame, radians.
	void Update(RE::Actor& a_actor, Actors::State& a_state, float a_turn);
}
