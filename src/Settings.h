#pragma once

namespace Settings
{
	struct Values
	{
		float master = 1.0F;
		float cloth = 0.45F;
		float gear = 0.35F;
		float foliage = 0.8F;
		float impact = 0.9F;
		float npc = 0.8F;
		float npcDistance = 1800.0F;
		float npcCount = 8.0F;
		float debug = 1.0F;
	};

	inline Values values;

	// Reads F4SE/Plugins/QuitRattling.ini; missing keys keep the defaults above.
	void Load();
}
