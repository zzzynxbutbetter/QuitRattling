#include "Impact.h"

#include "Foliage.h"
#include "Settings.h"
#include "Sounds.h"

namespace Impact
{
	namespace
	{
		using Sounds::Sound;

		enum class Surface
		{
			kNone,
			kConcrete,
			kWood,
			kMetal
		};

		struct Hit
		{
			Surface     surface = Surface::kNone;
			const char* material = "";
			float       distance = 0.0F;
		};

		// bhkUtilFunctions::GetMaterialForShape(const hknpShape*, shape key), as TES::GetMaterialType
		// calls it after a pick. See ARCHITECTURE.md#ImpactSlide
		std::uint32_t MaterialAt(RE::bhkPickData& a_pick)
		{
			const auto body = a_pick.GetBody();
			if (!body || !body->m_shape) {
				return 0;
			}
			using func_t = std::uint32_t (*)(const RE::hknpShape*, std::uint32_t);
			static REL::Relocation<func_t> func{ REL::VariantID{ 1349330, 2278083 } };  // NG/AE untested
			const auto shapeKey = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::byte*>(&a_pick) + 0xA8);
			return func(body->m_shape, shapeKey);
		}

		bool Contains(std::string_view a_text, std::initializer_list<std::string_view> a_words)
		{
			std::string lower{ a_text };
			for (auto& c : lower) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return std::ranges::any_of(a_words, [&](auto a_word) { return lower.find(a_word) != std::string::npos; });
		}

		Hit Classify(std::uint32_t a_materialID)
		{
			for (const auto type : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::BGSMaterialType>()) {
				if (!type || type->materialID != a_materialID) {
					continue;
				}
				const auto name = type->materialName.c_str();
				// Soft ground and bodies are not walls.
				if (Contains(name, { "dirt", "grass", "mud", "sand", "snow", "water", "skin", "flesh", "organic" })) {
					return { Surface::kNone, name };
				}
				if (Contains(name, { "wood", "tree", "cardboard" })) {
					return { Surface::kWood, name };
				}
				if (Contains(name, { "metal", "chain", "barrel", "car" })) {
					return { Surface::kMetal, name };
				}
				return { Surface::kConcrete, name };
			}
			return {};
		}

		constexpr std::uint32_t kCharController = 30;

		// The layers a character controller collides with, from the collision layer records, which
		// every runtime reads the same way. A pair listed by either layer collides.
		std::uint64_t MaskFromRecords()
		{
			std::uint64_t mask = 0;
			for (const auto layer : RE::TESDataHandler::GetSingleton()->GetFormArray<RE::BGSCollisionLayer>()) {
				if (!layer || layer->collisionIdx >= 64) {
					continue;
				}
				for (const auto other : layer->collidesWith) {
					if (!other || other->collisionIdx >= 64) {
						continue;
					}
					if (layer->collisionIdx == kCharController) {
						mask |= 1ULL << other->collisionIdx;
					}
					if (other->collisionIdx == kCharController) {
						mask |= 1ULL << layer->collisionIdx;
					}
				}
			}
			return mask;
		}

		// The engine's own table on 1.10.163, the one runtime where its address is known.
		std::uint64_t CharacterMask()
		{
			static const auto records = MaskFromRecords();
			if (!REX::FModule::IsRuntimeOG()) {
				return records;
			}
			static const auto filterRoot = REL::Relocation<std::uintptr_t*>{ REL::ID(0x729f7) };
			const auto        base = *filterRoot;
			if (!base) {
				return 0;
			}
			const auto engine = *reinterpret_cast<const std::uint64_t*>(base + 0x1A0 + kCharController * 8);
			static bool compared = false;
			if (!compared) {
				compared = true;
				REX::INFO("Character collision mask: engine {:016X}, records {:016X}", engine, records);
			}
			return engine;
		}

