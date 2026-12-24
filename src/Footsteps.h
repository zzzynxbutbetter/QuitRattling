#pragma once

// Footfalls from each actor's animation events. See ARCHITECTURE.md#FoliageRustle.
namespace Footsteps
{
	void Install();

	// Whether the actor's animation has put a foot down since the last call.
	bool Take(RE::TESFormID a_actor);
}
