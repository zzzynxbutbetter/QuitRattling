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
		RE::NiPoint3 crown;   // where they are heard from
	};

	// A solid tree trunk right ahead of the actor, if any.
	std::optional<Trunk> TrunkAhead(const Actors::State& a_state);

	// Heard shortly after: the shake takes a moment to travel up.
	void ShakeLeaves(Actors::State& a_state, const RE::NiPoint3& a_crown, float a_volume);

	// Forgets the references cached around the player, after a load.
	void Reset();
}