		// Casts from a_from to a_to against what a character controller collides with.
		Hit Cast(RE::TESObjectCELL& a_cell, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			// One pick object, reset per cast, as in GunsAreHeavy's RaycastUtils.
			static RE::bhkPickData pick;
			const auto             mask = CharacterMask();
			if (!mask) {
				return {};
			}
			// Layers that must not count as walls, by bit; see GunsAreHeavy's RaycastUtils.
			constexpr std::uint64_t kIgnored = (1ULL << 3) | (1ULL << 7) | (1ULL << 12) | (1ULL << 16) | (1ULL << 22) |
			                                   (1ULL << 24) | (1ULL << 26) | (1ULL << 28) | (1ULL << 30) | (1ULL << 33) |
			                                   (1ULL << 38) | (1ULL << 45) | (1ULL << 52) | (1ULL << 54) | (1ULL << 56);

			pick.Reset();
			pick.SetStartEnd(a_from, a_to);
			*reinterpret_cast<std::uint32_t*>(reinterpret_cast<std::byte*>(&pick) + 0x0C) = kCharController << 16;
			pick.customCollideLayers = mask & ~kIgnored;
			static_cast<void>(a_cell.Pick(pick));  // the hit object isn't needed
			if (!pick.HasHit() || pick.GetHitFraction() >= 1.0F) {
				return {};
			}
			auto hit = Classify(MaterialAt(pick));
			hit.distance = pick.GetHitFraction() * a_from.GetDistance(a_to);
			return hit;
		}

		constexpr float kMinimumSpeed = 60.0F;  // going into the bump
		constexpr float kReach = 40.0F;         // from the actor's centre
		constexpr float kSide = 0.6F;           // radians

		// Straight ahead, then to each side for corners and angled walls. At kSide a ray stays within
		// the actor's own width, so a wall walked alongside isn't reached.
		Hit WallAhead(RE::TESObjectCELL& a_cell, const Actors::State& a_state)
		{
			const auto& ahead = a_state.direction;
			for (const float angle : { 0.0F, kSide, -kSide }) {
				const auto c = std::cos(angle), s = std::sin(angle);
				for (const float height : { 90.0F, 50.0F }) {
					auto from = a_state.position;
					from.z += height;
					auto to = from;
					to.x += (ahead.x * c - ahead.y * s) * kReach;
					to.y += (ahead.x * s + ahead.y * c) * kReach;
					if (const auto hit = Cast(a_cell, from, to); hit.surface != Surface::kNone) {
						return hit;
					}
				}
			}
			return {};
		}

		// Now and then a wooden or metal floor gives underfoot.
		void Creak(RE::Actor& a_actor, Actors::State& a_state)
		{
			const auto& settings = Settings::values;
			a_state.creakCooldown -= a_state.frameTime;
			if (!a_state.stepped || a_state.inAir || a_state.speed < 15.0F) {
				return;
			}
			static std::minstd_rand engine{ std::random_device{}() };
			const auto roll = [](float a_chance) {
				return std::uniform_real_distribution<float>(0.0F, 1.0F)(engine) < a_chance;
			};
			// Creaks and croaks share the chance and the gap.
			if (a_state.creakCooldown > 0.0F || !(settings.creakOn || settings.popOn) || !roll(settings.creakChance)) {
				return;
			}
			auto from = a_state.position;
			from.z += 50.0F;
			auto to = a_state.position;
			to.z -= 40.0F;
			const auto surface = Cast(*a_actor.GetParentCell(), from, to).surface;
			const bool creak = settings.creakOn && surface == Surface::kWood;
			if (!creak && !(settings.popOn && surface == Surface::kMetal)) {
				return;
			}
			a_state.creakCooldown = settings.creakGap;
			// Another's has the volume of their stick snaps, as it gives them away too.
			const auto volume = Actors::IsPlayer(a_actor) ? settings.snap : settings.npcPlants;
			Sounds::Play(creak ? Sound::kWoodCreak : Sound::kMetalPop, a_actor,
				(a_state.sneaking ? 0.6F : 1.0F) * Actors::PaceFactor(a_actor, a_state) * volume);
		}

