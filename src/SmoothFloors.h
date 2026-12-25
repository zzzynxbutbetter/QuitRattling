#pragma once

// Interior cells approved for the squeaking slide, chosen on the picker's Cells page. See ARCHITECTURE.md#GearShuffle
namespace SmoothFloors
{
	void Load();

	[[nodiscard]] bool Has(const RE::TESObjectCELL& a_cell);

	// Whether a ground material is hard and smooth enough to squeak on.
	[[nodiscard]] bool Material(std::string_view a_name);
}
