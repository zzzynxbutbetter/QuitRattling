#include "Foliage.h"

#include "Settings.h"
#include "Sounds.h"

namespace Foliage
{
	namespace
	{
		using Sounds::Sound;

		// What can lie underfoot: the mesh list's last columns in order, then dry sticks.
		struct Under
		{
			Sound sound;
			bool Settings::Values::*on;
			float Settings::Values::*volume;
		};
		constexpr Under kUnder[] = { { Sound::kPebbles, &Settings::Values::pebbleOn, &Settings::Values::pebble },
			{ Sound::kWoodDebris, &Settings::Values::woodDebrisOn, &Settings::Values::woodDebris },
			{ Sound::kMetalDebris, &Settings::Values::metalDebrisOn, &Settings::Values::metalDebris },
			{ Sound::kGlassDebris, &Settings::Values::glassOn, &Settings::Values::glass },
			{ Sound::kTrash, &Settings::Values::trashOn, &Settings::Values::trash },
			{ Sound::kMeat, &Settings::Values::meatOn, &Settings::Values::meat },
			{ Sound::kStickSnap, &Settings::Values::snapOn, &Settings::Values::snap } };
		constexpr std::size_t  kColumns = std::size(kUnder) - 1;
		constexpr std::uint8_t kSticks = 1 << kColumns;
		constexpr std::uint8_t kMetal = 1 << 2;
		constexpr std::size_t  kGlassColumn = 3;
		constexpr std::uint8_t kMeat = 1 << 5;

		struct Mesh
		{
			bool  heavy = false;
			bool  rustles = false;
			bool  trunk = false;
			bool  overhead = false;
			std::uint8_t under = 0;  // what lies underfoot, a bit for each of kUnder
			bool  box = false;
			float radius = 0, trunkRadius = 0, height = 0;
			float boxX = 0, boxY = 0, length = 0, width = 0, angle = 0;
		};

		// One placed plant near the player, in world terms.
		struct Plant
		{
			std::uint32_t id;  // unique per placement, including parts of a static collection
			const Mesh*   mesh;
			RE::NiPoint3  position;
			float         cos, sin, scale;
		};

		struct Placement  // a BSSimpleList node
		{
			RE::BGSStaticCollection::REF_COL_DATA value;
			const Placement*                      next;
		};

		std::unordered_map<std::string, Mesh> meshes;
		std::vector<Plant>                    plants;
		std::vector<std::pair<RE::NiPointer<RE::Actor>, std::uint8_t>> corpses;  // with what each sounds like
		RE::NiPoint3                          scanned;
		float                                 scanAge = 1000.0F;

		constexpr float kScanRadius = 2800.0F;  // covers the NPC distance plus the largest mesh
		constexpr float kActorRadius = 24.0F;

		// cattails01: a plant this size or larger rustles at full volume.
		constexpr float kFullRadius = 158.0F;
		constexpr float kFullHeight = 196.0F;
		constexpr float kSmallest = 0.25F;  // volume share of the smallest plants

