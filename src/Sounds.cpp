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
			"ClothMove", "GearMove" };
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

	bool Start(Sound a_sound, const RE::Actor& a_actor, float a_volume, RE::BSSoundHandle& a_handle)
	{
		if (!Make(a_sound, a_actor, a_volume, a_handle)) {
			return false;
		}
		const bool played = a_handle.FadeInPlay(kSwapFade);
		if (Settings::values.debug) {
			REX::INFO("{} {:08X} loop starts{}", kNames[std::to_underlying(a_sound)], a_actor.GetFormID(),
				played ? "" : " (failed)");
		}
		return played;
	}

	void Stop(RE::BSSoundHandle& a_handle, std::uint16_t a_fade)
	{
		a_handle.FadeOutAndRelease(a_fade);
		a_handle = {};
	}
}
