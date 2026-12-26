#include "Menu.h"

#include "Settings.h"

#include "F4SEMenuFramework.h"

namespace Menu
{
	namespace
	{
		namespace ImGui = ImGuiMCP;

		bool changed = false;  // unsaved

		const Settings::Values defaults{};

		// Puts the values back to their defaults, on the same row as what it resets.
		template <class... Members>
		void Reset(const char* a_id, Members... a_members)
		{
			ImGui::PushID(a_id);
			ImGui::SameLine();
			if (ImGui::SmallButton("Reset")) {
				((Settings::values.*a_members = defaults.*a_members), ...);
				changed = true;
			}
			ImGui::PopID();
		}

		void Number(const char* a_label, float Settings::Values::*a_value, float a_max = 1.0F, float a_min = 0.0F,
			const char* a_format = "%.2f")
		{
			changed |= ImGui::SliderFloat(a_label, &(Settings::values.*a_value), a_min, a_max, a_format);
			Reset(a_label, a_value);
		}

		void Switch(const char* a_label, bool Settings::Values::*a_on, const char* a_tip)
		{
			changed |= ImGui::Checkbox(a_label, &(Settings::values.*a_on));
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", a_tip);
			}
			Reset(a_label, a_on);
		}

		// A switch and the volume it governs, on one row.
		void Sound(const char* a_label, bool Settings::Values::*a_on, float Settings::Values::*a_volume, const char* a_tip)
		{
			ImGui::PushID(a_label);
			changed |= ImGui::Checkbox("##on", &(Settings::values.*a_on));
			ImGui::SameLine();
			changed |= ImGui::SliderFloat(a_label, &(Settings::values.*a_volume), 0.0F, 1.0F, "%.2f");
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", a_tip);
			}
			Reset("reset", a_on, a_volume);
			ImGui::PopID();
		}

		// A switch for cloth or gear, and a volume per motion.
		void Motions(const char* a_id, bool Settings::Values::*a_on, Settings::Volumes Settings::Values::*a_volumes)
		{
			static constexpr const char* kLabels[Settings::kMotions] = { "Walking", "Running", "Sprinting", "Turning",
				"Crouching and standing up", "Jumping", "Landing", "Stopping and leaning" };
			ImGui::PushID(a_id);
			changed |= ImGui::Checkbox("Enabled", &(Settings::values.*a_on));
			for (std::size_t i = 0; i < Settings::kMotions; ++i) {
				auto& volume = (Settings::values.*a_volumes)[i];
				changed |= ImGui::SliderFloat(kLabels[i], &volume, 0.0F, 1.0F, "%.2f");
				ImGui::PushID(static_cast<int>(i));
				ImGui::SameLine();
				if (ImGui::SmallButton("Reset")) {
					volume = (defaults.*a_volumes)[i];
					changed = true;
				}
				ImGui::PopID();
			}
			ImGui::PopID();
		}

		using V = Settings::Values;

		void __stdcall General()
		{
			Number("Master volume", &V::master);

			ImGui::Separator();
			if (ImGui::Button("Reset everything")) {
				Settings::values = defaults;
				changed = true;
			}
		}

		void __stdcall Cloth() { Motions("Cloth", &V::clothOn, &V::cloth); }

		void __stdcall MetalGear() { Motions("Gear", &V::gearOn, &V::gear); }

		void __stdcall World()
		{
			Sound("Bush rustle", &V::foliageOn, &V::foliage, "Pushing through plants.");
			Sound("Leaves above", &V::leavesOn, &V::leaves, "Branches shaking overhead.");
			Number("Fast movement volume", &V::fastVolume, 2.0F, 1.0F);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s",
					"How much louder bush, stick and pebble sounds get when sprinting or at MAIM speed 11. 1 is no boost. "
					"Volume never goes past full, so a slider near 1 leaves little room.");
			}
			Number("Walking volume", &V::slowVolume);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s",
					"Share of bush, stick and pebble volume left when walking (Caps Lock, or MAIM speed 5). It fades "
					"to nothing below that and rises to each sound's slider at speed 9. Crouched walking is silent.");
			}
		}

		void __stdcall Underfoot()
		{
			Number("Chance per footstep", &V::underChance);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", "How often a footstep on sticks or debris makes a sound.");
			}
			Sound("Pebbles", &V::pebbleOn, &V::pebble, "Stepping onto loose rock and rubble.");
			Sound("Wood debris", &V::woodDebrisOn, &V::woodDebris, "Stepping onto planks and broken wood.");
			Sound("Metal debris", &V::metalDebrisOn, &V::metalDebris, "Stepping onto scrap metal.");
			Sound("Glass", &V::glassOn, &V::glass, "Stepping onto broken glass.");
			Sound("Trash", &V::trashOn, &V::trash, "Stepping onto litter.");
			Number("Glass in trash", &V::trashGlass);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", "How often a footstep on litter crunches glass instead.");
			}
			Sound("Corpses", &V::meatOn, &V::meat, "Stepping on dead animals and ghouls. Dead robots and synths use Metal debris.");
		}

		// Stick snaps on brush, creaks on wooden floors and croaks on metal ones: what gives a walker away.
		void __stdcall Giveaways()
		{
			Number("Volume", &V::snap);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", "Your stick snaps, wood creaks and metal croaks. NPCs' are on Other characters.");
			}
			Switch("Stick snaps", &V::snapOn, "Stepping on dry wood and brush, at the Underfoot chance per footstep.");
			Switch("Wood creaks", &V::creakOn, "Walking on a wooden floor.");
			Switch("Metal croaks", &V::popOn, "Walking on a metal floor.");
			Number("Creak and croak chance", &V::creakChance);
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", "Chance of one on each step on wood or metal.");
			}
			Number("Seconds between creaks and croaks", &V::creakGap, 10.0F, 0.0F, "%.1f");
		}

		void __stdcall Impacts()
		{
			Sound("Walls and trees", &V::impactOn, &V::impact, "Running into a wall or a tree trunk.");
			Sound("Foot slides", &V::slideOn, &V::slide, "Stopping from a run, or turning sharply.");
			Number("Turn angle for a slide", &V::slideAngle, 180.0F, 60.0F, "%.0f");
		}

		void __stdcall WetGear()
		{
			Sound("Dripping", &V::dripOn, &V::drip, "Water running off after wading or swimming, for up to 20 seconds.");
			Sound("Wet footsteps", &V::squelchOn, &V::squelch, "A squelch on each step, fading as the clothes dry.");
		}

		void __stdcall Others()
		{
			Sound("NPC volume", &V::npcOn, &V::npc, "Sounds made by NPCs, on top of the volumes above.");
			Number("NPC bushes, sticks, creaks and croaks", &V::npcPlants, 1.0F, 0.0F, "%.2f");
			Number("NPC distance", &V::npcDistance, 3500.0F, 500.0F, "%.0f");
			Number("NPC count", &V::npcCount, 20.0F, 1.0F, "%.0f");
		}

		void __stdcall OnMenuEvent(F4SEMenuFramework::Events::Type a_type)
		{
			if (a_type == F4SEMenuFramework::Events::kCloseMenu && changed) {
				Settings::Save();
				changed = false;
			}
		}
	}

	void Install()
	{
		if (!F4SEMenuFramework::IsInstalled()) {
			REX::INFO("F4SE Menu Framework not installed; no menu");
			return;
		}
		F4SEMenuFramework::SetSection("Quit Rattling");
		F4SEMenuFramework::AddSectionItem("General", General);
		F4SEMenuFramework::AddSectionItem("Cloth", Cloth);
		F4SEMenuFramework::AddSectionItem("Metal gear", MetalGear);
		F4SEMenuFramework::AddSectionItem("World sounds", World);
		F4SEMenuFramework::AddSectionItem("Underfoot", Underfoot);
		F4SEMenuFramework::AddSectionItem("Snaps, creaks and croaks", Giveaways);
		F4SEMenuFramework::AddSectionItem("Impacts and footing", Impacts);
		F4SEMenuFramework::AddSectionItem("Wet gear", WetGear);
		F4SEMenuFramework::AddSectionItem("Other characters", Others);
		F4SEMenuFramework::Events::Register(OnMenuEvent);
		REX::INFO("Menu registered");
	}
}