		Sound SoundFor(Surface a_surface, float a_speed)
		{
			const int tier = a_speed < 200.0F ? 0 : a_speed < 450.0F ? 1 : 2;
			switch (a_surface) {
			case Surface::kWood:
				return std::array{ Sound::kHitWoodWalk, Sound::kHitWoodRun, Sound::kHitWoodSprint }[tier];
			case Surface::kMetal:
				return tier == 2 ? Sound::kHitMetalHeavy : Sound::kHitMetalLight;
			default:
				return std::array{ Sound::kHitConcreteWalk, Sound::kHitConcreteRun, Sound::kHitConcreteSprint }[tier];
			}
		}
	}

	std::optional<Ground> GroundBelow(RE::Actor& a_actor, const RE::NiPoint3& a_position)
	{
		auto from = a_position;
		from.z += 50.0F;
		auto to = a_position;
		to.z -= 40.0F;
		const auto hit = Cast(*a_actor.GetParentCell(), from, to);
		if (hit.distance <= 0.0F) {
			return std::nullopt;  // nothing below
		}
		if (Settings::values.debug) {
			REX::INFO("Standing on {}", *hit.material ? hit.material : "unnamed ground");
		}
		if (Contains(hit.material, { "water" })) {
			return std::nullopt;
		}
		if (Contains(hit.material, { "gravel", "rubble" })) {
			return Ground::kGravel;
		}
		// Terrain without a material name is soil.
		if (!*hit.material || Contains(hit.material, { "dirt", "grass", "mud", "sand", "snow", "soil" })) {
			return Ground::kDirt;
		}
		if (hit.surface == Surface::kWood) {
			return Ground::kWood;
		}
		return hit.surface == Surface::kMetal ? Ground::kMetal : Ground::kConcrete;
	}

	void Update(RE::Actor& a_actor, Actors::State& a_state)
	{
		Creak(a_actor, a_state);

		// A bump is coming to a halt from speed with something solid right ahead.
		if (a_state.slowTime <= 0.0F) {
			a_state.missLogged = false;
		}
		if (a_state.hitCooldown > 0.0F || a_state.inAir || !Settings::values.impactOn || a_state.peakSpeed < kMinimumSpeed ||
			a_state.slowTime < Actors::State::kStopTime) {
			return;
		}
		const auto speed = a_state.peakSpeed;

		// Tree trunks come from the mesh list, for everyone; walls from rays, for the player on 1.10.163.
		const auto trunk = Foliage::TrunkAhead(a_state);
		Hit        hit;
		if (trunk) {
			hit = { Surface::kWood, "tree trunk", 0.0F };
		} else if (Actors::IsPlayer(a_actor)) {
			hit = WallAhead(*a_actor.GetParentCell(), a_state);
		} else {
			return;
		}
		if (hit.surface == Surface::kNone) {
			if (Settings::values.debug && !a_state.missLogged) {
				a_state.missLogged = true;
				REX::INFO("Stopped from {:.0f} units/s, no wall found ahead", speed);
			}
			return;
		}
		if (Settings::values.debug) {
			REX::INFO("Bump at {:.0f} units/s into {}, {:.0f} units away", speed, hit.material, hit.distance);
		}
		Sounds::Play(SoundFor(hit.surface, speed), a_actor,
			Actors::Scale(a_actor, std::clamp(speed / 450.0F, 0.5F, 1.0F) * Settings::values.impact));
		if (trunk && trunk->leaves) {
			Foliage::ShakeLeaves(a_state, trunk->base, trunk->height, std::clamp(speed / 300.0F, 0.6F, 1.0F));
		}
		a_state.hitCooldown = 0.8F;
		a_state.peakSpeed = 0.0F;
	}
}
