#include "Actors.h"

#include "Foliage.h"
#include "GearShuffle.h"
#include "Impact.h"
#include "Settings.h"

namespace Actors
{
	float NpcVolume() { return Settings::values.npc; }

	float SlowFactor(RE::Actor& a_actor, const State& a_state)
	{
		// MAIM Speed sets the player's SpeedMult: 50 at its step 5, its fastest walk; 60 is a jog.
		constexpr float kWalk = 55.0F;
		const auto      values = RE::ActorValue::GetSingleton();
		if (!IsPlayer(a_actor) || !values || !values->speedMult || a_actor.GetActorValue(*values->speedMult) > kWalk) {
			return 1.0F;
		}
		return a_state.sneaking ? 0.0F : Settings::values.slowVolume;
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

			GearShuffle::Update(a_actor, state, turn);
			Foliage::Update(a_actor, state);
			Impact::Update(a_actor, state);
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
