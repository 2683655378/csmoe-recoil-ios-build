/*
imgui_cl_buy.cpp
Copyright (C) 2020 Moemod Haoyuan

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "hud.h"
#include "cl_util.h"
#include "imgui.h"
#include "imgui_cl_buy.h"

namespace cl {

struct CImGuiBuyMenu::impl_t {
	bool draw = false;
};

CImGuiBuyMenu::CImGuiBuyMenu() : pimpl(std::make_unique<impl_t>()) {

}

CImGuiBuyMenu::~CImGuiBuyMenu() = default;

namespace ImGuiUtils {
	void CenterNextWindow(ImGuiCond cond = 0) {
		auto &io = ImGui::GetIO();
		const auto &ds = io.DisplaySize;
		ImGui::SetNextWindowPos(ImVec2(ds.x / 2, ds.y / 2), cond, ImVec2(0.5f, 0.5f));
	}
	ImVec2 GetScaledSize(ImVec2 in)
	{
		auto &io = ImGui::GetIO();
		float scale = std::max(1.0f, io.FontGlobalScale * 2);
		return {in.x * scale, in.y * scale};
	}
}

namespace ImGuiWpn{
	auto WeaponSection(const char *name)
	{
		return ImGui::Selectable(name, false, 0, ImGuiUtils::GetScaledSize({0, 36}));
	}

	auto WeaponSection(const char *name, const char *cmd)
	{
		auto btn = WeaponSection(name);
		if(btn)
		{
			ClientCmd(cmd);
		}
		return btn;
	}
}

void CImGuiBuyMenu::OnGUI() {
	if(!pimpl->draw)
		return;

	ImGuiUtils::CenterNextWindow();
	ImGui::SetNextWindowSize(ImGuiUtils::GetScaledSize(ImVec2(640, 480)));

	//ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0.0f, 0.5f});
	const bool CT = g_iTeamNumber != TEAM_TERRORIST;


	ImGui::Begin("Buy Menu");
	ImGui::Text("For testing only");
	static int CurItem = 0;
	ImGui::SetNextItemOpen(CurItem == 1);
	if (ImGui::CollapsingHeader("Pistol"))
	{
		ImGuiWpn::WeaponSection("1. Desert Eagle", "deagle");
		CurItem = 1;
	}
	ImGui::SetNextItemOpen(CurItem == 4);
	if (ImGui::CollapsingHeader("Primary Weapons"))
	{
		ImGuiWpn::WeaponSection("1. M4A1", "m4a1");
		ImGuiWpn::WeaponSection("2. AWP", "awp");
		CurItem = 4;
	}
	ImGuiWpn::WeaponSection("Primary Ammo", "primammo");
	ImGuiWpn::WeaponSection("Secondary Ammo", "secammo");
	ImGui::SetNextItemOpen(CurItem == 8);
	if (ImGui::CollapsingHeader("Equipment"))
	{
		ImGuiWpn::WeaponSection("1. Kevlar Vest", "vest");
		ImGuiWpn::WeaponSection("2. Kevlar + Helmet", "vesthelm");
		ImGuiWpn::WeaponSection("3. Flashbang", "flash");
		ImGuiWpn::WeaponSection("4. HE Grenade", "hegren");
		ImGuiWpn::WeaponSection("5. Smoke Grenade", "sgren");
		if(CT)
		{
			ImGuiWpn::WeaponSection("6. Defuse Kit", "defuser");
			ImGuiWpn::WeaponSection("7. Nightvision", "nvgs");
			//ImGuiWpn::WeaponSection("8. Ballistic Shield", "shield");
		}
		else
		{
			ImGuiWpn::WeaponSection("6. Nightvision", "nvgs");
		}
		CurItem = 8;
	}
	ImGui::SetNextItemOpen(CurItem == 9);
	if (ImGui::CollapsingHeader("Melee"))
	{
		ImGuiWpn::WeaponSection("1. Knife");
		CurItem = 9;
	}
	if (ImGuiWpn::WeaponSection("Close"))
		pimpl->draw = false;

	//ImGui::PopStyleVar(ImGuiStyleVar_SelectableTextAlign);

	ImGui::End();
}

}