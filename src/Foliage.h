#pragma once

#include "Actors.h"

// See ARCHITECTURE.md#FoliageRustle
namespace Foliage
{
	// Reads F4SE/Plugins/QuitRattling_meshes.tsv. Returns the number of meshes.
	std::size_t Load();

	void Update(RE::Actor& a_actor, Actors::State& a_state);

	// Fades out the actor's rustle, if any.
	void StopLoop(Actors::State& a_state);

	// Is this reference a mesh with a solid trunk? Its hit sound comes from here, not from Impact.
	bool HasTrunk(const RE::TESObjectREFR& a_refr);

	// Forgets the references cached around the player, after a load.
	void Reset();
}
