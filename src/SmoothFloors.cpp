#include "SmoothFloors.h"

namespace SmoothFloors
{
	namespace
	{
		constexpr auto kPath = "Data/F4SE/Plugins/QuitRattling_smooth.txt";

		// Each line is a plugin, a form ID local to it and the cell's name, split by tabs. The first two
		// hold in any load order.
		std::set<std::string> cells;

		std::string Key(const RE::TESObjectCELL& a_cell)
		{
			auto&      cell = const_cast<RE::TESObjectCELL&>(a_cell);  // the library's getters aren't const
			const auto file = cell.GetFile(0);
			return file ? std::format("{}\t{:06X}", file->GetFilename(), cell.GetLocalFormID()) : std::string{};
		}
	}

	void Load()
	{
		cells.clear();
		std::ifstream file(kPath);
		for (std::string line; std::getline(file, line);) {
			const auto first = line.find('\t');
			if (line.starts_with('#') || first == std::string::npos) {
				continue;
			}
			const auto second = line.find('\t', first + 1);
			cells.insert(line.substr(0, second));
		}
		REX::INFO("{} cells with smooth floors", cells.size());
	}

	bool Has(const RE::TESObjectCELL& a_cell)
	{
		if (!a_cell.IsInterior()) {
			return false;
		}
		return cells.contains(Key(a_cell));
	}

	bool Material(std::string_view a_name)
	{
		// Named whole, so that stairs and hollow grating stay out.
		constexpr std::string_view kSmooth[] = { "Metal", "MetalSolid", "Glass", "Plastic", "CeramicMedium",
			"MaterialGroundTileVinyl", "MaterialGroundTileVinylSanctuaryHills" };
		return std::ranges::contains(kSmooth, a_name);
	}
}
