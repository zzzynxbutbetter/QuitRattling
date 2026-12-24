#pragma once

#include "Actors.h"

// See ARCHITECTURE.md#FoliageRustle
namespace Foliage
{
	// Reads F4SE/Plugins/QuitRattling_meshes.tsv. Returns the number of meshes.
	std::size_t Load();

	void Update(RE::Actor& a_actor, Actors::State& a_state);

	// A solid tree trunk right ahead of the actor, if any: whether it has leaves above.
	std::optional<bool> TrunkAhead(const Actors::State& a_state);

	void ShakeLeaves(RE::Actor& a_actor, float a_volume);

	// Forgets the references cached around the player, after a load.
	void Reset();
}
