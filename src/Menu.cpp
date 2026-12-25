#include "Menu.h"

#include "Settings.h"
#include "SmoothFloors.h"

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

		bool Header(const char* a_label)
		{
			return ImGui::CollapsingHeader(a_label, ImGui::ImGuiTreeNodeFlags_DefaultOpen);
		}

		// A switch for cloth or gear, and a volume per motion.
		void Motions(const char* a_header, bool Settings::Values::*a_on, Settings::Volumes Settings::Values::*a_volumes)
		{
			static constexpr const char* kLabels[Settings::kMotions] = { "Walking", "Running", "Sprinting", "Turning",
				"Crouching and standing up", "Jumping", "Landing", "Stopping and leaning" };
			if (!Header(a_header)) {
				return;
			}
			ImGui::PushID(a_header);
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

		// Approves the cell the player is in for squeaking slides.
		void SmoothCell()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto cell = player ? player->GetParentCell() : nullptr;
			if (!cell || !cell->IsInterior()) {
				ImGui::TextDisabled("Smooth floors can only be ticked indoors.");
				return;
			}
			bool smooth = SmoothFloors::Has(*cell);
			if (ImGui::Checkbox("Smooth floors in this cell", &smooth)) {
				SmoothFloors::Set(*cell, smooth);
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s",
					"Foot slides squeak on hard, smooth floors here. Only tick places that are clean throughout. "
					"Saved at once, and not touched by Reset everything.");
			}
		}

		void __stdcall Render()
		{
			using V = Settings::Values;
			Number("Master volume", &V::master);

			Motions("Cloth", &V::clothOn, &V::cloth);
			Motions("Metal gear (worn metal armor)", &V::gearOn, &V::gear);

			if (Header("World sounds")) {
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
						"to nothing below that and rises to the sliders above at speed 9. Crouched walking is silent.");
				}
			}

			if (Header("Underfoot")) {
				Number("Chance per footstep", &V::underChance);
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("%s", "How often a footstep on sticks or debris makes a sound. Wood creaks are rare by design.");
				}
				Sound("Stick snaps", &V::snapOn, &V::snap, "Stepping on dry wood and brush.");
				Sound("Pebbles", &V::pebbleOn, &V::pebble, "Stepping onto loose rock and rubble.");
				Sound("Wood debris", &V::woodDebrisOn, &V::woodDebris, "Stepping onto planks and broken wood.");
				Sound("Metal debris", &V::metalDebrisOn, &V::metalDebris, "Stepping onto scrap metal.");
				Sound("Glass", &V::glassOn, &V::glass, "Stepping onto broken glass.");
				Sound("Trash", &V::trashOn, &V::trash, "Stepping onto litter.");
				Sound("Corpses", &V::meatOn, &V::meat, "Stepping on dead animals and ghouls. Dead robots and synths use Metal debris.");
				Sound("Wood creaks", &V::creakOn, &V::creak, "Now and then, walking on a wooden floor.");
			}

			if (Header("Impacts and footing")) {
				Sound("Walls and trees", &V::impactOn, &V::impact, "Running into a wall or a tree trunk.");
				Sound("Foot slides", &V::slideOn, &V::slide, "Stopping from a run, or turning sharply.");
				Number("Turn angle for a slide", &V::slideAngle, 180.0F, 60.0F, "%.0f");
				SmoothCell();
			}

			if (Header("Other characters")) {
				Sound("NPC volume", &V::npcOn, &V::npc, "Sounds made by NPCs, on top of the volumes above.");
				Number("NPC distance", &V::npcDistance, 2500.0F, 500.0F, "%.0f");
				Number("NPC count", &V::npcCount, 20.0F, 1.0F, "%.0f");
			}

			ImGui::Separator();
			changed |= ImGui::Checkbox("Log every sound", &Settings::values.debug);
			Reset("debug", &V::debug);
			if (ImGui::Button("Reset everything")) {
				Settings::values = defaults;
				changed = true;
			}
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
		F4SEMenuFramework::AddSectionItem("Settings", Render);
		F4SEMenuFramework::Events::Register(OnMenuEvent);
		REX::INFO("Menu registered");
	}
}
