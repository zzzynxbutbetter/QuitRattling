#pragma once

#include "Actors.h"

// See ARCHITECTURE.md#FoliageRustle
namespace Foliage
{
	// Reads F4SE/Plugins/QuitRattling_meshes.tsv. Returns the number of meshes.
	std::size_t Load();

	void Update(RE::Actor& a_actor, Actors::State& a_state);

	struct Trunk
	{
		bool         leaves;  // overhead
		RE::NiPoint3 base;
		float        height;
	};

	// A solid tree trunk right ahead of the actor, if any.
	std::optional<Trunk> TrunkAhead(const Actors::State& a_state);

	// Heard a moment later, lower in the tree and then higher, as the shake travels up.
	void ShakeLeaves(Actors::State& a_state, const RE::NiPoint3& a_base, float a_height, float a_volume);

	// Forgets the references cached around the player, after a load.
	void Reset();
}
