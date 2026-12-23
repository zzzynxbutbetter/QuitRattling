#include "Sounds.h"

#include "Settings.h"

namespace Sounds
{
	namespace
	{
		constexpr auto        kTotal = std::to_underlying(Sound::kTotal);
		constexpr const char* kNames[] = { "ClothUp", "ClothDown", "GearLeather", "GearMetal", "RustleLight",
			"RustleHeavy", "LeavesAbove", "StickSnap", "HitConcreteWalk", "HitConcreteRun", "HitConcreteSprint",
			"HitWoodWalk", "HitWoodRun", "HitWoodSprint", "HitMetalLight", "HitMetalHeavy" };
		static_assert(std::size(kNames) == kTotal);

		std::array<RE::BGSSoundDescriptorForm*, kTotal> forms{};

		// The flag the engine's own one-shot helpers pass to GetSoundHandle.
		constexpr std::uint32_t kOneShot = 0x10;
	}

	std::size_t Load()
	{
		const auto  data = RE::TESDataHandler::GetSingleton();
		std::size_t found = 0;
		for (std::uint32_t i = 0; i < kTotal; ++i) {
			forms[i] = data->LookupForm<RE::BGSSoundDescriptorForm>(0x800 + i, "QuitRattling.esl");
			found += forms[i] != nullptr;
		}
		return found;
	}

	void Play(Sound a_sound, const RE::NiPoint3& a_position, const RE::NiAVObject* a_follow, float a_volume, float a_pitch)
	{
		const auto index = std::to_underlying(a_sound);
		const auto form = forms[index];
		const auto volume = std::min(a_volume * Settings::values.master, 1.0F);
		const auto audio = RE::BSAudioManager::GetSingleton();
		const auto player = RE::PlayerCharacter::GetSingleton();
		if (!form || volume <= 0.01F || !audio || !player) {
			return;
		}

		RE::BSSoundHandle handle;
		audio->GetSoundHandle(handle, form, player->GetPosition().GetDistance(a_position), kOneShot);
		if (!handle.IsValid()) {
			REX::WARN("No sound handle for {}", kNames[index]);
			return;
		}
		handle.SetPosition(a_position);
		if (a_follow) {
			handle.SetObjectToFollow(a_follow);
		}
		// Attenuation is in hundredths of a decibel, the unit of the descriptor record.
		handle.SetStaticAttenuation(static_cast<std::uint16_t>(-2000.0F * std::log10(volume)));
		if (a_pitch != 1.0F) {
			handle.SetFrequency(a_pitch);
		}
		const bool played = handle.Play();
		if (Settings::values.debug > 0) {
			REX::INFO("{} volume {:.2f}{}", kNames[index], volume, played ? "" : " (Play failed)");
		}
	}
}
