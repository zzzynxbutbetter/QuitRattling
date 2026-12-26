#include "Actors.h"

#include "Foliage.h"
#include "Footsteps.h"
#include "GearShuffle.h"
#include "Impact.h"
#include "Settings.h"
#include "Wet.h"

namespace Actors
{
	float NpcVolume() { return Settings::values.npc; }

	namespace
	{
		struct Gait
		{
			float walk;
			float run;
		};
		// Forward speeds at SpeedMult 100. Vanilla's until LoadSpeeds reads the load order's.
		Gait standSpeeds{ 93.0F, 373.0F };
		Gait sneakSpeeds{ 90.0F, 205.0F };

		void LoadGait(RE::TESFormID a_form, Gait& a_gait)
		{
			const auto type = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSMovementType>(a_form, "Fallout4.esm");
			if (!type) {
				return;
			}
			const auto& forward = type->movementTypeData.defaultData.speeds[std::to_underlying(RE::Movement::SPEED_DIRECTION::kForward)];
			const Gait read{ forward[1], forward[2] };
			if (read.walk > 20.0F && read.run > read.walk && read.run < 1000.0F) {
				a_gait = read;
			}
		}
	}

	void LoadSpeeds()
	{
		LoadGait(0xA02B9, standSpeeds);  // Player_Default_MT
		LoadGait(0x18A58, sneakSpeeds);  // NPC_Sneaking
		REX::INFO("Walk and run speeds: {:.0f} and {:.0f}, crouched {:.0f} and {:.0f}", standSpeeds.walk, standSpeeds.run,
			sneakSpeeds.walk, sneakSpeeds.run);
	}

	float PaceFactor(RE::Actor& a_actor, const State& a_state)
	{
		const auto values = RE::ActorValue::GetSingleton();
		if (!IsPlayer(a_actor) || !values || !values->speedMult) {
			return 1.0F;
		}
		// MAIM Speed sets SpeedMult: 20 at its step 1, 50 at step 5, 100 at step 9.
		const auto setting = std::max(a_actor.GetActorValue(*values->speedMult) / 100.0F, 0.01F);
		const auto [walk, full] = a_state.sneaking ? sneakSpeeds : standSpeeds;
		// The speed this would be at SpeedMult 100 tells walking (Caps Lock, aiming) from running.
		const auto natural = a_state.speed / setting;
		// 1 is a full run at step 9. A walk counts as half that, the same as running at step 5.
		const auto pace = natural < (walk + full) / 2.0F ? 0.5F * setting * std::min(natural / walk, 1.2F) :
		                                                   setting * std::min(natural / full, 1.4F);
		if (pace >= 1.0F) {
			// Full boost from a pace of 1.4: MAIM speed 11, or a sprint.
			return std::lerp(1.0F, Settings::values.fastVolume, std::min((pace - 1.0F) / 0.4F, 1.0F));
		}
		if (a_state.sneaking) {
			return std::max(pace - 0.5F, 0.0F) * 2.0F;
		}
		const auto slow = Settings::values.slowVolume;
		if (pace >= 0.5F) {
			return slow + (1.0F - slow) * (pace - 0.5F) * 2.0F;
		}
		return slow * std::max(pace - 0.2F, 0.0F) / 0.3F;
	}

	namespace
	{
		std::unordered_map<std::uint32_t, State> states;

		constexpr float kTeleport = 300.0F;  // further than this in one frame is not movement

		void Track(RE::Actor& a_actor, State& a_state, float a_delta)
		{
			const auto position = a_actor.GetPosition();
			const auto heading = a_actor.GetAngleZ();
			const auto dx = position.x - a_state.position.x;
			const auto dy = position.y - a_state.position.y;
			const auto moved = std::hypot(dx, dy);

			// A new, returning or teleported actor starts over without making noise.
			if (!a_state.valid || moved > kTeleport || a_state.seen > 0.5F) {
				const auto sneaking = a_actor.IsSneaking();
				a_state.StopLoops();
				a_state = State{};
				a_state.position = position;
				a_state.heading = heading;
				a_state.sneaking = a_state.wasSneaking = sneaking;
				a_state.valid = true;
				return;
			}

			a_state.frameTime = a_delta;
			a_state.moved = moved;
			a_state.velocity = { dx / a_delta, dy / a_delta, 0.0F };
			const auto speed = moved / a_delta;
			a_state.speed += (speed - a_state.speed) * std::min(a_delta * 12.0F, 1.0F);
			const bool stopped = speed < std::max(a_state.peakSpeed * 0.3F, 40.0F);
			// Kept from before the stop: sliding along a wall would turn it parallel to the wall.
			if (!stopped) {
				a_state.direction = { dx / moved, dy / moved, 0.0F };
			}
			a_state.slowTime = stopped ? a_state.slowTime + a_delta : 0.0F;
			// Held at first while stopped, or it would have faded before a hit is judged.
			if (!stopped || a_state.slowTime > 0.3F) {
				a_state.peakSpeed = std::max(a_state.speed, a_state.peakSpeed - 900.0F * a_delta);
			}

			const auto controller = a_actor.GetCharController();
			a_state.wasInAir = a_state.inAir;
			if (controller) {
				using Type = RE::hknpCharacterState::hknpCharacterStateType;
				const auto current = controller->context.m_currentState;
				a_state.inAir = current == Type::kInAir || current == Type::kJumping;
			}
			a_state.wasSneaking = a_state.sneaking;
			a_state.sneaking = a_actor.IsSneaking();

			a_state.position = position;
			a_state.seen = 0.0F;
		}

