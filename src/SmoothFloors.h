#pragma once

// Interior cells the user has approved for the squeaking slide. See ARCHITECTURE.md#GearShuffle
namespace SmoothFloors
{
	void Load();

	[[nodiscard]] bool Has(const RE::TESObjectCELL& a_cell);
	void               Set(const RE::TESObjectCELL& a_cell, bool a_smooth);  // saves at once

	// Whether a ground material is hard and smooth enough to squeak on.
	[[nodiscard]] bool Material(std::string_view a_name);
}
