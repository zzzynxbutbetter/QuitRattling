#include "Sounds.h"

#include "Settings.h"

namespace Sounds
{
	namespace
	{
		constexpr auto        kTotal = std::to_underlying(Sound::kTotal);
		constexpr const char* kNames[] = { "ClothUp", "ClothDown", "GearMetal", "RustleLight",
			"RustleHeavy", "StickSnap", "HitConcreteWalk", "HitConcreteRun", "HitConcreteSprint",
			"HitWoodWalk", "HitWoodRun", "HitWoodSprint", "HitMetalLight", "HitMetalHeavy",
			"ClothMove", "GearMove",
			"Pebbles", "SlideConcrete", "SlideWood", "SlideMetal", "SlideDirt",
			"SlideGravel", "SprintSlideConcrete", "SprintSlideWood", "SprintSlideMetal", "SprintSlideDirt",
			"SprintSlideGravel", "WoodDebris", "MetalDebris", "GlassDebris", "Trash", "Meat", "WoodCreak", "MetalPop", "GlassSprint",
			"Drip", "DripWaist", "DripShallow", "Squelch",
			"Leaves1", "Leaves2", "Leaves3", "Leaves4", "Leaves5", "Leaves6",
			"Leaves7", "Leaves8" };
		static_assert(std::size(kNames) == kTotal);

		std::array<RE::BGSSoundDescriptorForm*, kTotal> playerForms{};
		std::array<RE::BGSSoundDescriptorForm*, kTotal> npcForms{};

		// The flag the engine's own one-shot helpers pass to GetSoundHandle.
		constexpr std::uint32_t kFlags = 0x10;

		// Sets up a handle ready to play.
		bool Make(Sound a_sound, const RE::Actor& a_actor, float a_volume, RE::BSSoundHandle& a_handle,
			const RE::NiPoint3* a_at = nullptr)
		{
			const auto index = std::to_underlying(a_sound);
			const auto player = RE::PlayerCharacter::GetSingleton();
			const bool own = !a_at && &a_actor == static_cast<const RE::Actor*>(player);
			const auto form = own ? playerForms[index] : npcForms[index];
			const auto audio = RE::BSAudioManager::GetSingleton();
			if (!form || !audio || !player) {
				return false;
			}
			const auto position = a_at ? *a_at : a_actor.GetPosition();
			audio->GetSoundHandle(a_handle, form, own ? 0.0F : player->GetPosition().GetDistance(position), kFlags);
			if (!a_handle.IsValid()) {
				REX::WARN("No sound handle for {}", kNames[index]);
				return false;
			}
			if (!own) {
				a_handle.SetPosition(position);
				if (const auto node = a_at ? nullptr : a_actor.Get3D()) {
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
			npcForms[i] = data->LookupForm<RE::BGSSoundDescriptorForm>(0x840 + i, "QuitRattling.esl");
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

	void Play(Sound a_sound, const RE::Actor& a_actor, float a_volume, float a_pitch, RE::BSSoundHandle* a_channel,
		const RE::NiPoint3* a_at)
	{
		RE::BSSoundHandle handle;
		if (a_volume * Settings::values.master <= 0.003F || !Make(a_sound, a_actor, a_volume, handle, a_at)) {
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
		constexpr float         kCrossfade = 0.2F;  // seconds
		constexpr float         kStartWait = 0.25F;  // longest to hold the old variant for the new one
		constexpr std::uint16_t kRelease = 30;       // milliseconds, of an already silent variant

		// Starts silent; Loop::Update raises it.
		bool Start(Sound a_sound, const RE::Actor& a_actor, RE::BSSoundHandle& a_handle)
		{
			if (!Make(a_sound, a_actor, 0.0F, a_handle)) {
				return false;
			}
			const bool played = a_handle.Play();
			if (Settings::values.debug) {
				REX::INFO("{} {:08X} loop starts{}", kNames[std::to_underlying(a_sound)], a_actor.GetFormID(),
					played ? "" : " (failed)");
			}
			return played;
		}
	}

	// The crossfade is done here, not with the engine's fades: those were heard to cut.
	void Loop::Update(Sound a_sound, const RE::Actor& a_actor, float a_target, float a_delta, float a_rise,
		float a_fall, float a_shape, std::uint16_t a_release)
	{
		level += (a_target - level) * std::min(a_delta * (a_target > level ? a_rise : a_fall), 1.0F);
		if (a_target <= 0.0F && level < 0.03F) {
			Stop(a_release);
			return;
		}
		age += a_delta;
		if (a_target > 0.0F && (playing ? age >= life : level > 0.02F)) {
			RE::BSSoundHandle next;
			if (Start(a_sound, a_actor, next)) {
				if (swapping) {
					previous.FadeOutAndRelease(kRelease);
				}
				swapping = playing;
				previous = handle;
				handle = next;
				playing = true;
				blend = waited = 0.0F;
			}
			static std::minstd_rand engine{ std::random_device{}() };
			age = 0.0F;
			life = std::uniform_real_distribution<float>(0.8F, 1.5F)(engine);
		}
		if (!playing) {
			return;
		}
		// A new variant may take a few frames to sound, and the old one must not fade before it does.
		if (blend < 1.0F && (handle.IsPlaying() || (waited += a_delta) > kStartWait)) {
			blend = std::min(blend + a_delta / kCrossfade, 1.0F);
		}
		// Equal power: the loudness holds through the crossfade.
		const auto angle = blend * std::numbers::pi_v<float> / 2.0F;
		SetVolume(handle, level * a_shape * std::sin(angle));
		if (swapping) {
			if (blend < 1.0F) {
				SetVolume(previous, level * a_shape * std::cos(angle));
			} else {
				previous.FadeOutAndRelease(kRelease);
				previous = {};
				swapping = false;
			}
		}
	}

	void Loop::Stop(std::uint16_t a_release)
	{
		if (playing) {
			handle.FadeOutAndRelease(a_release);
			handle = {};
			playing = false;
		}
		if (swapping) {
			previous.FadeOutAndRelease(a_release);
			previous = {};
			swapping = false;
		}
		level = 0.0F;
	}
}
