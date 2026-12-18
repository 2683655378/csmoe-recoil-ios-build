#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "triangleapi.h"

#include "hud_scoreboard_legacy.h"

#include "gamemode/mods_const.h"


CHudScoreBoardLegacy::CHudScoreBoardLegacy()
{
	
}

CHudScoreBoardLegacy::~CHudScoreBoardLegacy()
{
	
}

int CHudScoreBoardLegacy::VidInit(void)
{
	m_iOriginalBG = gHUD.GetSpriteIndex("SBOriginalBG");
	m_iTeamDeathBG = gHUD.GetSpriteIndex("SBTeamDeathBG");
	m_iUnitehBG = gHUD.GetSpriteIndex("SBUnitehBG");
	m_iNum_L = gHUD.GetSpriteIndex("SBNum_L");
	m_iNum_S = gHUD.GetSpriteIndex("SBNum_S");
	m_iNum_csgo = gHUD.GetSpriteIndex("csgo_number");
	m_iText_CT = gHUD.GetSpriteIndex("SBText_CT");
	m_iText_T = gHUD.GetSpriteIndex("SBText_T");
	m_iText_TR = gHUD.GetSpriteIndex("SBText_TR");
	m_iText_HM = gHUD.GetSpriteIndex("SBText_HM");
	m_iText_ZB = gHUD.GetSpriteIndex("SBText_ZB");
	m_iText_1st = gHUD.GetSpriteIndex("SBText_1st");
	m_iText_Kill = gHUD.GetSpriteIndex("SBText_Kill");
	m_iText_Round = gHUD.GetSpriteIndex("SBText_Round");
	R_InitTexture(m_pTexture_Board, "resource/hud/csgo/board");
	R_InitTexture(m_pTexture_CountT, "gfx/vgui/count_t");
	R_InitTexture(m_pTexture_CountCT, "gfx/vgui/count_ct");
	R_InitTexture(m_pTexture_CountDead, "gfx/vgui/count_dead");
	R_InitTexture(m_pTexture_GoalBL, "gfx/vgui/GOALSCORE_BL");
	R_InitTexture(m_pTexture_GoalGR, "gfx/vgui/GOALSCORE_GR");
	R_InitTexture(m_pTexture_GoalDM, "gfx/vgui/GOALSCORE_DM");	// DeathMatch 专用面板
	BuildHudNumberRect(m_iNum_csgo, m_rcNumber_csgo, 21, 30, 1, 1);
	BuildHudNumberRect(m_iNum_L, m_rcNumber_Large, 13, 13, 1, 1);
	BuildHudNumberRect(m_iNum_S, m_rcNumber_Small, 10, 10, 1, 1);

	return 1;
}

