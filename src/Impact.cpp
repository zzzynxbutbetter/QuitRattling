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
			static REL::Relocation<func_t> func{ REL::ID(1349330) };  // 1.10.163 only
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

		// Casts from a_from to a_to against what a character controller collides with.
		Hit Cast(RE::TESObjectCELL& a_cell, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			// One pick object, reset per cast, as in GunsAreHeavy's RaycastUtils.
			static RE::bhkPickData pick;
			static const auto      filterRoot = REL::Relocation<std::uintptr_t*>{ REL::ID(0x729f7) };  // 1.10.163 only
			const auto             base = *filterRoot;
			if (!base) {
				return {};
			}
			constexpr std::uint32_t kCharController = 30;
			// Layers that must not count as walls, by bit; see GunsAreHeavy's RaycastUtils.
			constexpr std::uint64_t kIgnored = (1ULL << 3) | (1ULL << 7) | (1ULL << 12) | (1ULL << 16) | (1ULL << 22) |
			                                   (1ULL << 24) | (1ULL << 26) | (1ULL << 28) | (1ULL << 30) | (1ULL << 33) |
			                                   (1ULL << 38) | (1ULL << 45) | (1ULL << 52) | (1ULL << 54) | (1ULL << 56);

			pick.Reset();
			pick.SetStartEnd(a_from, a_to);
			*reinterpret_cast<std::uint32_t*>(reinterpret_cast<std::byte*>(&pick) + 0x0C) = kCharController << 16;
			pick.customCollideLayers = *reinterpret_cast<const std::uint64_t*>(base + 0x1A0 + kCharController * 8) & ~kIgnored;
			const auto object = a_cell.Pick(pick);
			if (!pick.HasHit() || pick.GetHitFraction() >= 1.0F) {
				return {};
			}
			// A trunk makes its own sound in Foliage.
			if (object) {
				if (const auto refr = RE::TESObjectREFR::FindReferenceFor3D(object); refr && Foliage::HasTrunk(*refr)) {
					return {};
				}
			}
			auto hit = Classify(MaterialAt(pick));
			hit.distance = pick.GetHitFraction() * a_from.GetDistance(a_to);
			return hit;
		}

		constexpr float kMinimumSpeed = 60.0F;  // going into the bump
		constexpr float kReach = 40.0F;         // from the actor's centre
		constexpr float kSide = 0.6F;           // radians
	}

	void Update(RE::Actor& a_actor, Actors::State& a_state)
	{
		// A bump is coming to a halt from speed with something solid right ahead.
		if (a_state.slowTime <= 0.0F) {
			a_state.missLogged = false;
		}
		if (!REX::FModule::IsRuntimeOG() || a_state.hitCooldown > 0.0F || a_state.inAir || !Settings::values.impactOn ||
			a_state.peakSpeed < kMinimumSpeed || a_state.slowTime < Actors::State::kStopTime) {
			return;
		}
		const auto cell = a_actor.GetParentCell();
		const auto speed = a_state.peakSpeed;

		// Straight ahead, then to each side for corners and angled walls. At kSide a ray stays within
		// the actor's own width, so a wall walked alongside isn't reached.
		Hit         hit;
		const auto& ahead = a_state.direction;
		for (const float angle : { 0.0F, kSide, -kSide }) {
			const auto c = std::cos(angle), s = std::sin(angle);
			for (const float height : { 90.0F, 50.0F }) {
				auto from = a_state.position;
				from.z += height;
				auto to = from;
				to.x += (ahead.x * c - ahead.y * s) * kReach;
				to.y += (ahead.x * s + ahead.y * c) * kReach;
				hit = Cast(*cell, from, to);
				if (hit.surface != Surface::kNone) {
					break;
				}
			}
			if (hit.surface != Surface::kNone) {
				break;
			}
		}

		if (hit.surface == Surface::kNone) {
			if (Settings::values.debug && !a_state.missLogged) {
				a_state.missLogged = true;
				REX::INFO("Stopped from {:.0f} units/s, no wall found ahead", speed);
			}
			return;
		}

		const int  tier = speed < 200.0F ? 0 : speed < 450.0F ? 1 : 2;
		Sound      sound{};
		switch (hit.surface) {
		case Surface::kWood:
			sound = std::array{ Sound::kHitWoodWalk, Sound::kHitWoodRun, Sound::kHitWoodSprint }[tier];
			break;
		case Surface::kMetal:
			sound = tier == 2 ? Sound::kHitMetalHeavy : Sound::kHitMetalLight;
			break;
		default:
			sound = std::array{ Sound::kHitConcreteWalk, Sound::kHitConcreteRun, Sound::kHitConcreteSprint }[tier];
			break;
		}
		if (Settings::values.debug) {
			REX::INFO("Bump at {:.0f} units/s into {}, {:.0f} units away", speed, hit.material, hit.distance);
		}
		Sounds::Play(sound, a_actor, std::clamp(speed / 450.0F, 0.5F, 1.0F) * Settings::values.impact);
		a_state.hitCooldown = 0.8F;
		a_state.peakSpeed = 0.0F;
	}
}
