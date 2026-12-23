#include "Menu.h"

#include "Settings.h"

#include "F4SEMenuFramework.h"

namespace Menu
{
	namespace
	{
		namespace ImGui = ImGuiMCP;

		bool changed = false;  // unsaved

		// A switch and the volume it governs, on one row.
		void Sound(const char* a_label, bool& a_on, float& a_volume, const char* a_tip)
		{
			ImGui::PushID(a_label);
			changed |= ImGui::Checkbox("##on", &a_on);
			ImGui::SameLine();
			changed |= ImGui::SliderFloat(a_label, &a_volume, 0.0F, 1.0F, "%.2f");
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("%s", a_tip);
			}
			ImGui::PopID();
		}

		void __stdcall Render()
		{
			auto& v = Settings::values;
			changed |= ImGui::SliderFloat("Master volume", &v.master, 0.0F, 1.0F, "%.2f");

			ImGui::SeparatorText("Sounds");
			Sound("Cloth movement", v.clothOn, v.cloth, "Clothing as you move, turn, crouch and jump.");
			Sound("Metal gear", v.gearOn, v.gear, "Rattle on top of the cloth while wearing metal armor.");
			Sound("Bush rustle", v.foliageOn, v.foliage, "Pushing through plants.");
			Sound("Stick snaps", v.snapOn, v.snap, "Stepping into dry wood and brush.");
			Sound("Leaves above", v.leavesOn, v.leaves, "Branches shaking overhead.");
			Sound("Wall hits", v.impactOn, v.impact, "Running into a wall.");
			Sound("Tree trunk hits", v.trunkOn, v.trunk, "Running into a tree.");

			ImGui::SeparatorText("Other characters");
			Sound("NPC volume", v.npcOn, v.npc, "Sounds made by NPCs, on top of the volumes above.");
			changed |= ImGui::SliderFloat("NPC distance", &v.npcDistance, 500.0F, 2500.0F, "%.0f");
			changed |= ImGui::SliderFloat("NPC count", &v.npcCount, 1.0F, 20.0F, "%.0f");

			ImGui::Separator();
			changed |= ImGui::Checkbox("Log every sound", &v.debug);
			if (ImGui::Button("Reset to defaults")) {
				v = Settings::Values{};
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