int CHudScoreBoardLegacy::Draw(float flTime)
{
	if (g_iUser1)
		return 1;

	int idx = gEngfuncs.GetLocalPlayer()->index;

	if (g_PlayerExtraInfo[idx].dead == true)
		return 1;

	// GOALSCORE 阵营比分横幅：始终显示（不再受 android_hud 开关影响），全部模式通用（生化模式除外），按玩家阵营（T→BL，CT→GR）
	if (gHUD.m_iModRunning < MOD_ZB1)
	{
		// 面板整体右移 0.01 个面板宽
		int x = ScreenWidth / 2 + (int)(384 * 0.01f);
		int y = 5;
		int scoreCT = gHUD.m_Scoreboard.m_iTeamScore_CT;
		int scoreT = gHUD.m_Scoreboard.m_iTeamScore_T;
		int scoreMax = gHUD.m_Scoreboard.m_iTeamScore_Max;
		int roundNumber = scoreMax ? scoreMax : scoreT + scoreCT + 1;

		// 死亡竞技（DM）无阵营：显示"我的击杀数 vs 全场最高"，与旧版比分面板一致
		if (gHUD.m_iModRunning == MOD_DM)
		{
			int best_player = gHUD.m_Scoreboard.FindBestPlayer();
			scoreT  = g_PlayerExtraInfo[idx].frags;							// 左侧 = 我自己的击杀数
			scoreCT = best_player ? g_PlayerExtraInfo[best_player].frags : 0;	// 右侧 = 全场最高击杀
			// 比分只表示击杀数，自杀不扣分；这里再钳一次，避免任何情况显示负数
			if( scoreCT < 0 ) scoreCT = 0;
			if( scoreT < 0 ) scoreT = 0;
			roundNumber = scoreMax ? scoreMax : 0;
		}

		gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
		gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);

		// GOALSCORE 阵营比分横幅：384x96，顶部居中；贴图含左 BL 徽标、右 GR 徽标、中间留白放比分
		CTextureRef *goal = m_pTexture_GoalBL.get();
		if (g_PlayerExtraInfo[idx].teamnumber != TEAM_TERRORIST)
			goal = m_pTexture_GoalGR.get();

		// DeathMatch 不再使用 GOALSCORE_BL/GR，统一换成 GOALSCORE_DM 面板
		if (gHUD.m_iModRunning == MOD_DM)
		{
			CTextureRef *dm = m_pTexture_GoalDM.get();
			if (dm && dm->valid())
				goal = dm;
		}
		if (goal)
		{
			goal->Bind();
			DrawUtils::Draw2DQuadScaled(x - 192, y, x + 192, y + 96);
		}

		// 阵营人数方块：横幅正下方左右两侧，蓝=保卫者(CT)、黄=潜伏者(T)、灰=阵亡，
		// 每队方块数 = 该队当前在线人数，排序时存活在前、阵亡在后。
		// DeathMatch 没有阵营，DM 下不画方块；TeamDeathMatch 只要阵营比分，同样不画方块。
		if (gHUD.m_iModRunning != MOD_DM && gHUD.m_iModRunning != MOD_TDM)
		{
			int ctTotal = 0, tTotal = 0;

			for (int i = 0; i < MAX_PLAYERS; i++)
			{
				if (!g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0])
					continue;

				if (g_PlayerExtraInfo[i].teamnumber == TEAM_CT)
					ctTotal++;
				else if (g_PlayerExtraInfo[i].teamnumber == TEAM_TERRORIST)
					tTotal++;
			}

			if (ctTotal > 16) ctTotal = 16;
			if (tTotal > 16) tTotal = 16;

			// 左右两组分别贴住横幅可见内容的左右边缘，方块之间不留空隙
			const float boxW = 14.0f, boxH = 14.0f, boxGap = 0.0f;

			// GOALSCORE_BL/GR 贴图是 256x64，可见内容只占 alpha bbox (29,0)-(229,35)，
			// 画的时候被拉伸到 384x96，所以贴靠横幅时要用「可见内容」而不是整张画布，否则会浮在下方空白处
			const float goalW = 384.0f, goalH = 96.0f;
			const float goalLeft  = x - goalW * 0.5f + goalW * (5.0f / 256.0f);
			const float goalRight = x - goalW * 0.5f + goalW * (245.0f / 256.0f);
			const float goalBottom = y + goalH * (35.0f / 64.0f);
			const float rowY = goalBottom - boxH;
			const int ctAlive = gHUD.m_Scoreboard.m_iTeamAlive_CT;
			const int tAlive  = gHUD.m_Scoreboard.m_iTeamAlive_T;

			// CF 逻辑：一行最多 8 个，超出的换到正下方一行继续
			const int maxPerRow = 8;

			// 位置跟随当前显示的比分面板：GOALSCORE_BL（玩家是潜伏者）左边 BL、右边 GR；
			// GOALSCORE_GR（玩家是保卫者）左边 GR、右边 BL。所以两组方块要按面板左右块互换。
			// 直接用「当前挂的是哪块面板」判定身份，和上面选面板的逻辑完全同源，
			// 避免 g_PlayerExtraInfo 队伍号滞后导致两种身份都走同一分支
			const bool bTerrorist = (goal == m_pTexture_GoalBL.get());

			// 统一规则：左块一律「右 → 左」，右块一律「左 → 右」。
			// 自己是潜伏者时 BL 面板：黄组占左块，蓝组占右块；
			// 自己是保卫者时 GR 面板：蓝组占左块，黄组占右块。
			// 两组各自向中间靠拢一点，横幅两端留出内边距
			const float sideShift = 12.0f;
			const float leftBlockRight = goalLeft + maxPerRow * boxW + sideShift;
			const float rightBlockLeft = goalRight - maxPerRow * boxW - sideShift;

			const bool ctOnLeft = !bTerrorist;	// 保卫者在左块？
			const bool tOnLeft  = bTerrorist;	// 潜伏者在左块？

			for (int i = 0; i < ctTotal; i++)
			{
				CTextureRef *tex = (i < ctAlive) ? m_pTexture_CountCT.get() : m_pTexture_CountDead.get();
				if (!tex)
					continue;

				const int col = i % maxPerRow;
				const int row = i / maxPerRow;
				const float bx = ctOnLeft ? (leftBlockRight - (col + 1) * boxW)
										  : (rightBlockLeft + col * boxW);
				const float by = rowY + row * boxH;

				tex->Bind();
				DrawUtils::Draw2DQuadScaled(bx, by, bx + boxW, by + boxH);
			}

			for (int i = 0; i < tTotal; i++)
			{
				CTextureRef *tex = (i < tAlive) ? m_pTexture_CountT.get() : m_pTexture_CountDead.get();
				if (!tex)
					continue;

				const int col = i % maxPerRow;
				const int row = i / maxPerRow;
				const float bx = tOnLeft ? (leftBlockRight - (col + 1) * boxW)
										 : (rightBlockLeft + col * boxW);
				const float by = rowY + row * boxH;

				tex->Bind();
				DrawUtils::Draw2DQuadScaled(bx, by, bx + boxW, by + boxH);
			}
		}

		// 比分数字：统一走 DrawUtils 的 tga 数字（与 HP/AC/弹药同一套 13x13 纹理）
		// 排布按 CS1.6 默认阵营比分面板的比例规则来：1.6 的 board 面板宽 240，两块比分的右边界
		// 固定在屏幕中线左右各 39px（39/240 = 0.1625 面板宽）；新 GOALSCORE 面板宽 384，
		// 同比例换算 = 384 * 0.1625 ≈ 62。两块都用「右对齐」，1 位与 2 位数字的右边界不变，
		// 所以 0/0、1/1、12/12 都贴同一位置，位数变化不会再横移。
		// —— 爆破/常规模式比分坐标 ——
		const int scoreGap = (int)( 384 * ( 39.0f / 240.0f ) );	// ≈ 62
		const float scoreScale = 0.90f;						// 比分区字号缩放（只作用于这三处）
		const int cellW = (int)( 13 * scoreScale );			// 单个数位宽度（随缩放变化）
		// 底图上的「潜伏者 / 保卫者」字身比数字低 2px 左右，这里整体下移 2px 做垂直对齐
		// （爆破和团队模式共用这一组，所以两边一起对齐）
		const int numY = y + 8 - (int)( 13 * 0.3f ) + 2;

		// 比分区整体水平偏移量（负值 = 左移；0.5 个字宽 ≈ 6px）
		const int scoreShift = -(int)( 13 * 0.5f );

		const int blockW = cellW * 2;	// 两块都按 2 格宽定位（1 位时内部自动空 1 格，右对齐一致）

		// 两位数（10~99）时的坐标补偿：1 位、3 位已确认正确，这里只微调 2 位
		const int twoDigitFix = (int)( cellW * 0.5f );	// 两位数右移 0.5 字宽
		// 个位数（0~9）时的坐标补偿
		const int oneDigitFix = (int)( cellW * 0.9f );	// 个位数右移 0.9 字宽（1.0 再左回 0.1）

		// —— DeathMatch 专用比分坐标 ——
		// 现在是「复刻」：数值与常规模式完全一致，保证 DM 观感与上一版相同。
		// 以后 DM 要单独调位置/字号，只改下面这一组 dm* 常量，不会再牵连爆破模式。
		const int   dmScoreGap    = scoreGap;
		const float dmScoreScale  = scoreScale;
		const int   dmCellW       = cellW;
		// 个人竞技（DM）面板的 “P.” / “1st” 是画在底图上的，比常规模式那两块
		// 稍微低一点，所以 DM 的数字单独往下挪几格做垂直对齐
		const int   dmNumY        = numY + 4;
		const int   dmScoreShift  = scoreShift;
		const int   dmBlockW      = blockW;
		const int   dmTwoDigitFix = twoDigitFix;
		const int   dmOneDigitFix = oneDigitFix;

		const bool bDMHud = ( gHUD.m_iModRunning == MOD_DM );

		// 生效坐标：DM 走 dm* 这一组，其余模式走常规一组
		const int   useGap    = bDMHud ? dmScoreGap    : scoreGap;
		const float useScale  = bDMHud ? dmScoreScale  : scoreScale;
		const int   useCellW  = bDMHud ? dmCellW       : cellW;
		const int   useNumY   = bDMHud ? dmNumY        : numY;
		const int   useShift  = bDMHud ? dmScoreShift  : scoreShift;
		const int   useBlockW = bDMHud ? dmBlockW      : blockW;
		const int   use2Fix   = bDMHud ? dmTwoDigitFix : twoDigitFix;
		const int   use1Fix   = bDMHud ? dmOneDigitFix : oneDigitFix;

		// 个位补偿：1 位数字右移 0.3 字宽（与 20:32 版一致），两位只走 use2Fix
		int shiftT  = ( scoreT  >= 10 && scoreT  < 100 ) ? use2Fix
					: ( scoreT  < 10 ? use1Fix : 0 );
		int shiftCT = ( scoreCT >= 10 && scoreCT < 100 ) ? use2Fix
					: ( scoreCT < 10 ? use1Fix : 0 );

		// 两边数字都用「锚点式」绘制：1 位位置固定，2 位时各向自己那一侧扩展（不整体平移）
		const int dT  = ( scoreT  >= 100 ) ? 3 : ( scoreT  >= 10 ? 2 : 1 );
		const int dCT = ( scoreCT >= 100 ) ? 3 : ( scoreCT >= 10 ? 2 : 1 );

		// 左边数字：右边界锚定 —— 个位位置固定，变 2 位时十位从左边接上来（整体向左长）
		const int leftBlockRight = (ScreenWidth) / 2 - useGap + useShift + shiftT;
		DrawUtils::DrawHudNumberScaled( leftBlockRight - dT * useCellW, useNumY, 0, scoreT, 255, 255, 255, useScale );

		// 右边数字：左边界锚定 —— 个位位置固定，变 2 位时十位从右侧接上（整体向右长）
		const int rightBlockLeft = (ScreenWidth) / 2 + useGap - useBlockW + useShift + shiftCT + useCellW;
		DrawUtils::DrawHudNumberScaled( rightBlockLeft, useNumY, 0, scoreCT, 255, 255, 255, useScale );

		// 中间回合数：按实际位数宽度真居中（不用 DHN_2DIGITS 的空位推进，1 位/2 位都对准屏幕中线）
		// DeathMatch 没有回合计分，DM 下中间不显示数字
		if ( !bDMHud )
		{
			// 中间回合数对准下面计时器的冒号（冒号就在屏幕正中间）。
			// 不再用「格子宽估算」，直接先在屏幕外画一遍拿到这串数字的真实绘制宽度
			// （DrawHudNumber 的返回值 = 起始 x + 实际宽度），再按真实宽度居中，
			// 这样 1 位 / 2 位 / 3 位都会落在冒号正中，不会随位数左右漂。
			int iDrawW = DrawUtils::DrawHudNumberScaled( -10000, useNumY, 0, roundNumber, 255, 255, 255, useScale ) + 10000;
			if ( iDrawW < 1 ) iDrawW = 1;

			// 数字 tga 每格右侧留一点空，按实测再左移 2px 让笔画视觉重心压在冒号上
			int iRoundX = ScreenWidth / 2 - iDrawW / 2 - 2;
			DrawUtils::DrawHudNumberScaled( iRoundX, useNumY, 0, roundNumber, 255, 255, 255, useScale );
		}

		return 1;
	}

	if (m_iBGIndex == -1)
		return 1;

	HSPRITE bgSprite = gHUD.GetSprite(m_iBGIndex);
	wrect_t bgRect = gHUD.GetSpriteRect(m_iBGIndex);
	int bgHeight = (bgRect.bottom - bgRect.top);
	int bgWidth = (bgRect.right - bgRect.left);
	int bgY = 2;
	int bgX = (ScreenWidth - bgWidth) / 2;

	int aliveCT = gHUD.m_Scoreboard.m_iTeamAlive_CT;
	int aliveT = gHUD.m_Scoreboard.m_iTeamAlive_T;
	int textWidth_CTAlive = GetHudNumberWidth(m_iNum_S, m_rcNumber_Small, DHN_2DIGITS | DHN_DRAWZERO, aliveCT);
	int textWidth_TAlive = GetHudNumberWidth(m_iNum_S, m_rcNumber_Small, DHN_2DIGITS | DHN_DRAWZERO, aliveT);
	int scoreCT = gHUD.m_Scoreboard.m_iTeamScore_CT;
	int scoreT = gHUD.m_Scoreboard.m_iTeamScore_T;
	int scoreMax = gHUD.m_Scoreboard.m_iTeamScore_Max;
	int roundNumber = scoreMax ? scoreMax : scoreT + scoreCT + 1;

	// csgohud 原版：board.tga 阵营比分面板（csgo 风格），android_hud=0 时按原版显示
	if (gHUD.m_csgohud->value && gHUD.m_iModRunning == MOD_NONE)
	{
		int x = ScreenWidth / 2;
		bgY = 5;
		int y = 5;
		const float flScale = 0.0f;

		gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
		gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
		m_pTexture_Board->Bind();
		DrawUtils::Draw2DQuadScaled(x - 240 / 2, y, x + 240 / 2, y + 70);

		if (scoreCT >= 100)
		{
			int textWidth_CT = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, scoreCT);
			if (textWidth_CT > 0)
				DrawHudNumber(m_iNum_L, m_rcNumber_Large, (ScreenWidth) / 2 - 39, bgY + 50, DHN_3DIGITS | DHN_DRAWZERO, scoreCT, 100, 134, 142);
		}
		else if (scoreCT >= 10)
		{
			int textWidth_CT = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_2DIGITS | DHN_DRAWZERO, scoreCT);
			if (textWidth_CT > 0)
				DrawHudNumber(m_iNum_L, m_rcNumber_Large, (ScreenWidth) / 2 - 39, bgY + 50, DHN_2DIGITS | DHN_DRAWZERO, scoreCT, 100, 134, 142);
		}
		else
		{
			int textWidth_CT = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_DRAWZERO, scoreCT);
			if (textWidth_CT > 0)
				DrawHudNumber(m_iNum_L, m_rcNumber_Large, (ScreenWidth) / 2 - 33, bgY + 50, DHN_DRAWZERO, scoreCT, 100, 134, 142);
		}

		if (scoreT >= 100)
		{
			int textWidth_T = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_3DIGITS | DHN_DRAWZERO, scoreT);
			if (textWidth_T > 0)
				DrawHudNumber(m_iNum_L, m_rcNumber_Large, ((ScreenWidth) / 2) + 39 - (textWidth_T / 2), bgY + 50, DHN_3DIGITS | DHN_DRAWZERO, scoreT, 172, 154, 111);
		}
		else if (scoreT >= 10)
		{
			int textWidth_T = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_2DIGITS | DHN_DRAWZERO, scoreT);
			if (textWidth_T > 0)
				DrawHudNumber(m_iNum_L, m_rcNumber_Large, ((ScreenWidth) / 2) + 39 - textWidth_T, bgY + 50, DHN_2DIGITS | DHN_DRAWZERO, scoreT, 172, 154, 111);
		}
		else
		{
			int textWidth_T = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large,  DHN_DRAWZERO, scoreT);
			if (textWidth_T > 0)
				DrawHudNumber(m_iNum_L, m_rcNumber_Large, ((ScreenWidth) / 2) + 39 - textWidth_T, bgY + 50, DHN_DRAWZERO, scoreT, 172, 154, 111);
		}

		textWidth_CTAlive = GetHudNumberWidth(m_iNum_csgo, m_rcNumber_csgo, DHN_2DIGITS | DHN_DRAWZERO, aliveCT);
		textWidth_TAlive = GetHudNumberWidth(m_iNum_csgo, m_rcNumber_csgo, DHN_2DIGITS | DHN_DRAWZERO, aliveT);
		if (textWidth_TAlive > 0)
		{
			if (aliveCT >= 10)
				DrawHudNumber(m_iNum_csgo, m_rcNumber_csgo, (ScreenWidth) / 2 - 111, bgY + 20, DHN_2DIGITS | DHN_DRAWZERO, aliveCT, 128 * 255, 128 * 255, 128 * 255);
			else
				DrawHudNumber(m_iNum_csgo, m_rcNumber_csgo, (ScreenWidth) / 2 - 100, bgY + 20, DHN_DRAWZERO, aliveCT, 128 * 255, 128 * 255, 128 * 255);
		}

		if (textWidth_CTAlive > 0)
		{
			if (aliveT >= 10)
				DrawHudNumber(m_iNum_csgo, m_rcNumber_csgo, (ScreenWidth) / 2 + 111 - textWidth_TAlive, bgY + 20, DHN_2DIGITS | DHN_DRAWZERO, aliveT, 128 * 255, 128 * 255, 128 * 255);
			else
			{
				DrawHudNumber(m_iNum_csgo, m_rcNumber_csgo, (ScreenWidth) / 2 + 100 - 19, bgY + 20, DHN_DRAWZERO, aliveT, 128 * 255, 128 * 255, 128 * 255);
			}
		}

		return 1;
	}

	if (bgSprite)
	{
		SPR_Set(bgSprite, 255, 255, 255);
		SPR_DrawHoles(0, bgX, bgY, &bgRect);
	}

	HSPRITE textSprite = gHUD.GetSprite(m_iTextIndex);

	if (textSprite)
	{
		wrect_t textRect = gHUD.GetSpriteRect(m_iTextIndex);

		SPR_Set(textSprite, 128, 128, 128);
		SPR_DrawAdditive(0, (ScreenWidth - (textRect.right - textRect.left)) / 2, bgY + 29, &textRect);
	}

	HSPRITE textSprite_T = gHUD.GetSprite(m_iTTextIndex);

	if (textSprite_T)
	{
		wrect_t textRect = gHUD.GetSpriteRect(m_iTTextIndex);

		SPR_Set(textSprite_T, 128, 128, 128);
		SPR_DrawAdditive(0, (ScreenWidth) / 2 - 50, bgY + 11, &textRect);
	}

	HSPRITE textSprite_CT = gHUD.GetSprite(m_iCTTextIndex);

	if (textSprite_CT)
	{
		wrect_t textRect = gHUD.GetSpriteRect(m_iCTTextIndex);

		SPR_Set(textSprite_CT, 128, 128, 128);
		SPR_DrawAdditive(0, (ScreenWidth) / 2 + 27, bgY + 11, &textRect);
	}