		// A footstep comes from the animation's event, or by distance for an actor that sends none.
		void Step(RE::Actor& a_actor, State& a_state)
		{
			const bool event = Footsteps::Take(a_actor.GetFormID());
			const bool moving = a_state.speed > 25.0F && !a_state.inAir;
			a_state.stepAge += a_state.frameTime;
			a_state.stepDistance += moving ? a_state.moved : 0.0F;
			if (event) {
				a_state.eventlessTime = 0.0F;
			} else if (moving) {
				const auto before = a_state.eventlessTime;
				a_state.eventlessTime += a_state.frameTime;
				if (before <= 1.0F && a_state.eventlessTime > 1.0F && IsPlayer(a_actor) && Settings::values.debug) {
					REX::INFO("No footstep events; counting steps by distance");
				}
			}
			const auto stride = a_state.speed < 200.0F ? 80.0F : a_state.speed < 450.0F ? 135.0F : 170.0F;
			const bool counted = a_state.eventlessTime > 1.0F && a_state.stepDistance >= stride;
			// Both first and third person animations can report one footfall.
			a_state.stepped = (event && a_state.stepAge > 0.12F) || counted;
			if (a_state.stepped) {
				a_state.stepAge = 0.0F;
				a_state.stepDistance = 0.0F;
			}
		}

		void UpdateActor(RE::Actor& a_actor, float a_delta)
		{
			if (!a_actor.Get3D() || a_actor.IsDead(true) || !a_actor.GetParentCell()) {
				return;
			}
			auto&      state = states[a_actor.GetFormID()];
			const bool fresh = !state.valid;
			const auto previousHeading = state.heading;
			Track(a_actor, state, a_delta);
			if (fresh || state.frameTime <= 0.0F) {
				return;
			}
			const auto heading = a_actor.GetAngleZ();
			const auto turn = std::remainder(heading - previousHeading, 2.0F * std::numbers::pi_v<float>);
			state.heading = heading;
			Step(a_actor, state);

			GearShuffle::Update(a_actor, state, turn);
			Foliage::Update(a_actor, state);
			Impact::Update(a_actor, state);
			Wet::Update(a_actor, state);
		}
	}

	void Update(float a_delta)
	{
		// Zero while paused; a long frame is a load screen or hitch.
		if (a_delta <= 0.0F || a_delta > 0.25F) {
			return;
		}
		const auto player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return;
		}
		for (auto& [id, state] : states) {
			state.seen += a_delta;
			// Dead, unloaded or out of range: its loop must not carry on.
			if (state.seen > 0.3F) {
				state.StopLoops();
			}
		}
		std::erase_if(states, [](const auto& a_entry) { return a_entry.second.seen > 10.0F; });

		UpdateActor(*player, a_delta);

		const auto processes = RE::ProcessLists::GetSingleton();
		if (!processes || !Settings::values.npcOn) {
			return;
		}
		const auto origin = player->GetPosition();
		const auto limit = Settings::values.npcDistance * Settings::values.npcDistance;

		std::vector<std::pair<float, RE::NiPointer<RE::Actor>>> nearby;
		for (const auto& handle : processes->highActorHandles) {
			if (auto actor = handle.get(); actor && actor.get() != static_cast<RE::Actor*>(player)) {
				const auto distance = origin.GetSquaredDistance(actor->GetPosition());
				if (distance < limit) {
					nearby.emplace_back(distance, std::move(actor));
				}
			}
		}
		std::ranges::sort(nearby, {}, [](const auto& a_entry) { return a_entry.first; });
		if (nearby.size() > static_cast<std::size_t>(Settings::values.npcCount)) {
			nearby.resize(static_cast<std::size_t>(Settings::values.npcCount));
		}
		for (const auto& [distance, actor] : nearby) {
			UpdateActor(*actor, a_delta);
		}
	}

	void Reset()
	{
		for (auto& [id, state] : states) {
			state.StopLoops();
		}
		states.clear();
	}
}
