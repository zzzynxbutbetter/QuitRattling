#include "Actors.h"
#include "Foliage.h"
#include "Footsteps.h"
#include "Menu.h"
#include "Settings.h"
#include "SmoothFloors.h"
#include "Sounds.h"

namespace
{
	// Slot of Actor::Update in the player's vtable, checked against the 1.10.163 executable.
	constexpr std::size_t kUpdateSlot = 0xCF;

	using Update_t = void(RE::PlayerCharacter*, float);
	REL::Relocation<Update_t> originalUpdate;

	void PlayerUpdate(RE::PlayerCharacter* a_player, float a_delta)
	{
		originalUpdate(a_player, a_delta);
		Actors::Update(a_delta);
	}

	void OnMessage(F4SE::MessagingInterface::Message* a_message)
	{
		switch (a_message->type) {
		// Every plugin has loaded by now, the menu framework among them.
		case F4SE::MessagingInterface::kPostPostLoad:
			Settings::Load();
			SmoothFloors::Load();
			Menu::Install();
			break;
		case F4SE::MessagingInterface::kGameDataReady:
			{
				// Sent twice: data is true once the forms exist.
				static bool installed = false;
				if (!a_message->data || installed) {
					return;
				}
				installed = true;
				const auto sounds = Sounds::Load();
				const auto meshes = Foliage::Load();
				Actors::LoadSpeeds();
				REX::INFO("{} sounds, {} plant meshes", sounds, meshes);
				if (sounds == 0) {
					REX::WARN("QuitRattling.esl is not enabled; nothing to play");
					return;
				}
				REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE::PlayerCharacter[0] };
				originalUpdate = vtable.write_vfunc(kUpdateSlot, PlayerUpdate);
				REX::INFO("Player update hooked");
				Footsteps::Install();
				break;
			}
		case F4SE::MessagingInterface::kPreLoadGame:
		case F4SE::MessagingInterface::kNewGame:
			Actors::Reset();
			Foliage::Reset();
			break;
		default:
			break;
		}
	}

	bool InitPlugin(const F4SE::LoadInterface* a_f4se)
	{
		static std::once_flag once;
		std::call_once(once, [&]() {
			F4SE::Init(a_f4se);
			REX::INFO("Loaded on runtime {}", a_f4se->RuntimeVersion().string());
			F4SE::GetMessagingInterface()->RegisterListener(OnMessage);
		});

		return true;
	}
}

// Pre-NG F4SE (0.6.23) asks the plugin to identify itself through this export.
F4SE_PLUGIN_QUERY(const F4SE::QueryInterface* a_f4se, F4SE::PluginInfo* a_info)
{
	const auto data = F4SE::PluginVersionData::GetSingleton();
	a_info->infoVersion = F4SE::PluginInfo::kVersion;
	a_info->name = data->GetPluginName().data();
	a_info->version = data->GetPluginVersion().pack();

	return a_f4se->RuntimeVersion() >= REL::Version(F4SE::RUNTIME_1_10_163);
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	return InitPlugin(a_f4se);
}

// NG/AE only; pre-NG F4SE never calls this.
F4SE_PLUGIN_PRELOAD(const F4SE::LoadInterface* a_f4se)
{
	return InitPlugin(a_f4se);
}