//Caculate HudNumber
	
	if (gHUD.m_iModRunning == MOD_DM)
	{
		int best_player = gHUD.m_Scoreboard.FindBestPlayer();
		scoreCT = g_PlayerExtraInfo[gEngfuncs.GetLocalPlayer()->index].frags;
		scoreT = best_player ? g_PlayerExtraInfo[best_player].frags : 0;
		// DeathMatch：比分 = 击杀数，自杀不扣分（负数一律按 0 显示）
		if( scoreCT < 0 ) scoreCT = 0;
		if( scoreT < 0 ) scoreT = 0;

		roundNumber = scoreMax ? scoreMax : 0;
	}

	if (roundNumber >= 1000)
	{
		int textWidth = GetHudNumberWidth(m_iNum_S, m_rcNumber_Small, DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, roundNumber);

		if (textWidth > 0)
			DrawHudNumber(m_iNum_S, m_rcNumber_Small, (ScreenWidth - textWidth) / 2, bgY + 10, DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, roundNumber, 128, 128, 128);
	}
	else if (roundNumber >= 1000)
	{
		int textWidth = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, roundNumber);

		if (textWidth > 0)
			DrawHudNumber(m_iNum_L, m_rcNumber_Large, (ScreenWidth - textWidth) / 2, bgY + 10, DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, roundNumber, 128, 128, 128);
	}
	else
	{
		int textWidth = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_2DIGITS | DHN_DRAWZERO, roundNumber);

		if (textWidth > 0)
			DrawHudNumber(m_iNum_L, m_rcNumber_Large, (ScreenWidth - textWidth) / 2, bgY + 10, DHN_2DIGITS | DHN_DRAWZERO, roundNumber, 128, 128, 128);
	}

	if (scoreT >= 1000)
	{
		int textWidth_T = GetHudNumberWidth(m_iNum_S, m_rcNumber_Small, DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, scoreT);

		if (textWidth_T > 0)
			DrawHudNumber(m_iNum_S, m_rcNumber_Small, (ScreenWidth) / 2 - 90, bgY + 11, DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, scoreT, 128, 128, 128);
	}
	else if (scoreT >= 100)
	{
		int textWidth_T = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_3DIGITS | DHN_DRAWZERO, scoreT);

		if (textWidth_T > 0)
			DrawHudNumber(m_iNum_L, m_rcNumber_Large, (ScreenWidth) / 2 - 89, bgY + 10, DHN_3DIGITS | DHN_DRAWZERO, scoreT, 128, 128, 128);
	}
	else
	{
		int textWidth_T = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_2DIGITS | DHN_DRAWZERO, scoreT);

		if (textWidth_T > 0)
			DrawHudNumber(m_iNum_L, m_rcNumber_Large, (ScreenWidth) / 2 - 89, bgY + 10, DHN_2DIGITS | DHN_DRAWZERO, scoreT, 128, 128, 128);
	}

	if (scoreCT >= 1000)
	{
		int textWidth_CT = GetHudNumberWidth(m_iNum_S, m_rcNumber_Small, DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, scoreCT);

		if (textWidth_CT > 0)
			DrawHudNumber(m_iNum_S, m_rcNumber_Small, ((ScreenWidth) / 2) + 71 - (textWidth_CT / 2), bgY + 11, DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, scoreCT, 128, 128, 128);
	}
	else if (scoreCT >= 100)
	{
		int textWidth_CT = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_3DIGITS | DHN_2DIGITS | DHN_DRAWZERO, scoreCT);

		if (textWidth_CT > 0)
			DrawHudNumber(m_iNum_L, m_rcNumber_Large, ((ScreenWidth) / 2) + 70 - (textWidth_CT / 2), bgY + 10, DHN_3DIGITS | DHN_DRAWZERO, scoreCT, 128, 128, 128);
	}
	else
	{
		int textWidth_CT = GetHudNumberWidth(m_iNum_L, m_rcNumber_Large, DHN_2DIGITS | DHN_DRAWZERO, scoreCT);

		if (textWidth_CT > 0)
			DrawHudNumber(m_iNum_L, m_rcNumber_Large, ((ScreenWidth) / 2) + 73 - (textWidth_CT / 2), bgY + 10, DHN_2DIGITS | DHN_DRAWZERO, scoreCT, 128, 128, 128);
	}

	if (m_iBGIndex != m_iTeamDeathBG)
	{
		if (textWidth_TAlive > 0)
			DrawHudNumber(m_iNum_S, m_rcNumber_Small, (ScreenWidth) / 2 - 69, bgY + 30, DHN_2DIGITS | DHN_DRAWZERO, aliveT, 128, 128, 128);

		if (textWidth_CTAlive > 0)
			DrawHudNumber(m_iNum_S, m_rcNumber_Small, (ScreenWidth) / 2 + 47, bgY + 30, DHN_2DIGITS | DHN_DRAWZERO, aliveCT, 128, 128, 128);
	}

	return 1;
}

