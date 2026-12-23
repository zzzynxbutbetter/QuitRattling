#pragma once

namespace Settings
{
	struct Values
	{
		float master = 1.0F;
		float cloth = 0.12F;
		float gear = 0.25F;
		float foliage = 0.55F;
		float impact = 1.0F;
		float npc = 0.8F;
		float npcDistance = 1800.0F;
		float npcCount = 8.0F;
		float debug = 1.0F;
	};

	inline Values values;

	// Reads F4SE/Plugins/QuitRattling.ini; missing keys keep the defaults above.
	void Load();
}
