#pragma once
/*
	healthavatar.h

	CF 安卓版 HUD 左下角角色头像（按安卓 libclient CHudHealth::DrawHealthBar 的逆向结论重做）：
	· 8 张图 gfx/vgui/avatar/{gr,bl}/{male,female}_{fg,hp}.tga
	· 阵营：BL = 恐怖分子(TEAM_TERRORIST)，其它算 GR
	· 性别：本地玩家模型名含 ulp = 女
	· 两层叠加：先按血量百分比从下往上填 hp 剪影（按血量档位染色），再整块盖 fg 线稿（纯白）
*/
// 头像方框贴屏幕左下角，AC/HP 两条横条排在头像右侧（对齐 CF 安卓版左下角布局）
#define CF_HUD_AVATAR_W   180.0f	// 头像方框宽度（调大 12.5%），AC/HP 横条随之内置右移
#define CF_HUD_AVATAR_X() ( ScreenWidth / 60.0f )

// AC/HP 横条的左边缘：从头像右边再往里收 8px（可单独调，负值越大越靠左）
#define CF_HUD_PANEL_SHIFT  (-20.0f)	// 右回 8px（-28 → -20）
int CfHudPanelX( void );

void HudDrawCfAvatar( int iHealth, int iMaxHealth );
