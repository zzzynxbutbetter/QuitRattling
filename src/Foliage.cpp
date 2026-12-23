#include "Foliage.h"

#include "Settings.h"
#include "Sounds.h"

namespace Foliage
{
	namespace
	{
		using Sounds::Sound;

		struct Mesh
		{
			bool  heavy = false;
			bool  rustles = false;
			bool  trunk = false;
			bool  overhead = false;
			bool  snap = false;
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
			case RE::ENUM_FORM_ID::kFLOR:
				model = static_cast<const RE::TESFlora*>(a_base);
				break;
			default:
				return nullptr;
			}
			const auto entry = meshes.find(Lower(model->GetModel()));
			return entry != meshes.end() ? &entry->second : nullptr;
		}

		void Add(std::uint32_t a_id, const Mesh* a_mesh, const RE::NiPoint3& a_position, float a_angle, float a_scale)
		{
			plants.push_back({ a_id, a_mesh, a_position, std::cos(a_angle), std::sin(a_angle), a_scale });
		}

		void Scan(const RE::NiPoint3& a_origin)
		{
			plants.clear();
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

		void Play(RE::Actor& a_actor, Sound a_sound, float a_volume)
		{
			Sounds::Play(a_sound, a_actor, Actors::Scale(a_actor, a_volume));
		}

		void Leaves(RE::Actor& a_actor, float a_volume)
		{
			if (Settings::values.leavesOn) {
				Play(a_actor, Sound::kLeavesAbove, a_volume * Settings::values.leaves);
			}
		}

		void HitTrunk(RE::Actor& a_actor, Actors::State& a_state, const Plant& a_plant)
		{
			const auto speed = a_state.peakSpeed;
			const auto sound = speed < 200.0F ? Sound::kHitWoodWalk : speed < 450.0F ? Sound::kHitWoodRun : Sound::kHitWoodSprint;
			if (Settings::values.trunkOn) {
				Play(a_actor, sound, std::clamp(speed / 450.0F, 0.5F, 1.0F) * Settings::values.trunk);
			}
			if (a_plant.mesh->overhead) {
				Leaves(a_actor, std::clamp(speed / 400.0F, 0.4F, 1.0F));
			}
			a_state.hitCooldown = 0.6F;
		}

		// Drifts the loop's pitch and speed, so a long push through plants doesn't repeat itself.
		void Wander(Actors::State& a_state)
		{
			static std::minstd_rand engine{ std::random_device{}() };
			a_state.loopPitchTime -= a_state.frameTime;
			if (a_state.loopPitchTime <= 0.0F) {
				a_state.loopPitchTime = std::uniform_real_distribution<float>(0.4F, 1.2F)(engine);
				a_state.loopPitchTarget = std::uniform_real_distribution<float>(0.93F, 1.07F)(engine);
			}
			a_state.loopPitch += (a_state.loopPitchTarget - a_state.loopPitch) * std::min(a_state.frameTime * 3.0F, 1.0F);
			a_state.loop.SetFrequency(a_state.loopPitch);
		}

		// Eases the loop towards a_target volume, starting, switching or ending it as needed.
		void Rustle(RE::Actor& a_actor, Actors::State& a_state, Sound a_sound, float a_target)
		{
			const auto sound = std::to_underlying(a_sound);
			if (a_state.looping && a_target > 0.0F && a_state.loopSound != sound) {
				StopLoop(a_state);
			}
			const float rate = a_target > a_state.loopLevel ? 4.0F : 2.5F;
			a_state.loopLevel += (a_target - a_state.loopLevel) * std::min(a_state.frameTime * rate, 1.0F);
			if (a_target <= 0.0F && a_state.loopLevel < 0.03F) {
				StopLoop(a_state);
			} else if (a_state.looping) {
				Sounds::SetVolume(a_state.loop, a_state.loopLevel);
				Wander(a_state);
			} else if (a_target > 0.0F && a_state.loopLevel > 0.02F) {
				a_state.looping = Sounds::Start(a_sound, a_actor, a_state.loopLevel, a_state.loop);
				a_state.loopSound = sound;
				a_state.loopPitch = a_state.loopPitchTarget = 1.0F;
				a_state.loopPitchTime = 0.0F;
			}
		}
	}

