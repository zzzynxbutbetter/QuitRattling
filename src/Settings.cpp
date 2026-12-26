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
		struct PerMotion
		{
			std::string_view  key;
			Volumes Values::* value;
		};

		constexpr Number kNumbers[] = { { "master", &Values::master }, { "foliage", &Values::foliage },
			{ "snap", &Values::snap }, { "pebble", &Values::pebble },
			{ "woodDebris", &Values::woodDebris }, { "metalDebris", &Values::metalDebris }, { "glass", &Values::glass },
			{ "trash", &Values::trash }, { "meat", &Values::meat }, { "creak", &Values::creak }, { "underChance", &Values::underChance },
			{ "creakChance", &Values::creakChance },
			{ "creakGap", &Values::creakGap },
			{ "pop", &Values::pop }, { "popChance", &Values::popChance }, { "popGap", &Values::popGap },
			{ "slideAngle", &Values::slideAngle }, { "leaves", &Values::leaves },
			{ "drip", &Values::drip }, { "squelch", &Values::squelch },
			{ "slide", &Values::slide }, { "impact", &Values::impact }, { "npc", &Values::npc },
			{ "npcPlants", &Values::npcPlants },
			{ "slowVolume", &Values::slowVolume }, { "fastVolume", &Values::fastVolume }, { "npcDistance", &Values::npcDistance },
			{ "npcCount", &Values::npcCount } };
		constexpr Switch kSwitches[] = { { "clothOn", &Values::clothOn }, { "gearOn", &Values::gearOn },
			{ "foliageOn", &Values::foliageOn }, { "snapOn", &Values::snapOn }, { "pebbleOn", &Values::pebbleOn },
			{ "woodDebrisOn", &Values::woodDebrisOn }, { "metalDebrisOn", &Values::metalDebrisOn },
			{ "glassOn", &Values::glassOn }, { "trashOn", &Values::trashOn }, { "meatOn", &Values::meatOn }, { "creakOn", &Values::creakOn }, { "popOn", &Values::popOn },
			{ "dripOn", &Values::dripOn }, { "squelchOn", &Values::squelchOn },
			{ "leavesOn", &Values::leavesOn }, { "slideOn", &Values::slideOn }, { "impactOn", &Values::impactOn },
			{ "npcOn", &Values::npcOn }, { "debug", &Values::debug } };
		// Written as clothWalk, clothRun and so on.
		constexpr PerMotion kPerMotion[] = { { "cloth", &Values::cloth }, { "gear", &Values::gear } };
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
			for (const auto& [key, value] : kPerMotion) {
				if (name == key) {  // one volume for all motions, from an older ini
					values.*value = All(number);
				} else if (name.starts_with(key)) {
					for (std::size_t i = 0; i < kMotions; ++i) {
						if (name.substr(key.size()) == kMotionKeys[i]) {
							(values.*value)[i] = number;
						}
					}
				}
			}
		}
	}

	void Save()
	{
		std::ofstream file(kPath, std::ios::trunc);
		file << "# Quit Rattling settings, also editable in F4SE Menu Framework. Volumes are 0 to 1;\n"
				"# switches are 0 or 1. npc scales the volumes for everyone but the player;\n"
				"# npcPlants is instead the volume of their bush rustle, stick snaps, creaks and pops.\n";
		for (const auto& [key, value] : kNumbers) {
			file << key << '=' << values.*value << '\n';
		}
		for (const auto& [key, value] : kPerMotion) {
			for (std::size_t i = 0; i < kMotions; ++i) {
				file << key << kMotionKeys[i] << '=' << (values.*value)[i] << '\n';
			}
		}
		for (const auto& [key, value] : kSwitches) {
			file << key << '=' << (values.*value ? 1 : 0) << '\n';
		}
		if (!file) {
			REX::WARN("Couldn't save QuitRattling.ini");
		}
	}
}