void CHudScoreBoardLegacy::Reset(void)
{
	m_iBGIndex = m_iOriginalBG;
	m_iTextIndex = m_iText_Round;
	m_iTTextIndex = m_iText_TR;
	m_iCTTextIndex = m_iText_CT;

	switch (gHUD.m_iModRunning)
	{
	case MOD_NONE:
	{
		// nothing to change
		break;
	}
	case MOD_TDM:
	{
		m_iBGIndex = m_iTeamDeathBG;
		m_iTextIndex = m_iText_Kill;
		break;
	}
	case MOD_DM:
	{
		m_iBGIndex = m_iTeamDeathBG;
		m_iTextIndex = m_iText_Kill;
		m_iTTextIndex = m_iText_1st;
		m_iCTTextIndex = m_iText_Kill;
		break;
	}
	case MOD_ZB3:
	case MOD_ZB2:
	case MOD_ZB1:
	{
		m_iTTextIndex = m_iText_ZB;
		m_iCTTextIndex = m_iText_HM;
		break;
	}
	case MOD_ZBS:
	{
		// already drawn in zbs/zbs_scoreboard.cpp
		m_iBGIndex = -1;
		break;
	}
	default:
	{
		// shut clang warnings
		break;
	}
	}
}


void CHudScoreBoardLegacy::BuildHudNumberRect(int moe, wrect_t *prc, int w, int h, int xOffset, int yOffset)
{
	wrect_t rc = gHUD.GetSpriteRect(moe);
	int x = rc.left;
	int y = rc.top;

	for (int i = 0; i < 10; i++)
	{
		prc[i].left = x;
		prc[i].top = 0;
		prc[i].right = prc[i].left + w + xOffset;
		prc[i].bottom = h + yOffset;

		x += w;
		y += h;
	}
}

