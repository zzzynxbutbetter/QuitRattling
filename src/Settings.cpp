#include "Settings.h"

namespace Settings
{
	namespace
	{
		constexpr auto kPath = "Data/F4SE/Plugins/QuitRattling.ini";

		struct Number
		{
			std::string_view key;
			float Values::*  value;
		};
		struct Switch
		{
			std::string_view key;
			bool Values::*   value;
		};

		constexpr Number kNumbers[] = { { "master", &Values::master }, { "cloth", &Values::cloth },
			{ "gear", &Values::gear }, { "foliage", &Values::foliage }, { "snap", &Values::snap },
			{ "leaves", &Values::leaves }, { "impact", &Values::impact },
			{ "npc", &Values::npc }, { "npcDistance", &Values::npcDistance }, { "npcCount", &Values::npcCount } };
		constexpr Switch kSwitches[] = { { "clothOn", &Values::clothOn }, { "gearOn", &Values::gearOn },
			{ "foliageOn", &Values::foliageOn }, { "snapOn", &Values::snapOn }, { "leavesOn", &Values::leavesOn },
			{ "impactOn", &Values::impactOn }, { "npcOn", &Values::npcOn }, { "moveOn", &Values::moveOn },
			{ "turnOn", &Values::turnOn }, { "crouchOn", &Values::crouchOn }, { "jumpOn", &Values::jumpOn },
			{ "landOn", &Values::landOn }, { "stopOn", &Values::stopOn },
			{ "debug", &Values::debug } };
	}

	void Load()
	{
		std::ifstream file(kPath);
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
			const auto number = std::strtof(line.c_str() + equals + 1, nullptr);
			for (const auto& [key, value] : kNumbers) {
				if (name == key) {
					values.*value = number;
				}
			}
			for (const auto& [key, value] : kSwitches) {
				if (name == key) {
					values.*value = number > 0.0F;
				}
			}
		}
	}

	void Save()
	{
		std::ofstream file(kPath, std::ios::trunc);
		file << "# Quit Rattling settings, also editable in F4SE Menu Framework. Volumes are 0 to 1;\n"
				"# switches are 0 or 1. npc scales the volumes for everyone but the player.\n";
		for (const auto& [key, value] : kNumbers) {
			file << key << '=' << values.*value << '\n';
		}
		for (const auto& [key, value] : kSwitches) {
			file << key << '=' << (values.*value ? 1 : 0) << '\n';
		}
		if (!file) {
			REX::WARN("Couldn't save QuitRattling.ini");
		}
	}
}
