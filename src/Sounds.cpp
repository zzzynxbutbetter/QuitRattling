#include "Sounds.h"

#include "Settings.h"

namespace Sounds
{
	namespace
	{
		constexpr auto        kTotal = std::to_underlying(Sound::kTotal);
		constexpr const char* kNames[] = { "ClothUp", "ClothDown", "GearMetal", "RustleLight",
			"RustleHeavy", "LeavesAbove", "StickSnap", "HitConcreteWalk", "HitConcreteRun", "HitConcreteSprint",
			"HitWoodWalk", "HitWoodRun", "HitWoodSprint", "HitMetalLight", "HitMetalHeavy",
			"ClothMove", "GearMove",
			"RustleSneak" };
		static_assert(std::size(kNames) == kTotal);

		std::array<RE::BGSSoundDescriptorForm*, kTotal> playerForms{};
		std::array<RE::BGSSoundDescriptorForm*, kTotal> npcForms{};

		// The flag the engine's own one-shot helpers pass to GetSoundHandle.
		constexpr std::uint32_t kFlags = 0x10;

		// Sets up a handle ready to play.
		bool Make(Sound a_sound, const RE::Actor& a_actor, float a_volume, RE::BSSoundHandle& a_handle)
		{
			const auto index = std::to_underlying(a_sound);
			const auto player = RE::PlayerCharacter::GetSingleton();
			const bool own = &a_actor == static_cast<const RE::Actor*>(player);
			const auto form = own ? playerForms[index] : npcForms[index];
			const auto audio = RE::BSAudioManager::GetSingleton();
			if (!form || !audio || !player) {
				return false;
			}
			const auto position = a_actor.GetPosition();
			audio->GetSoundHandle(a_handle, form, own ? 0.0F : player->GetPosition().GetDistance(position), kFlags);
			if (!a_handle.IsValid()) {
				REX::WARN("No sound handle for {}", kNames[index]);
				return false;
			}
			if (!own) {
				a_handle.SetPosition(position);
				if (const auto node = a_actor.Get3D()) {
					a_handle.SetObjectToFollow(node);
				}
			}
			SetVolume(a_handle, a_volume);
			return true;
		}
	}

	std::size_t Load()
	{
		const auto  data = RE::TESDataHandler::GetSingleton();
		std::size_t found = 0;
		for (std::uint32_t i = 0; i < kTotal; ++i) {
			playerForms[i] = data->LookupForm<RE::BGSSoundDescriptorForm>(0x800 + i, "QuitRattling.esl");
			npcForms[i] = data->LookupForm<RE::BGSSoundDescriptorForm>(0x820 + i, "QuitRattling.esl");
			found += playerForms[i] != nullptr;
		}
		return found;
	}

	void SetVolume(RE::BSSoundHandle& a_handle, float a_volume)
	{
		// Attenuation is in hundredths of a decibel, the unit of the descriptor record.
		const auto volume = std::clamp(a_volume * Settings::values.master, 0.001F, 1.0F);
		a_handle.SetStaticAttenuation(static_cast<std::uint16_t>(-2000.0F * std::log10(volume)));
	}

	void Play(Sound a_sound, const RE::Actor& a_actor, float a_volume, float a_pitch, RE::BSSoundHandle* a_channel)
	{
		RE::BSSoundHandle handle;
		if (a_volume * Settings::values.master <= 0.003F || !Make(a_sound, a_actor, a_volume, handle)) {
			return;
		}
		if (a_pitch != 1.0F) {
			handle.SetFrequency(a_pitch);
		}
		if (a_channel) {
			if (a_channel->IsValid()) {
				a_channel->FadeOutAndRelease(200);
			}
			*a_channel = handle;
		}
		const bool played = handle.Play();
		if (Settings::values.debug) {
			REX::INFO("{} {:08X} volume {:.2f}{}", kNames[std::to_underlying(a_sound)], a_actor.GetFormID(), a_volume,
				played ? "" : " (Play failed)");
		}
	}

	namespace
	{
		constexpr std::uint16_t kFadeIn = 200;  // milliseconds
		// The old variant outlasts the new one's fade, which may start late: no gap or dip between them.
		constexpr std::uint16_t kSwapOut = 350;
		constexpr std::uint16_t kFadeOut = 600;

		bool Start(Sound a_sound, const RE::Actor& a_actor, float a_volume, RE::BSSoundHandle& a_handle)
		{
			if (!Make(a_sound, a_actor, a_volume, a_handle)) {
				return false;
			}
			const bool played = a_handle.FadeInPlay(kFadeIn);
			if (Settings::values.debug) {
				REX::INFO("{} {:08X} loop starts{}", kNames[std::to_underlying(a_sound)], a_actor.GetFormID(),
					played ? "" : " (failed)");
			}
			return played;
		}
	}

	void Loop::Update(Sound a_sound, const RE::Actor& a_actor, float a_target, float a_delta, float a_rise,
		float a_fall, float a_shape)
	{
		level += (a_target - level) * std::min(a_delta * (a_target > level ? a_rise : a_fall), 1.0F);
		if (a_target <= 0.0F && level < 0.03F) {
			Stop();
			return;
		}
		age += a_delta;
		const bool swap = playing && a_target > 0.0F && age >= life;
		if (swap || (!playing && a_target > 0.0F && level > 0.02F)) {
			RE::BSSoundHandle next;
			if (Start(a_sound, a_actor, level * a_shape, next)) {
				if (swap) {
					handle.FadeOutAndRelease(kSwapOut);
				}
				handle = next;
				playing = true;
			}
			static std::minstd_rand engine{ std::random_device{}() };
			age = 0.0F;
			life = std::uniform_real_distribution<float>(0.8F, 1.5F)(engine);
		} else if (playing) {
			SetVolume(handle, level * a_shape);
		}
	}

	void Loop::Stop()
	{
		if (playing) {
			handle.FadeOutAndRelease(kFadeOut);
			handle = {};
			playing = false;
		}
		level = 0.0F;
	}
}