// 比分数字：优先用 gfx/vgui/number/*.tga，缺资源时回退 spr
static void SB_DrawTgaDigit( int moe, int digit, wrect_t *prc, int x, int y, int r, int g, int b )
{
	// 只有新 HUD（android_hud=1）才吃 tga 数字，关闭后回落到 1.6 的 spr 数字
	if( gHUD.m_androidhud && gHUD.m_androidhud->value && digit >= 0 && digit <= 9 && gHUD.m_texTgaDigit[digit] && gHUD.m_texTgaDigit[digit]->valid() )
	{
		// 统一用第 0 格的尺寸，保证所有数字同一大小（不再逐位取 rect 导致大小不一）
		int w = prc[0].right - prc[0].left;
		int h = prc[0].bottom - prc[0].top;
		if( w > 0 && h > 0 )
		{
			gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
			gEngfuncs.pTriAPI->Color4ub( r, g, b, 255 );
			gHUD.m_texTgaDigit[digit]->Bind();
			DrawUtils::Draw2DQuadScaled( x, y, x + w, y + h );
			gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
			return;
		}
	}

	SPR_Set( gHUD.GetSprite( moe ), r, g, b );
	SPR_DrawAdditive( 0, x, y, &prc[digit] );
}

int CHudScoreBoardLegacy::DrawHudNumber(int moe, wrect_t *prc, int x, int y, int iFlags, int iNumber, int r, int g, int b)
{
	int iWidth = prc[0].right - prc[0].left;
	int k;
	wrect_t rc;

	if (iNumber >= 10000)
	{
		k = iNumber / 10000;
		SB_DrawTgaDigit(moe, k, prc, x, y, r, g, b);
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS))
	{
		if (iFlags & DHN_DRAWZERO)
		{
			SB_DrawTgaDigit(moe, 0, prc, x, y, r, g, b);
		}

		x += iWidth;
	}

	if (iNumber >= 1000)
	{
		k = (iNumber % 10000) / 1000;
		SB_DrawTgaDigit(moe, k, prc, x, y, r, g, b);
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS | DHN_4DIGITS))
	{
		if (iFlags & DHN_DRAWZERO)
		{
			SB_DrawTgaDigit(moe, 0, prc, x, y, r, g, b);
		}

		x += iWidth;
	}

	if (iNumber >= 100)
	{
		k = (iNumber % 1000) / 100;
		SB_DrawTgaDigit(moe, k, prc, x, y, r, g, b);
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS))
	{
		if (iFlags & DHN_DRAWZERO)
		{
			SB_DrawTgaDigit(moe, 0, prc, x, y, r, g, b);
		}

		x += iWidth;
	}

	if (iNumber >= 10)
	{
		k = (iNumber % 100) / 10;
		rc = prc[k];
		SPR_Set(gHUD.GetSprite(moe), r, g, b);
		SPR_DrawAdditive(0, x, y, &rc);
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS))
	{
		if (iFlags & DHN_DRAWZERO)
		{
			SB_DrawTgaDigit(moe, 0, prc, x, y, r, g, b);
		}

		x += iWidth;
	}

	k = iNumber % 10;
	SB_DrawTgaDigit(moe, k, prc, x, y, r, g, b);
	x += iWidth;

	return x;
}

int CHudScoreBoardLegacy::GetHudNumberWidth(int moe, wrect_t *prc, int iFlags, int iNumber)
{
	int iWidth = prc[0].right - prc[0].left;
	int k;
	wrect_t rc;
	int x = 0;

	if (iNumber >= 10000)
	{
		k = iNumber / 10000;
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS))
		x += iWidth;

	if (iNumber >= 1000)
	{
		k = (iNumber % 10000) / 1000;
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS | DHN_4DIGITS))
		x += iWidth;

	if (iNumber >= 100)
	{
		k = (iNumber % 1000) / 100;
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS))
		x += iWidth;

	if (iNumber >= 10)
	{
		k = (iNumber % 100) / 10;
		rc = prc[k];
		x += iWidth;
	}
	else if (iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS))
		x += iWidth;

	k = iNumber % 10;
	x += iWidth;

	return x;
}
