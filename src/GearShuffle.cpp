#include "GearShuffle.h"

#include "Impact.h"
#include "Settings.h"
#include "Sounds.h"

namespace GearShuffle
{
	namespace
	{
		using Sounds::Sound;
		using Settings::Motion;

		constexpr RE::TESFormID kActorTypeNPC = 0x13794;

		constexpr float kTurnAngle = 1.1F;        // radians turned before a rustle
		constexpr float kTurnSilentRate = 1.0F;   // radians per second; this slow or slower is silent
		constexpr float kTurnFullRate = 5.0F;     // full volume from here
		constexpr float kTurnGap = 0.8F;          // seconds
		constexpr float kRunSpeed = 200.0F;       // units per second
		constexpr float kSprintSpeed = 450.0F;
		constexpr float kSlideSpeed = 150.0F;     // going into a stop: more than leaning reaches
		constexpr float kSlideTime = 0.4F;        // seconds of movement before it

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

		Motion Gait(float a_speed)
		{
			return a_speed < kRunSpeed ? Motion::kWalk : a_speed < kSprintSpeed ? Motion::kRun : Motion::kSprint;
		}

		void Cloth(RE::Actor& a_actor, Actors::State& a_state, Motion a_motion, Sound a_sound, float a_volume)
		{
			if (!Settings::values.clothOn) {
				return;
			}
			Sounds::Play(a_sound, a_actor,
				Actors::Scale(a_actor, a_volume * Settings::values.cloth[a_motion] * Random(0.85F, 1.0F)),
				Random(0.92F, 1.08F), a_motion == Motion::kTurn ? &a_state.turnCloth : &a_state.clothSound);
		}

		// Heavier gear is louder and a little lower.
		float Heaviness(const Actors::State& a_state) { return std::min(a_state.metal / 40.0F, 1.0F); }

		void Gear(RE::Actor& a_actor, Actors::State& a_state, Motion a_motion, float a_volume, Sound a_sound = Sound::kGearMetal)
		{
			if (a_state.metal <= 0.0F || !Settings::values.gearOn) {
				return;
			}
			const auto heaviness = Heaviness(a_state);
			Sounds::Play(a_sound, a_actor,
				Actors::Scale(a_actor, a_volume * Settings::values.gear[a_motion] * (0.6F + 0.4F * heaviness)),
				Random(0.92F, 1.08F) - 0.06F * heaviness,
				a_motion == Motion::kTurn ? &a_state.turnGear : &a_state.gearSound);
		}

		// Uneducated Shooter leans the first-person body by rotating a node it inserts.
		bool Leaning(const RE::Actor& a_actor)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			if (!Actors::IsPlayer(a_actor) || !player->firstPerson3D) {
				return false;
			}
			const auto node = player->firstPerson3D->GetObjectByName("COMInserted1st");
			if (!node) {
				return false;
			}
			const auto& rotation = node->local.rotate;
			return std::abs(rotation.entry[0].y) + std::abs(rotation.entry[0].z) + std::abs(rotation.entry[1].z) >
			       0.02F;
		}

		float Length(float a_x, float a_y) { return std::hypot(a_x, a_y); }

		// Whether two directions are at least a_angle degrees apart.
		bool Apart(float a_x, float a_y, float a_otherX, float a_otherY, float a_angle)
		{
			const auto lengths = Length(a_x, a_y) * Length(a_otherX, a_otherY);
			return lengths > 0.0F &&
			       (a_x * a_otherX + a_y * a_otherY) / lengths <= std::cos(a_angle * std::numbers::pi_v<float> / 180.0F);
		}

