#include "GearShuffle.h"

#include "Settings.h"
#include "Sounds.h"

namespace GearShuffle
{
	namespace
	{
		using Sounds::Sound;

		constexpr RE::TESFormID kActorTypeNPC = 0x13794;

		constexpr float kTurnAngle = 0.6F;      // radians turned before a rustle
		constexpr float kTurnMinimumRate = 0.7F;  // radians per second; slower turning is silent
		constexpr float kTurnGap = 0.35F;       // seconds

		float Random(float a_low, float a_high)
		{
			static std::minstd_rand engine{ std::random_device{}() };
			return std::uniform_real_distribution<float>(a_low, a_high)(engine);
		}

		bool Contains(std::string_view a_text, std::string_view a_word)
		{
			return !std::ranges::search(a_text, a_word, [](char a, char b) {
				return std::tolower(static_cast<unsigned char>(a)) == b;
			}).empty();
		}

		// Armor keywords (ma_armor_Leather...) and the item name say what it is made of.
		void RefreshGear(RE::Actor& a_actor, Actors::State& a_state)
		{
			a_state.leather = a_state.metal = 0.0F;
			const auto& biped = a_actor.GetBiped();
			if (!biped) {
				return;
			}
			std::vector<const RE::TESForm*> seen;
			for (const auto& object : biped->object) {
				const auto form = object.parent.object;
				if (!form || !form->Is(RE::ENUM_FORM_ID::kARMO) || std::ranges::contains(seen, form)) {
					continue;
				}
				seen.push_back(form);
				const auto armor = static_cast<RE::TESObjectARMO*>(form);

				std::string text{ armor->GetFullName() };
				armor->ForEachKeyword([&](RE::BGSKeyword* a_keyword) {
					text += ' ';
					text += a_keyword->formEditorID.c_str();
					return RE::BSContainer::ForEachResult::kContinue;
				});
				const float weight = 1.0F + armor->armorData.weight;
				if (Contains(text, "metal") || Contains(text, "combat") || Contains(text, "synth") ||
					Contains(text, "marine") || Contains(text, "robot")) {
					a_state.metal += weight;
				} else if (Contains(text, "leather") || Contains(text, "raider")) {
					a_state.leather += weight;
				}
			}
		}

		void Cloth(RE::Actor& a_actor, const Actors::State& a_state, Sound a_sound, float a_volume)
		{
			Sounds::Play(a_sound, a_state.position, a_actor.Get3D(false),
				Actors::Scale(a_actor, a_volume * Settings::values.cloth * Random(0.85F, 1.0F)), Random(0.95F, 1.05F));
		}

		// Heavier gear is louder and a little lower.
		void Gear(RE::Actor& a_actor, const Actors::State& a_state, float a_volume)
		{
			const auto play = [&](Sound a_sound, float a_weight) {
				if (a_weight > 0.0F) {
					const auto heaviness = std::min(a_weight / 40.0F, 1.0F);
					Sounds::Play(a_sound, a_state.position, a_actor.Get3D(false),
						Actors::Scale(a_actor, a_volume * Settings::values.gear * (0.4F + 0.6F * heaviness)),
						Random(0.96F, 1.04F) - 0.06F * heaviness);
				}
			};
			play(Sound::kGearLeather, a_state.leather);
			play(Sound::kGearMetal, a_state.metal);
		}
	}

	void Update(RE::Actor& a_actor, Actors::State& a_state, float a_turn)
	{
		const auto race = a_actor.GetRace();
		if (!race || !race->HasKeywordID(kActorTypeNPC) || RE::PowerArmor::ActorInPowerArmor(a_actor)) {
			return;
		}
		const auto delta = a_state.frameTime;

		a_state.gearRefresh -= delta;
		if (a_state.gearRefresh <= 0.0F) {
			a_state.gearRefresh = 1.0F;
			RefreshGear(a_actor, a_state);
		}

		const float quiet = a_state.sneaking ? 0.55F : 1.0F;

		// Turning.
		const auto rate = std::abs(a_turn) / delta;
		a_state.turnCooldown -= delta;
		if (rate > kTurnMinimumRate) {
			a_state.turned += std::abs(a_turn);
		} else {
			a_state.turned = std::max(a_state.turned - delta, 0.0F);
		}
		if (a_state.turned > kTurnAngle && a_state.turnCooldown <= 0.0F) {
			a_state.turned = 0.0F;
			a_state.turnCooldown = kTurnGap;
			const auto volume = std::clamp(rate / 5.0F, 0.3F, 1.0F) * quiet;
			a_state.clothUp = !a_state.clothUp;
			Cloth(a_actor, a_state, a_state.clothUp ? Sound::kClothUp : Sound::kClothDown, volume);
			Gear(a_actor, a_state, volume * 0.6F);
		}

		// Stance.
		if (a_state.sneaking != a_state.wasSneaking) {
			Cloth(a_actor, a_state, a_state.sneaking ? Sound::kClothDown : Sound::kClothUp, 0.9F);
			Gear(a_actor, a_state, 0.7F);
		}

		// Jumping and landing.
		if (a_state.inAir) {
			a_state.airTime += delta;
			if (!a_state.wasInAir) {
				Cloth(a_actor, a_state, Sound::kClothUp, 0.8F);
				Gear(a_actor, a_state, 0.8F);
			}
			return;
		}
		if (a_state.wasInAir) {
			// Steps off kerbs and stairs leave the ground for a few frames only.
			if (a_state.airTime > 0.2F) {
				Cloth(a_actor, a_state, Sound::kClothDown, 1.0F);
				Gear(a_actor, a_state, 1.0F);
			}
			a_state.airTime = 0.0F;
		}

		// Traversal: one rustle per step, half a stride off so it sits between footsteps.
		const bool moving = a_state.speed > 25.0F;
		if (moving) {
			const float stride = a_state.speed < 200.0F ? 80.0F : a_state.speed < 450.0F ? 140.0F : 180.0F;
			if (!a_state.moving) {
				a_state.stride = stride * 0.5F;
			}
			a_state.stride += a_state.moved;
			if (a_state.stride >= stride) {
				a_state.stride = std::fmod(a_state.stride, stride);
				const auto volume = std::clamp(a_state.speed / 500.0F, 0.2F, 0.85F) * quiet;
				a_state.clothUp = !a_state.clothUp;
				Cloth(a_actor, a_state, a_state.clothUp ? Sound::kClothUp : Sound::kClothDown, volume);
				Gear(a_actor, a_state, volume);
			}
		} else if (a_state.moving) {
			Cloth(a_actor, a_state, Sound::kClothDown, 0.45F * quiet);
			Gear(a_actor, a_state, 0.5F * quiet);
		}
		a_state.moving = moving;
	}
}