	void StopLoop(Actors::State& a_state)
	{
		if (a_state.looping) {
			Sounds::Stop(a_state.loop);
			a_state.looping = false;
		}
		a_state.loopLevel = 0.0F;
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
			mesh.snap = number(4) > 0;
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

	bool HasTrunk(const RE::TESObjectREFR& a_refr)
	{
		const auto base = a_refr.GetObjectReference();
		const auto mesh = base ? Find(base) : nullptr;
		return mesh && mesh->trunk;
	}

	void Reset()
	{
		plants.clear();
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
		a_state.snapCooldown -= delta;
		a_state.hitCooldown -= delta;

		std::vector<std::uint32_t> touching;
		const Plant*               deepest = nullptr;
		float                      depth = 0.0F;
		for (const auto& plant : plants) {
			const auto& mesh = *plant.mesh;
			const auto  dx = a_state.position.x - plant.position.x;
			const auto  dy = a_state.position.y - plant.position.y;
			const auto  height = std::max(mesh.height * plant.scale, 60.0F);
			const auto  dz = a_state.position.z - plant.position.z;
			if (dz < -128.0F || dz > height) {
				continue;
			}

			if (mesh.trunk) {
				// The trunk is solid, so touching it is as close as an actor gets.
				const auto distance = std::hypot(dx, dy);
				if (distance < mesh.trunkRadius * plant.scale + kActorRadius + 10.0F) {
					const auto id = plant.id ^ 0x80000000;
					const bool towards = distance > 0 && -(dx * a_state.direction.x + dy * a_state.direction.y) / distance > 0.4F;
					// One hit per contact, and only once the trunk has actually stopped the actor.
					bool hit = std::ranges::contains(a_state.touching, id);
					if (!hit && towards && a_state.peakSpeed > 60.0F && a_state.slowTime >= Actors::State::kStopTime &&
						a_state.hitCooldown <= 0.0F) {
						HitTrunk(a_actor, a_state, plant);
						hit = true;
					}
					if (hit) {
						touching.push_back(id);
					}
				}
			}

			if (!mesh.rustles && !mesh.snap && !(mesh.overhead && !mesh.trunk)) {
				continue;
			}
			const auto inside = Depth(plant, dx, dy);
			if (inside <= 0.0F) {
				continue;
			}
			touching.push_back(plant.id);
			const bool isNew = !std::ranges::contains(a_state.touching, plant.id);
			if (mesh.rustles && (!deepest || inside > depth || (mesh.heavy && !deepest->mesh->heavy))) {
				deepest = &plant;
				depth = inside;
			}
			if (isNew && mesh.snap && Settings::values.snapOn && a_state.speed > 40.0F && a_state.snapCooldown <= 0.0F) {
				a_state.snapCooldown = 1.0F;
				Play(a_actor, Sound::kStickSnap, (a_state.sneaking ? 0.6F : 1.0F) * Settings::values.snap);
			}
			if (isNew && mesh.overhead && !mesh.trunk && a_state.speed > 60.0F) {
				Leaves(a_actor, 0.5F);
			}
		}
		a_state.touching = std::move(touching);

		// The rustle lasts as long as the actor is moving inside a plant.
		float volume = 0.0F;
		if (deepest && Settings::values.foliageOn && a_state.speed > 25.0F) {
			// Silent at the rim, full from halfway in.
			const auto edge = std::min(depth * 2.0F, 1.0F);
			volume = std::clamp(a_state.speed / 400.0F, 0.3F, 1.0F) * edge * edge * (3.0F - 2.0F * edge) *
			         SizeVolume(*deepest) * (a_state.sneaking ? 0.6F : 1.0F);
			volume = Actors::Scale(a_actor, volume * Settings::values.foliage);
		}
		Rustle(a_actor, a_state, deepest && deepest->mesh->heavy ? Sound::kRustleHeavy : Sound::kRustleLight, volume);
	}
}