		// The feet slide on stopping from a run or turning sharply, not on a lean. The player's keys show
		// it first: the body is slower to follow.
		void Slide(RE::Actor& a_actor, Actors::State& a_state)
		{
			const auto delta = a_state.frameTime;
			const auto before = Length(a_state.momentum.x, a_state.momentum.y);
			const auto speed = Length(a_state.velocity.x, a_state.velocity.y);
			const auto angle = Settings::values.slideAngle;

			bool stop = false;
			bool turn = speed > 60.0F &&
			            Apart(a_state.velocity.x, a_state.velocity.y, a_state.momentum.x, a_state.momentum.y, angle);
			RE::NiPoint2 input;
			const auto   controls = RE::PlayerControls::GetSingleton();
			if (Actors::IsPlayer(a_actor) && controls) {
				input = controls->data.moveInputVec;
				const bool held = Length(input.x, input.y) > 0.3F;
				a_state.releaseTime = held ? 0.0F : a_state.releaseTime + delta;
				// A moment's grace: changing keys passes through none.
				stop = !held && a_state.releaseTime >= 0.05F && a_state.releaseTime < 0.2F;
				turn |= held && Apart(input.x, input.y, a_state.inputMomentum.x, a_state.inputMomentum.y, angle);
			} else {
				stop = speed < before * 0.45F;
			}

			const auto follow = std::min(delta * 6.0F, 1.0F);
			a_state.momentum.x += (a_state.velocity.x - a_state.momentum.x) * follow;
			a_state.momentum.y += (a_state.velocity.y - a_state.momentum.y) * follow;
			a_state.inputMomentum.x += (input.x - a_state.inputMomentum.x) * follow;
			a_state.inputMomentum.y += (input.y - a_state.inputMomentum.y) * follow;

			// Held a moment: letting go of the keys ends the sprint before the slide is judged.
			const bool sprinting = static_cast<const RE::IMovementState&>(a_actor).DoGetSprinting();
			a_state.sprintAge = sprinting ? 0.0F : a_state.sprintAge + delta;

			a_state.slideCooldown -= delta;
			if (!(stop || turn) || !Settings::values.slideOn || a_state.inAir || before < kSlideSpeed ||
				a_state.moveTime < kSlideTime || a_state.slideCooldown > 0.0F || a_state.sinceLean < 0.5F ||
				a_state.hitCooldown > 0.0F) {
				return;
			}
			// No squeak over clutter, nor from power armor's metal soles.
			const bool squeak = !a_state.clutter && !RE::PowerArmor::ActorInPowerArmor(a_actor);
			const auto ground = Impact::GroundBelow(a_actor, a_state.position, squeak);
			if (!ground) {
				return;
			}
			a_state.slideCooldown = 0.8F;
			const bool sprinted = a_state.sprintAge < 0.35F;
			const auto first = sprinted ? Sound::kSprintSlideConcrete : Sound::kSlideConcrete;
			if (Settings::values.debug) {
				REX::INFO("{} slide at {:.0f} units/s", sprinted ? "Sprint" : "Run", before);
			}
			Sounds::Play(static_cast<Sound>(std::to_underlying(first) + std::to_underlying(*ground)), a_actor,
				Actors::Scale(a_actor, std::clamp(before / 450.0F, 0.4F, 1.0F) * Settings::values.slide),
				Random(0.92F, 1.08F));
		}

