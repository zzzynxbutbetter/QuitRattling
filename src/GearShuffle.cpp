#include "GearShuffle.h"

#include "Settings.h"
#include "Sounds.h"

namespace GearShuffle
{
	namespace
	{
		using Sounds::Sound;

		constexpr RE::TESFormID kActorTypeNPC = 0x13794;

		constexpr float kTurnAngle = 1.1F;         // radians turned before a rustle
		constexpr float kTurnSilentRate = 1.0F;    // radians per second; this slow or slower is silent
		constexpr float kTurnFullRate = 5.0F;      // full volume from here
		constexpr float kTurnGap = 0.8F;           // seconds
		constexpr float kTurnAfterStep = 0.4F;     // no turn rustle this soon after a step's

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

		// Armor keywords (ma_armor_Metal...) and the item name say what it is made of.
		void RefreshGear(RE::Actor& a_actor, Actors::State& a_state)
		{
			a_state.metal = 0.0F;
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
				}
			}
		}

		void Cloth(RE::Actor& a_actor, Actors::State& a_state, Sound a_sound, float a_volume, float a_pitch = 1.0F)
		{
			if (!Settings::values.clothOn) {
				return;
			}
			Sounds::Play(a_sound, a_actor,
				Actors::Scale(a_actor, a_volume * Settings::values.cloth * Random(0.85F, 1.0F)), a_pitch * Random(0.92F, 1.08F), &a_state.clothSound);
		}

		// Heavier gear is louder and a little lower.
		void Gear(RE::Actor& a_actor, Actors::State& a_state, float a_volume, Sound a_sound = Sound::kGearMetal)
		{
			const auto play = [&](Sound a_sound, float a_weight) {
				if (a_weight > 0.0F && Settings::values.gearOn) {
					const auto heaviness = std::min(a_weight / 40.0F, 1.0F);
					Sounds::Play(a_sound, a_actor,
						Actors::Scale(a_actor, a_volume * Settings::values.gear * (0.6F + 0.4F * heaviness)),
						Random(0.92F, 1.08F) - 0.06F * heaviness, &a_state.gearSound);
				}
			};
			play(a_sound, a_state.metal);
		}

		// While moving, a continuous cloth rustle that swells a little with each step, counted by
		// distance, and a rattle on each step for metal gear.
		void Movement(RE::Actor& a_actor, Actors::State& a_state, float a_quiet)
		{
			const bool  moving = a_state.speed > 25.0F && !a_state.inAir;
			const float stride = a_state.speed < 200.0F ? 80.0F : a_state.speed < 450.0F ? 135.0F : 170.0F;
			float       swell = 1.0F;
			if (moving) {
				if (!a_state.moving) {
					a_state.stride = 0.0F;
				}
				a_state.stride += a_state.moved;
				const auto next = stride * a_state.strideScale;
				if (a_state.stride >= next) {
					a_state.stride = std::fmod(a_state.stride, next);
					// Slightly uneven: an exact beat stands out at once.
					a_state.strideScale = Random(0.9F, 1.1F);
					// Crouched steps are slow and apart: single rustles, no loop.
					if (a_state.sneaking && Settings::values.moveOn) {
						Cloth(a_actor, a_state, Random(0.0F, 1.0F) < 0.5F ? Sound::kClothUp : Sound::kClothDown,
							0.45F * a_quiet * Random(0.8F, 1.1F));
					}
					if (Settings::values.moveOn) {
						Gear(a_actor, a_state, std::clamp(a_state.speed / 500.0F, 0.2F, 0.85F) * a_quiet * Random(0.6F, 0.9F),
						Sound::kGearMove);
					}
				}
				swell = 0.75F + 0.25F * std::sin(std::numbers::pi_v<float> * std::min(a_state.stride / next, 1.0F));
				a_state.turnCooldown = std::max(a_state.turnCooldown, kTurnAfterStep);
			} else if (a_state.moving && !a_state.inAir && Settings::values.stopOn) {
				Cloth(a_actor, a_state, Sound::kClothDown, 0.45F * a_quiet);
				Gear(a_actor, a_state, 0.5F * a_quiet);
			}
			a_state.moving = moving;

			const auto volume = moving && Settings::values.moveOn ? std::clamp(a_state.speed / 500.0F, 0.2F, 0.85F) * a_quiet : 0.0F;
			const auto cloth = Settings::values.clothOn && !a_state.sneaking ? volume * Settings::values.cloth : 0.0F;
			a_state.clothLoop.Update(Sound::kClothMove, a_actor, Actors::Scale(a_actor, cloth), a_state.frameTime, 6.0F, 3.0F,
				swell);
		}
	}

	void Update(RE::Actor& a_actor, Actors::State& a_state, float a_turn)
	{
		const auto race = a_actor.GetRace();
		if (!race || !race->HasKeywordID(kActorTypeNPC) || RE::PowerArmor::ActorInPowerArmor(a_actor)) {
			a_state.clothLoop.Stop();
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
		// Smoothed, so that one jerky mouse frame doesn't count as a fast turn.
		a_state.turnRate += (std::abs(a_turn) / delta - a_state.turnRate) * std::min(delta * 10.0F, 1.0F);
		const auto rate = a_state.turnRate;
		a_state.turnCooldown -= delta;
		if (rate > kTurnSilentRate) {
			a_state.turned += std::abs(a_turn);
		} else {
			a_state.turned = 0.0F;
		}
		if (a_state.turned > kTurnAngle && a_state.turnCooldown <= 0.0F && Settings::values.turnOn) {
			a_state.turned = 0.0F;
			a_state.turnCooldown = kTurnGap;
			// Squared, so that slow turns are close to silent.
			const auto effort = std::clamp((rate - kTurnSilentRate) / (kTurnFullRate - kTurnSilentRate), 0.0F, 1.0F);
			const auto volume = effort * effort * quiet;
			a_state.clothUp = !a_state.clothUp;
			Cloth(a_actor, a_state, a_state.clothUp ? Sound::kClothUp : Sound::kClothDown, volume);
			Gear(a_actor, a_state, volume * 0.6F);
		}

		// Stance.
		if (a_state.sneaking != a_state.wasSneaking && Settings::values.crouchOn) {
			Cloth(a_actor, a_state, a_state.sneaking ? Sound::kClothDown : Sound::kClothUp, 0.9F);
			Gear(a_actor, a_state, 0.7F);
		}

		Movement(a_actor, a_state, quiet);

		// Jumping and landing.
		if (a_state.inAir) {
			a_state.airTime += delta;
			if (!a_state.wasInAir && Settings::values.jumpOn) {
				Cloth(a_actor, a_state, Sound::kClothUp, 0.8F);
				Gear(a_actor, a_state, 0.8F);
			}
			return;
		}
		if (a_state.wasInAir) {
			// Steps off kerbs and stairs leave the ground for a few frames only.
			if (a_state.airTime > 0.2F && Settings::values.landOn) {
				Cloth(a_actor, a_state, Sound::kClothDown, 1.0F);
				Gear(a_actor, a_state, 1.0F);
			}
			a_state.airTime = 0.0F;
		}


	}
}
