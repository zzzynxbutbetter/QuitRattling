#pragma once

// Data/F4SE/Plugins/QuitRattling.ini, also edited by the menu.
namespace Settings
{
	// The motions that make cloth and gear sounds, each with its own volume.
	enum Motion : std::size_t
	{
		kWalk,
		kRun,
		kSprint,
		kTurn,
		kCrouch,  // crouching and standing up
		kJump,
		kLand,
		kStop,  // stopping, which leaning also sets off
		kMotions
	};

	inline constexpr const char* kMotionKeys[kMotions] = { "Walk", "Run", "Sprint", "Turn", "Crouch", "Jump", "Land", "Stop" };

	using Volumes = std::array<float, kMotions>;

	constexpr Volumes All(float a_volume)
	{
		Volumes volumes{};
		volumes.fill(a_volume);
		return volumes;
	}

	struct Values
	{
		// Volumes, 0 to 1.
		float   master = 1.0F;
		Volumes cloth = All(0.15F);
		Volumes gear = All(0.3F);
		float   foliage = 0.45F;  // bush rustle
		float   snap = 0.45F;
		float   pebble = 0.45F;
		float   woodDebris = 0.45F;
		float   metalDebris = 0.45F;
		float   glass = 0.45F;
		float   trash = 0.45F;
		float   meat = 0.45F;  // corpses
		float   creak = 0.45F;  // wooden floors
		float   underChance = 0.8F;  // of an underfoot sound on a footstep over debris or sticks
		float   drip = 0.7F;     // water running off after wading
		float   squelch = 0.7F;  // wet footsteps, fading as they dry
		float   leaves = 0.6F;
		float   slide = 0.5F;
		float   slideAngle = 110.0F;  // degrees of sudden turn that make the feet slide
		float   impact = 1.0F;  // walls and tree trunks
		float   npc = 0.8F;     // on top of the above, for everyone but the player
		float   npcPlants = 1.0F;  // their bush rustle and stick snaps, in place of foliage, snap and npc

		// Share of the plant and pebble volume left when walking slowly, standing. Crouched is silent.
		float slowVolume = 0.2F;
		// Their volume when sprinting or at MAIM speed 11, against 1 at speed 9.
		float fastVolume = 1.4F;

		float npcDistance = 2000.0F;
		float npcCount = 8.0F;

		bool clothOn = true;
		bool gearOn = true;
		bool foliageOn = true;
		bool snapOn = true;
		bool pebbleOn = true;
		bool woodDebrisOn = true;
		bool metalDebrisOn = true;
		bool glassOn = true;
		bool trashOn = true;
		bool meatOn = true;
		bool creakOn = true;
		bool dripOn = true;
		bool squelchOn = true;
		bool leavesOn = true;
		bool slideOn = true;
		bool impactOn = true;
		bool npcOn = true;
		bool debug = true;
	};

	inline Values values;

	void Load();
	void Save();
}