		// While moving, a continuous cloth rustle that swells a little with each step, counted by
		// distance, and a rattle on each step for metal gear.
		void Movement(RE::Actor& a_actor, Actors::State& a_state, float a_quiet)
		{
			const bool  moving = a_state.speed > 25.0F && !a_state.inAir;
			const auto  gait = Gait(a_state.speed);
			const float stride = gait == Motion::kWalk ? 80.0F : gait == Motion::kRun ? 135.0F : 170.0F;
			const auto  volume = std::clamp(a_state.speed / 500.0F, 0.2F, 0.85F) * a_quiet;
			float       swell = 1.0F;
			if (moving) {
				if (!a_state.moving) {
					a_state.stride = 0.0F;
					a_state.moveTime = 0.0F;
					a_state.topSpeed = 0.0F;
				}
				a_state.moveTime += a_state.frameTime;
				a_state.topSpeed = std::max(a_state.speed, a_state.topSpeed - 600.0F * a_state.frameTime);
				a_state.stride += a_state.moved;
				const auto next = stride * a_state.strideScale;
				if (a_state.stride >= next) {
					a_state.stride = std::fmod(a_state.stride, next);
					// Slightly uneven: an exact beat stands out at once.
					a_state.strideScale = Random(0.9F, 1.1F);
					Gear(a_actor, a_state, gait, volume * Random(0.6F, 0.9F), Sound::kGearMove);
					// Crouched steps are slow and apart: single rustles, no loop.
					if (a_state.sneaking) {
						Cloth(a_actor, a_state, gait, Random(0.0F, 1.0F) < 0.5F ? Sound::kClothUp : Sound::kClothDown,
							0.45F * a_quiet * Random(0.8F, 1.1F));
					}
				}
				swell = 0.75F + 0.25F * std::sin(std::numbers::pi_v<float> * std::min(a_state.stride / next, 1.0F));
			} else if (a_state.moving && !a_state.inAir) {
				Cloth(a_actor, a_state, Motion::kStop, Sound::kClothDown, 0.45F * a_quiet);
				Gear(a_actor, a_state, Motion::kStop, 0.5F * a_quiet);
			}
			a_state.moving = moving;

			const auto cloth = moving && !a_state.sneaking && Settings::values.clothOn ?
			                       volume * Settings::values.cloth[gait] :
			                       0.0F;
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
		a_state.sinceLean = Leaning(a_actor) ? 0.0F : a_state.sinceLean + delta;

		const float quiet = a_state.sneaking ? 0.55F : 1.0F;

		// Turning, on the move or not.
		// Smoothed, so that one jerky mouse frame doesn't count as a fast turn.
		a_state.turnRate += (std::abs(a_turn) / delta - a_state.turnRate) * std::min(delta * 10.0F, 1.0F);
		const auto rate = a_state.turnRate;
		a_state.turnCooldown -= delta;
		if (rate > kTurnSilentRate) {
			a_state.turned += std::abs(a_turn);
		} else {
			a_state.turned = 0.0F;
		}
		if (a_state.turned > kTurnAngle && a_state.turnCooldown <= 0.0F) {
			a_state.turned = 0.0F;
			a_state.turnCooldown = kTurnGap;
			// Squared, so that slow turns are close to silent.
			const auto effort = std::clamp((rate - kTurnSilentRate) / (kTurnFullRate - kTurnSilentRate), 0.0F, 1.0F);
			const auto volume = effort * effort * quiet;
			a_state.clothUp = !a_state.clothUp;
			Cloth(a_actor, a_state, Motion::kTurn, a_state.clothUp ? Sound::kClothUp : Sound::kClothDown, volume);
			Gear(a_actor, a_state, Motion::kTurn, volume * 0.6F);
		}

		// Stance.
		if (a_state.sneaking != a_state.wasSneaking) {
			Cloth(a_actor, a_state, Motion::kCrouch, a_state.sneaking ? Sound::kClothDown : Sound::kClothUp, 0.9F);
			Gear(a_actor, a_state, Motion::kCrouch, 0.7F);
		}

		Movement(a_actor, a_state, quiet);
		Slide(a_actor, a_state);

		// Jumping and landing.
		if (a_state.inAir) {
			a_state.airTime += delta;
			if (!a_state.wasInAir) {
				Cloth(a_actor, a_state, Motion::kJump, Sound::kClothUp, 0.8F);
				Gear(a_actor, a_state, Motion::kJump, 0.8F);
			}
			return;
		}
		if (a_state.wasInAir) {
			// Steps off kerbs and stairs leave the ground for a few frames only.
			if (a_state.airTime > 0.2F) {
				Cloth(a_actor, a_state, Motion::kLand, Sound::kClothDown, 1.0F);
				Gear(a_actor, a_state, Motion::kLand, 1.0F);
			}
			a_state.airTime = 0.0F;
		}
	}
}
