/*
weapons_moe_buy.h - CSMoE Gameplay server : Weapon buy command handler
Copyright (C) 2019 Moemod Hymei

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#ifndef WEAPONS_MOE_BUY_H
#define WEAPONS_MOE_BUY_H
#ifdef _WIN32
#pragma once
#endif

struct MoEWeaponBuyInfo_s
{
	const char* pszClassName;
	const char* pszDisplayName;
	int iCost;
	InventorySlotType iSlot;
	TeamName team;
};

constexpr MoEWeaponBuyInfo_s g_MoEWeaponBuyInfo[] = {
	{"weapon_infinitysr",  "Infinity Red",          600,  PISTOL_SLOT,         UNASSIGNED},
	{"weapon_infinitysb",  "Infinity Black",        600,  PISTOL_SLOT,         UNASSIGNED},
	{"weapon_knife", "Seal Knife",            0,    KNIFE_SLOT,          UNASSIGNED},

	{"weapon_molotov",         "Molotov",                  600, GRENADE_SLOT, UNASSIGNED},
	
	{"weapon_voidpistol",         "Voidpistol",                  1700, PISTOL_SLOT, UNASSIGNED},
	{"weapon_desperado",         "Python Desperado",            1500, PISTOL_SLOT, UNASSIGNED},
	{"weapon_bow",      "BOW",               6200, PRIMARY_WEAPON_SLOT, UNASSIGNED },
	{"weapon_gungnir",     "Gungnir",               6000, PRIMARY_WEAPON_SLOT, UNASSIGNED},
	{"weapon_balrog7",      "BALROG-VII",               9000, PRIMARY_WEAPON_SLOT, UNASSIGNED },
	{"weapon_gatlingex",        "Infernal Cannon",                  4600, PRIMARY_WEAPON_SLOT, UNASSIGNED},

	{"z4b_nataknifex",      "Lunula Knife",    0, KNIFE_SLOT, UNASSIGNED},
};

#endif
