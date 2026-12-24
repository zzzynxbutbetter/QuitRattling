#pragma once

// Data/F4SE/Plugins/QuitRattling.ini, also edited by the menu.
namespace Settings
{
	struct Values
	{
		// Volumes, 0 to 1.
		float master = 1.0F;
		float cloth = 0.12F;
		float gear = 0.25F;
		float foliage = 0.45F;  // bush rustle
		float snap = 0.45F;
		float leaves = 0.45F;
		float impact = 1.0F;  // walls and tree trunks
		float npc = 0.8F;  // on top of the above, for everyone but the player

		float npcDistance = 1800.0F;
		float npcCount = 8.0F;

		bool clothOn = true;
		bool gearOn = true;
		bool foliageOn = true;
		bool snapOn = true;
		bool leavesOn = true;
		bool impactOn = true;
		bool npcOn = true;
		// Which motions make cloth and gear sounds.
		bool moveOn = true;
		bool turnOn = true;
		bool crouchOn = true;
		bool jumpOn = true;
		bool landOn = true;
		bool stopOn = true;
		bool debug = true;
	};

	inline Values values;

	void Load();
	void Save();
}