		std::string Lower(std::string_view a_path)
		{
			std::string out{ a_path };
			for (auto& c : out) {
				c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (out.starts_with("meshes\\")) {
				out.erase(0, 7);
			}
			return out;
		}

		// Mutilated Dead Bodies' meshes count without being listed: what lies low enough to step on.
		const Mesh* Body(const std::string& a_model, const RE::TESBoundObject& a_base)
		{
			const auto& low = a_base.boundData.boundMin;
			const auto& high = a_base.boundData.boundMax;
			if (!a_model.starts_with("mutilateddeadbodies\\") || low.z > 40 || high.z > 100) {
				return nullptr;
			}
			Mesh mesh;
			mesh.under = kMeat;
			mesh.box = true;
			mesh.boxX = (low.x + high.x) / 2.0F;
			mesh.boxY = (low.y + high.y) / 2.0F;
			mesh.length = static_cast<float>(high.x - low.x);
			mesh.width = static_cast<float>(high.y - low.y);
			mesh.height = static_cast<float>(high.z);
			return &meshes.emplace(a_model, mesh).first->second;
		}

		// What a dead actor sounds like underfoot: animals and ghouls like meat, robots and gen 1 and 2
		// synths like metal, people not at all.
		std::uint8_t Remains(const RE::Actor& a_actor)
		{
			const auto race = a_actor.GetRace();
			if (!race) {
				return 0;
			}
			if (race->HasKeywordString("ActorTypeSynth") || race->HasKeywordString("ActorTypeRobot")) {
				return kMetal;
			}
			for (const auto keyword : { "ActorTypeAnimal", "ActorTypeCreature", "ActorTypeGhoul", "ActorTypeFeralGhoul" }) {
				if (race->HasKeywordString(keyword)) {
					return kMeat;
				}
			}
			// These two Far Harbor creatures have no type keyword.
			const std::string_view name{ race->formEditorID.c_str() };
			return name.contains("FogCrawler") || name.contains("HermitCrab") ? kMeat : 0;
		}

		// Whether the feet are on a corpse, going by its bounds, which follow the ragdoll.
		std::uint8_t CorpsesAt(const RE::NiPoint3& a_position)
		{
			std::uint8_t under = 0;
			for (const auto& [actor, kind] : corpses) {
				const auto object = actor->Get3D();
				if (!object) {
					continue;
				}
				const auto& bound = object->worldBound;
				const auto  dx = a_position.x - bound.center.x;
				const auto  dy = a_position.y - bound.center.y;
				if (std::hypot(dx, dy) < bound.fRadius * 0.6F && std::abs(a_position.z - bound.center.z) < bound.fRadius + 20.0F) {
					under |= kind;
				}
			}
			return under;
		}

		const Mesh* Find(const RE::TESForm* a_base)
		{
			const RE::TESModel* model = nullptr;
			switch (a_base->GetFormType()) {
			case RE::ENUM_FORM_ID::kSTAT:
				model = static_cast<const RE::TESObjectSTAT*>(a_base);
				break;
			case RE::ENUM_FORM_ID::kMSTT:
				model = static_cast<const RE::BGSMovableStatic*>(a_base);
				break;
			case RE::ENUM_FORM_ID::kTREE:
				model = static_cast<const RE::TESObjectTREE*>(a_base);
				break;
			case RE::ENUM_FORM_ID::kCONT:
				model = static_cast<const RE::TESObjectCONT*>(a_base);
				break;
			case RE::ENUM_FORM_ID::kFLOR:
				model = static_cast<const RE::TESFlora*>(a_base);
				break;
			default:
				return nullptr;
			}
			const auto name = Lower(model->GetModel());
			const auto entry = meshes.find(name);
			return entry != meshes.end() ? &entry->second : Body(name, *static_cast<const RE::TESBoundObject*>(a_base));
		}

		void Add(std::uint32_t a_id, const Mesh* a_mesh, const RE::NiPoint3& a_position, float a_angle, float a_scale)
		{
			plants.push_back({ a_id, a_mesh, a_position, std::cos(a_angle), std::sin(a_angle), a_scale });
		}

		void Scan(const RE::NiPoint3& a_origin)
		{
			plants.clear();
			corpses.clear();
			const auto tes = RE::TES::GetSingleton();
			if (!tes) {
				return;
			}
			std::uint32_t references = 0;
			tes->ForEachReferenceInRange(a_origin, kScanRadius, [&](RE::TESObjectREFR* a_ref) {
				const auto base = a_ref ? a_ref->GetObjectReference() : nullptr;
				if (!base || a_ref->IsDisabled() || a_ref->IsDeleted()) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				++references;
				if (a_ref->Is(RE::ENUM_FORM_ID::kACHR)) {
					const auto actor = static_cast<RE::Actor*>(a_ref);
					if (const auto kind = actor->IsDead(true) ? Remains(*actor) : std::uint8_t{ 0 }) {
						corpses.emplace_back(RE::NiPointer<RE::Actor>(actor), kind);
					}
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const auto position = a_ref->GetPosition();
				const auto angle = a_ref->GetAngleZ();
				const auto scale = a_ref->refScale / 100.0F;
				const auto id = a_ref->GetFormID();

				if (const auto mesh = Find(base)) {
					Add(id, mesh, position, angle, scale);
				} else if (base->Is(RE::ENUM_FORM_ID::kSCOL)) {
					// A static collection places many parts; each plant part counts on its own.
					const auto collection = static_cast<RE::BGSStaticCollection*>(base);
					const auto c = std::cos(angle), s = std::sin(angle);
					std::uint32_t part = 0;
					if (collection->dataMap) {
						for (const auto& [object, placements] : *collection->dataMap) {
							const auto mesh2 = object ? Find(object) : nullptr;
							if (!mesh2 || !placements) {
								continue;
							}
							// The list's own iterators don't compile for a value type, so walk its nodes.
							for (auto node = reinterpret_cast<const Placement*>(placements); node; node = node->next) {
								const auto& placement = node->value;
								if (placement.scale <= 0.0F) {
									continue;  // the empty head of an empty list
								}
								const auto& at = placement.location;
								const RE::NiPoint3 world{ position.x + (at.x * c + at.y * s) * scale,
									position.y + (at.y * c - at.x * s) * scale, position.z + at.z * scale };
								Add(id ^ (++part * 0x9E3779B1), mesh2, world, angle + placement.angle.z, scale * placement.scale);
							}
						}
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			if (Settings::values.debug) {
				REX::DEBUG("Scan: {} references, {} listed plants", references, plants.size());
			}
		}

		// How far into the plant's rustle area the actor is, 0 outside to 1 at its middle.
		float Depth(const Plant& a_plant, float a_dx, float a_dy)
		{
			const auto& mesh = *a_plant.mesh;
			const auto  reach = kActorRadius / a_plant.scale;
			// Into model space: reference yaw is clockwise seen from above.
			const auto x = (a_dx * a_plant.cos - a_dy * a_plant.sin) / a_plant.scale;
			const auto y = (a_dx * a_plant.sin + a_dy * a_plant.cos) / a_plant.scale;
			if (!mesh.box) {
				const auto edge = mesh.radius + reach;
				return std::max(1.0F - std::hypot(x, y) / std::max(edge, 1.0F), 0.0F);
			}
			const auto c = std::cos(mesh.angle), s = std::sin(mesh.angle);
			const auto u = (x - mesh.boxX) * c + (y - mesh.boxY) * s;
			const auto v = (y - mesh.boxY) * c - (x - mesh.boxX) * s;
			const auto across = mesh.length / 2 + reach, side = mesh.width / 2 + reach;
			return std::max(std::min(1.0F - std::abs(u) / across, 1.0F - std::abs(v) / side), 0.0F);
		}

		// Volume share by how large the placed plant is.
		float SizeVolume(const Plant& a_plant)
		{
			const auto& mesh = *a_plant.mesh;
			const auto  radius = mesh.box ? (mesh.length + mesh.width) / 4 : mesh.radius;
			const auto  size = std::sqrt(radius / kFullRadius * (mesh.height / kFullHeight)) * a_plant.scale;
			return std::clamp(size, kSmallest, 1.0F);
		}

		void PlayLeaves(RE::Actor& a_actor, Actors::State& a_state)
		{
			// When and how far up the tree.
			struct Shake
			{
				float time, height;
			};
			constexpr Shake kShakes[] = { { 0.15F, 1.0F / 3.0F }, { 0.25F, 2.0F / 3.0F } };

			a_state.leavesAge += a_state.frameTime;
			while (a_state.leavesPlayed < std::size(kShakes) && a_state.leavesAge >= kShakes[a_state.leavesPlayed].time) {
				// Any take for the lower one, any of the others for the upper.
				static std::minstd_rand engine{ std::random_device{}() };
				const auto first = a_state.leavesPlayed == 0;
				a_state.leavesTake = first ? engine() % Sounds::kLeafTakes :
				                             (a_state.leavesTake + 1 + engine() % (Sounds::kLeafTakes - 1)) % Sounds::kLeafTakes;
				const auto  sound = static_cast<Sound>(std::to_underlying(Sound::kLeaves) + a_state.leavesTake);
				const auto& shake = kShakes[a_state.leavesPlayed++];
				auto        position = a_state.leavesBase;
				position.z += a_state.leavesHeight * shake.height;
				if (Settings::values.leavesOn) {
					Sounds::Play(sound, a_actor,
						Actors::Scale(a_actor, a_state.leavesVolume * Settings::values.leaves), 1.0F, nullptr, &position);
				}
			}
		}

		void Play(RE::Actor& a_actor, Sound a_sound, float a_volume)
		{
			Sounds::Play(a_sound, a_actor, Actors::Scale(a_actor, a_volume));
		}

		// A mixed pile gives one of its sounds each time, and some steps none.
		void PlayUnder(RE::Actor& a_actor, const Actors::State& a_state, std::uint8_t a_under, float a_pace)
		{
			std::array<const Under*, std::size(kUnder)> on{};
			std::size_t                                 count = 0;
			for (std::size_t i = 0; i < std::size(kUnder); ++i) {
				if ((a_under & (1 << i)) && Settings::values.*kUnder[i].on) {
					on[count++] = &kUnder[i];
				}
			}
			if (count == 0) {
				return;
			}
			static std::minstd_rand engine{ std::random_device{}() };
			if (std::uniform_real_distribution<float>(0.0F, 1.0F)(engine) >= Settings::values.underChance) {
				return;
			}
			const auto* picked = on[engine() % count];
			// There is some glass among the litter.
			if (picked->sound == Sound::kTrash && Settings::values.glassOn &&
				std::uniform_real_distribution<float>(0.0F, 1.0F)(engine) < Settings::values.trashGlass) {
				picked = &kUnder[kGlassColumn];
			}
			const auto& under = *picked;
			const auto  volume = (a_state.sneaking ? 0.6F : 1.0F) * a_pace;
			// A sprint through glass sounds more like a fall into it.
			const auto sound = under.sound == Sound::kGlassDebris &&
			                           static_cast<const RE::IMovementState&>(a_actor).DoGetSprinting() ?
			                       Sound::kGlassSprint :
			                       under.sound;
			// Another's stick snap has its own volume, as it is what gives them away.
			if (!Actors::IsPlayer(a_actor) && under.sound == Sound::kStickSnap) {
				Sounds::Play(sound, a_actor, volume * Settings::values.npcPlants);
			} else {
				Play(a_actor, sound, volume * Settings::values.*under.volume);
			}
		}


	}

	std::size_t Load()
	{
		meshes.clear();
		std::ifstream file("Data/F4SE/Plugins/QuitRattling_meshes.tsv");
		for (std::string line; std::getline(file, line);) {
			if (line.starts_with('#')) {
				continue;
			}
			std::vector<std::string> fields;
			for (std::size_t from = 0; from <= line.size();) {
				const auto tab = std::min(line.find('\t', from), line.size());
				fields.push_back(line.substr(from, tab - from));
				from = tab + 1;
			}
			if (fields.size() < 14) {
				continue;
			}
			const auto number = [&](std::size_t i) { return std::strtof(fields[i].c_str(), nullptr); };
			Mesh       mesh;
			mesh.rustles = fields[1] != "none";
			mesh.heavy = fields[1] == "high";
			mesh.trunk = number(2) > 0;
			mesh.overhead = number(3) > 0;
			mesh.under = number(4) > 0 ? kSticks : 0;
			for (std::size_t i = 0; i < kColumns; ++i) {
				if (fields.size() > 14 + i && number(14 + i) > 0) {
					mesh.under |= 1 << i;
				}
			}
			mesh.box = fields[5] == "box";
			mesh.radius = number(6);
			mesh.trunkRadius = number(7);
			mesh.height = number(8);
			mesh.boxX = number(9);
			mesh.boxY = number(10);
			mesh.length = number(11);
			mesh.width = number(12);
			mesh.angle = number(13) * std::numbers::pi_v<float> / 180.0F;
			meshes.emplace(Lower(fields[0]), mesh);
		}
		return meshes.size();
	}

	std::optional<Trunk> TrunkAhead(const Actors::State& a_state)
	{
		for (const auto& plant : plants) {
			const auto& mesh = *plant.mesh;
			if (!mesh.trunk) {
				continue;
			}
			const auto dx = a_state.position.x - plant.position.x;
			const auto dy = a_state.position.y - plant.position.y;
			const auto dz = a_state.position.z - plant.position.z;
			if (dz < -128.0F || dz > std::max(mesh.height * plant.scale, 60.0F)) {
				continue;
			}
			// The trunk is solid, so touching it is as close as an actor gets.
			const auto distance = std::hypot(dx, dy);
			if (distance < mesh.trunkRadius * plant.scale + kActorRadius + 10.0F && distance > 0.0F &&
				-(dx * a_state.direction.x + dy * a_state.direction.y) / distance > 0.4F) {
				return Trunk{ mesh.overhead, plant.position, mesh.height * plant.scale };
			}
		}
		return std::nullopt;
	}

	void ShakeLeaves(Actors::State& a_state, const RE::NiPoint3& a_base, float a_height, float a_volume)
	{
		a_state.leavesPlayed = 0;
		a_state.leavesAge = 0.0F;
		a_state.leavesVolume = a_volume;
		a_state.leavesHeight = std::clamp(a_height, 300.0F, 2400.0F);
		a_state.leavesBase = a_base;
	}

	void Reset()
	{
		plants.clear();
		corpses.clear();
		scanAge = 1000.0F;
	}

	void Update(RE::Actor& a_actor, Actors::State& a_state)
	{
		const auto delta = a_state.frameTime;
		if (Actors::IsPlayer(a_actor)) {
			scanAge += delta;
			if (scanAge > 1.0F || scanned.GetSquaredDistance(a_state.position) > 200.0F * 200.0F) {
				scanned = a_state.position;
				scanAge = 0.0F;
				Scan(scanned);
			}
		}
		a_state.hitCooldown -= delta;
		a_state.leavesCooldown -= delta;
		const auto pace = Actors::PaceFactor(a_actor, a_state);
		PlayLeaves(a_actor, a_state);

		std::vector<std::uint32_t> touching;
		const Plant*               deepest = nullptr;
		float                      depth = 0.0F;
		std::uint8_t               underfoot = 0;
		for (const auto& plant : plants) {
			const auto& mesh = *plant.mesh;
			const auto  dx = a_state.position.x - plant.position.x;
			const auto  dy = a_state.position.y - plant.position.y;
			// Rubble is picked without a height, and piles are walked over.
			const auto  height = std::max(mesh.height * plant.scale, (mesh.under & ~kSticks) ? 150.0F : 60.0F);
			const auto  dz = a_state.position.z - plant.position.z;
			if (dz < -128.0F || dz > height) {
				continue;
			}

			if (!mesh.rustles && !mesh.under && !(mesh.overhead && !mesh.trunk)) {
				continue;
			}
			const auto inside = Depth(plant, dx, dy);
			if (inside <= 0.0F) {
				continue;
			}
			touching.push_back(plant.id);
			underfoot |= mesh.under;
			const bool isNew = !std::ranges::contains(a_state.touching, plant.id);
			if (isNew && Settings::values.debug && Actors::IsPlayer(a_actor)) {
				REX::INFO("Into plant {:08X} at {:.0f} units/s{}: pace volume {:.2f}", plant.id, a_state.speed,
					a_state.sneaking ? ", crouched" : "", pace);
			}
			// A heavy plant wins over a light one; otherwise the deepest.
			if (mesh.rustles && (!deepest || (mesh.heavy != deepest->mesh->heavy ? mesh.heavy : inside > depth))) {
				deepest = &plant;
				depth = inside;
			}
			if (isNew && mesh.overhead && !mesh.trunk && a_state.speed > 60.0F && a_state.leavesCooldown <= 0.0F) {
				a_state.leavesCooldown = 2.0F;
				ShakeLeaves(a_state, plant.position, mesh.height * plant.scale, 1.0F);
			}
		}
		a_state.touching = std::move(touching);

		// Underfoot sounds belong to the footfall.
		if (a_state.stepped && !a_state.inAir) {
			underfoot |= CorpsesAt(a_state.position);
			if (underfoot) {
				PlayUnder(a_actor, a_state, underfoot, pace);
			}
		}

		// The rustle lasts as long as the actor is moving inside a plant.
		float volume = 0.0F;
		if (deepest && Settings::values.foliageOn && a_state.speed > 15.0F) {
			// Silent at the rim, full from halfway in.
			const auto edge = std::min(depth * 2.0F, 1.0F);
			// The player's follows PaceFactor; others keep a simple rise with speed.
			// Crouched, a full-pace rustle is kept well under a standing one.
			const auto crouch = !a_state.sneaking ? 1.0F : Actors::IsPlayer(a_actor) ? 0.4F : 0.8F;
			const auto speed = Actors::IsPlayer(a_actor) ?
			                       pace :
			                       std::clamp(a_state.speed / 400.0F, a_state.sneaking ? 0.5F : 0.3F, 1.0F);
			volume = speed * edge * edge * (3.0F - 2.0F * edge) * SizeVolume(*deepest) * crouch;
			volume *= Actors::IsPlayer(a_actor) ? Settings::values.foliage : Settings::values.npcPlants;
		}
		// Quick to die away, so that leaving a plant is heard to end.
		a_state.rustle.Update(deepest && deepest->mesh->heavy ? Sound::kRustleHeavy : Sound::kRustleLight, a_actor, volume, delta, 3.0F,
			8.0F, 1.0F, 250);
	}
}
