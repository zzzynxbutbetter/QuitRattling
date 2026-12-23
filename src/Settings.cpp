#include "Settings.h"

namespace Settings
{
	void Load()
	{
		const std::pair<std::string_view, float*> keys[] = {
			{ "master", &values.master }, { "cloth", &values.cloth }, { "gear", &values.gear },
			{ "foliage", &values.foliage }, { "impact", &values.impact }, { "npc", &values.npc },
			{ "npcDistance", &values.npcDistance }, { "npcCount", &values.npcCount }, { "debug", &values.debug }
		};

		std::ifstream file("Data/F4SE/Plugins/QuitRattling.ini");
		if (!file) {
			REX::WARN("QuitRattling.ini not found; using defaults");
			return;
		}
		for (std::string line; std::getline(file, line);) {
			const auto equals = line.find('=');
			if (line.starts_with('#') || equals == std::string::npos) {
				continue;
			}
			const auto name = std::string_view(line).substr(0, equals);
			for (const auto& [key, value] : keys) {
				if (name == key) {
					*value = std::strtof(line.c_str() + equals + 1, nullptr);
				}
			}
		}
	}
}
