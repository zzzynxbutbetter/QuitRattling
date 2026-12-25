#include "SmoothFloors.h"

namespace SmoothFloors
{
	namespace
	{
		constexpr auto kPath = "Data/F4SE/Plugins/QuitRattling_smooth.txt";

		// Each line is a plugin, a form ID local to it and the cell's name, split by tabs. The first two
		// hold in any load order.
		std::map<std::string, std::string> cells;
		std::mutex                         lock;  // the menu renders on another thread

		std::string Key(const RE::TESObjectCELL& a_cell)
		{
			auto&      cell = const_cast<RE::TESObjectCELL&>(a_cell);  // the library's getters aren't const
			const auto file = cell.GetFile(0);
			return file ? std::format("{}\t{:06X}", file->GetFilename(), cell.GetLocalFormID()) : std::string{};
		}
	}

	void Load()
	{
		const std::scoped_lock guard{ lock };
		cells.clear();
		std::ifstream file(kPath);
		for (std::string line; std::getline(file, line);) {
			const auto first = line.find('\t');
			if (line.starts_with('#') || first == std::string::npos) {
				continue;
			}
			const auto second = line.find('\t', first + 1);
			cells[line.substr(0, second)] = second == std::string::npos ? "" : line.substr(second + 1);
		}
		REX::INFO("{} cells with smooth floors", cells.size());
	}

	bool Has(const RE::TESObjectCELL& a_cell)
	{
		if (!a_cell.IsInterior()) {
			return false;
		}
		const auto             key = Key(a_cell);
		const std::scoped_lock guard{ lock };
		return cells.contains(key);
	}

	void Set(const RE::TESObjectCELL& a_cell, bool a_smooth)
	{
		const auto key = Key(a_cell);
		if (key.empty() || !a_cell.IsInterior()) {
			return;
		}
		const std::scoped_lock guard{ lock };
		if (a_smooth) {
			cells[key] = RE::TESFullName::GetFullName(a_cell);
		} else {
			cells.erase(key);
		}
		std::ofstream file(kPath, std::ios::trunc);
		file << "# Quit Rattling: cells whose floors squeak. Ticked in the menu.\n";
		for (const auto& [cell, name] : cells) {
			file << cell << '\t' << name << '\n';
		}
		if (!file) {
			REX::WARN("Couldn't save QuitRattling_smooth.txt");
		}
	}

	bool Material(std::string_view a_name)
	{
		// Named whole, so that stairs and hollow grating stay out.
		constexpr std::string_view kSmooth[] = { "Metal", "MetalSolid", "Glass", "Plastic", "CeramicMedium",
			"MaterialGroundTileVinyl", "MaterialGroundTileVinylSanctuaryHills" };
		return std::ranges::contains(kSmooth, a_name);
	}
}
