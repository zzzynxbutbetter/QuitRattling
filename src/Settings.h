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
		Volumes cloth = { 0.1F, 0.07F, 0.2F, 0.15F, 0.25F, 0.25F, 0.3F, 0.2F };
		Volumes gear = { 0.2F, 0.25F, 0.5F, 0.2F, 0.3F, 0.6F, 0.75F, 0.25F };
		float   foliage = 0.4F;  // bush rustle
		float   snap = 0.4F;          // stick snaps, wood creaks and metal croaks
		float   pebble = 0.3F;
		float   woodDebris = 0.2F;
		float   metalDebris = 0.25F;
		float   glass = 0.4F;
		float   trash = 0.25F;
		float   meat = 0.4F;  // corpses
		float   creakChance = 0.1F;   // of a creak or croak on each step on wood or metal
		float   creakGap = 2.0F;      // seconds, at least, between one actor's creaks and croaks
		float   underChance = 0.9F;  // of an underfoot sound on a footstep over debris or sticks, snaps included
		float   trashGlass = 0.25F;  // of a footstep's litter sound being glass instead
		float   drip = 0.7F;     // water running off after wading
		float   squelch = 0.7F;  // wet footsteps, fading as they dry
		float   leaves = 0.3F;
		float   slide = 0.4F;
		float   slideAngle = 80.0F;  // degrees of sudden turn that make the feet slide
		float   impact = 1.0F;  // walls and tree trunks
		float   npc = 1.0F;     // on top of the above, for everyone but the player
		float   npcPlants = 1.0F;  // their bush rustle, stick snaps, creaks and croaks, in place of foliage, snap and npc

		// Share of the plant and pebble volume left when walking slowly, standing. Crouched is silent.
		float slowVolume = 0.4F;
		// Their volume when sprinting or at MAIM speed 11, against 1 at speed 9.
		float fastVolume = 2.0F;

		float npcDistance = 2500.0F;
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
		bool popOn = true;
		bool dripOn = true;
		bool squelchOn = true;
		bool leavesOn = true;
		bool slideOn = true;
		bool impactOn = true;
		bool npcOn = true;
		bool debug = false;
	};

	inline Values values;

	void Load();
	void Save();
}
