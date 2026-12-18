#ifndef PLAYER_MODEL_H
#define PLAYER_MODEL_H
#ifdef _WIN32
#pragma once
#endif

namespace sv {

const char *Client_ApperanceToModel(int iApperance, bool bFemale = false);

// 当前这套人物模型在 userinfo 里该用的名字（GR_SAS / BL_SAS）；
// 文件没放进资源包时自动退回 1.6 的 urban / terror，避免白模
const char *PlayerModel_TeamUserName(int iTeam, bool bFemale = false);

// 本地玩家仓库里选的是不是女角色 ULP
bool PlayerModel_IsULPSelected();

void PlayerModel_Precache();
void PlayerModel_ForceUnmodified(const Vector &vMin, const Vector &vMax);

}

#endif