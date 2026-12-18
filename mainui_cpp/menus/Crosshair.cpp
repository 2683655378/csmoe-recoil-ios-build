/*
Crosshair.cpp -- separate crosshair settings page (official settings, own sidebar button)
*/

#include "Framework.h"
#include "Bitmap.h"
#include "PicButton.h"
#include "CheckBox.h"
#include "SpinControl.h"
#include "Slider.h"
#include "StringArrayModel.h"

#define ART_BANNER		"gfx/shell/head_customize"
#define ART_XHAIR		"gfx/shell/head_crosshair"

static byte g_iCrosshairAvailColors[6][3] =
{
	{ 0,   0,   0   },
	{ 50,  250, 50  },
	{ 250, 50,  50  },
	{ 50,  50,  250 },
	{ 250, 250, 50  },
	{ 50,  250, 250 },
};

static const char *g_szCrosshairAvailSizes[] =
{
	"Auto", "Small", "Medium", "Large"
};

static const char *g_szCrosshairAvailColors[] =
{
	"Green", "Red", "Blue", "Yellow", "Ltblue"
};

static const char *g_szCrosshairTypes[5] =
{
	"Cross", "Cross + Dot", "Circle", "Combo", "Dot only"
};

void UI_CrosshairEnhanced_Menu( void );
void UI_CrosshairEnhanced_Precache( void );

static class CMenuCrosshair : public CMenuFramework
{
private:
	void _Init() override;

public:
	CMenuCrosshair() : CMenuFramework( "CMenuCrosshair" ) { }

	void SaveAndPopMenu() override;

	class CMenuCrosshairPreview : public CMenuBaseItem
	{
	public:
		virtual void Draw();
		int r, g, b;
		HIMAGE hWhite;
	} crosshairView;

	CMenuSpinControl	crosshairSize;
	CMenuSpinControl	crosshairColor;
	CMenuSpinControl	crosshairType;
	CMenuCheckBox		crosshairTranslucent;
	class CMenuXhairSwitch : public CMenuBaseItem
	{
	public:
		bool bDown;
		bool bPendingOpen;

		CMenuXhairSwitch() : bDown( false ), bPendingOpen( false ) {}

		bool IsOn() { return EngFuncs::GetCvarFloat( "xhair_enable" ) > 0.0f; }
		void SetOn( bool on ) { EngFuncs::CvarSetValue( "xhair_enable", on ? 1.0f : 0.0f ); }

		void Draw() override
		{
			int box = 22;
			UI_FillRect( m_scPos, Size( box, box ), PackRGBA( 20, 20, 20, 220 ) );
			UI_DrawRectangle( m_scPos, Size( box, box ), uiInputFgColor );

			if( IsOn() )
				UI_FillRect( Point( m_scPos.x + 5, m_scPos.y + 5 ), Size( box - 10, box - 10 ), PackRGBA( 255, 190, 60, 255 ) );

			UI_DrawString( font, m_scPos.x + box + 10, m_scPos.y, m_scSize.w - box - 10, box,
				"Enhanced Crosshair", colorBase, m_scChSize, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );
		}

		void Toggle()
		{
			SetOn( !IsOn() );
			if( IsOn() ) UI_CrosshairEnhanced_Menu();
		}

		// switch flips right away, but the panel is opened on release:
		// opening it while the finger is still down would make the release
		// land on the new page and close it again
		void OnPress()
		{
			Toggle();
			bPendingOpen = IsOn();
		}

		const char *Key( int key, int down ) override
		{
			switch( key )
			{
			case K_MOUSE1:
			case K_AUX1:
			case K_ENTER:
			case K_KP_ENTER:
				if( down )
				{
					if( !bDown )
					{
						bDown = true;
						OnPress();
					}
				}
				else
				{
					bDown = false;
					if( bPendingOpen )
					{
						bPendingOpen = false;
						UI_CrosshairEnhanced_Menu();
					}
				}
				return uiSoundGlow;
			}

			return 0;
		}

		bool MouseMove( int x, int y ) override
		{
			bool inRect = ( x >= m_scPos.x && x < m_scPos.x + m_scSize.w &&
				y >= m_scPos.y && y < m_scPos.y + m_scSize.h );

			if( g_bCursorDown )
			{
				if( inRect && !bDown )
				{
					bDown = true;
					OnPress();
				}
			}
			else
			{
				if( bDown )
				{
					bDown = false;
					if( bPendingOpen )
					{
						bPendingOpen = false;
						UI_CrosshairEnhanced_Menu();
					}
				}
			}

			return inRect;
		}
	} enhancedXhair;
} uiCrosshair;

/*
=================
CXhairToggle -- self drawn checkbox row (no gfx/shell pictures needed)
=================
*/
class CXhairToggle : public CMenuBaseItem
{
public:
	const char *pszCvar;
	bool bDown;

	CXhairToggle() : pszCvar( NULL ), bDown( false ) {}

	void SetCvar( const char *name, const char *label, const char *status )
	{
		pszCvar = name;
		SetNameAndStatus( label, status );
	}

	bool IsOn() { return pszCvar && EngFuncs::GetCvarFloat( pszCvar ) > 0.0f; }

	void Toggle()
	{
		if( !pszCvar ) return;
		EngFuncs::CvarSetValue( pszCvar, IsOn() ? 0.0f : 1.0f );
	}

	void Draw() override
	{
		int box = 22;
		UI_FillRect( m_scPos, Size( box, box ), PackRGBA( 20, 20, 20, 220 ) );
		UI_DrawRectangle( m_scPos, Size( box, box ), uiInputFgColor );

		if( IsOn() )
			UI_FillRect( Point( m_scPos.x + 5, m_scPos.y + 5 ), Size( box - 10, box - 10 ), PackRGBA( 255, 190, 60, 255 ) );

		UI_DrawString( font, m_scPos.x + box + 10, m_scPos.y, m_scSize.w - box - 10, box,
			szName, colorBase, m_scChSize, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );
	}

	const char *Key( int key, int down ) override
	{
		switch( key )
		{
		case K_MOUSE1:
		case K_AUX1:
		case K_ENTER:
		case K_KP_ENTER:
			if( down )
			{
				if( !bDown )
				{
					bDown = true;
					Toggle();
				}
			}
			else
			{
				bDown = false;
			}
			return uiSoundGlow;
		}

		return 0;
	}

	bool MouseMove( int x, int y ) override
	{
		bool inRect = ( x >= m_scPos.x && x < m_scPos.x + m_scSize.w &&
			y >= m_scPos.y && y < m_scPos.y + m_scSize.h );

		if( g_bCursorDown )
		{
			if( inRect && !bDown )
			{
				bDown = true;
				Toggle();
			}
		}
		else bDown = false;

		return inRect;
	}
};

static class CMenuCrosshairEnhanced : public CMenuFramework
{
private:
	void _Init() override;

public:
	CMenuCrosshairEnhanced() : CMenuFramework( "CMenuCrosshairEnhanced" ) { }

	void Show() override;
	void Cancel();
	void SaveAndPopMenu() override;
	void SyncColor();

	// preview of the shaped crosshair
	class CXhairView : public CMenuBaseItem
	{
	public:
		void Draw() override;
		CMenuCrosshairEnhanced *owner;
	} view;

	CMenuSlider	colR;
	CMenuSlider	colG;
	CMenuSlider	colB;
	CMenuSlider	colA;

	CMenuSlider	gap;
	CMenuSlider	pad;
	CMenuSlider	size;
	CMenuSlider	thick;
	CMenuSlider	dscale;

	CXhairToggle	dynMove;
	CXhairToggle	gapWeapon;
	CXhairToggle	dot;
	CXhairToggle	additive;
	CXhairToggle	tshape;

	char savedColor[64];
	float savedGap, savedPad, savedSize, savedThick, savedScale;
} uiCrosshairEnhanced;

void CMenuCrosshair::CMenuCrosshairPreview::Draw()
{

	UI_DrawPic(m_scPos, m_scSize, 0x00FFFFFF, "gfx/vgui/crosshair" );


	int l;
	switch( (int)uiCrosshair.crosshairSize.GetCurrentValue() )
	{
	case 1:
		l = 10;
		break;
	case 2:
		l = 20;
		break;
	case 3:
		l = 30;
		break;
	case 0:
		if( ScreenWidth < 640 )
			l = 30;
		else if( ScreenWidth < 1024 )
			l = 20;
		else l = 10;
	}

	bool bDrawPoint = false;
	bool bDrawCircle = false;
	bool bDrawCross = false;

	switch ((int)uiCrosshair.crosshairType.GetCurrentValue())
	{
	case 1:
	{
		bDrawPoint = true;
		bDrawCross = true;
		break;
	}

	case 2:
	{
		bDrawPoint = true;
		bDrawCircle = true;
		break;
	}

	case 3:
	{
		bDrawPoint = true;
		bDrawCircle = true;
		bDrawCross = true;
		break;
	}

	case 4:
	{
		bDrawPoint = true;
		break;
	}

	default:
	{
		bDrawCross = true;
		break;
	}
	}

	l *= ScreenHeight / 768.0f;

	int x = m_scPos.x, // xpos
		y = m_scPos.y, // ypos
		w = m_scSize.w, // width
		h = m_scSize.h, // height
		// delta distance
		d = (m_scSize.w / 2 - l) * 0.5,
		// alpha
		a = 180,
		// red
		r = g_iCrosshairAvailColors[(int)uiCrosshair.crosshairColor.GetCurrentValue()+1][0],
		// green
		g = g_iCrosshairAvailColors[(int)uiCrosshair.crosshairColor.GetCurrentValue()+1][1],
		// blue
		b = g_iCrosshairAvailColors[(int)uiCrosshair.crosshairColor.GetCurrentValue()+1][2];

	bool additive = uiCrosshair.crosshairTranslucent.bChecked;

	if (bDrawCircle)
	{
		int radius = d + (l / 2);
		int count = radius * 6;

		if (additive)
		{
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			for (int i = 0; i < count; i++)
				EngFuncs::PIC_DrawTrans(x + w / 2 + radius * cos(2 * M_PI / count * i), y + h / 2 + radius * sin(2 * M_PI / count * i), 1, 1);
		}
		else
		{
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			for (int i = 0; i < count; i++)
				EngFuncs::PIC_DrawAdditive(x + w / 2 + radius * cos(2 * M_PI / count * i), y + h / 2 + radius * sin(2 * M_PI / count * i), 1, 1);
		}
	}

	if (bDrawPoint)
	{
		if (additive)
		{
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawTrans(x + w / 2 - 1, y + h / 2 - 1, 3, 3);
		}
		else
		{
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawAdditive(x + w / 2 - 1, y + h / 2 - 1, 3, 3);
		}
	}

	if (bDrawCross)
	{
		if (additive)
		{
			// verical
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawTrans(x + w / 2, y + d, 1, l);

			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawTrans(x + w / 2, y + h / 2 + d, 1, l);

			// horizontal
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawTrans(x + d, y + h / 2, l, 1);

			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawTrans(x + w / 2 + d, y + h / 2, l, 1);
		}
		else
		{
			// verical
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawAdditive(x + w / 2, y + d, 1, l);

			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawAdditive(x + w / 2, y + h / 2 + d, 1, l);

			// horizontal
			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawAdditive(x + d, y + h / 2, l, 1);

			EngFuncs::PIC_Set(hWhite, r, g, b, a);
			EngFuncs::PIC_DrawAdditive(x + w / 2 + d, y + h / 2, l, 1);
		}
	}
}


/*

/*
=================
CMenuCrosshair::SaveAndPopMenu
=================
*/
void CMenuCrosshair::SaveAndPopMenu( void )
{
	char curColor[CS_SIZE];
	int i = uiCrosshair.crosshairColor.GetCurrentValue() + 1;
	snprintf( curColor, CS_SIZE, "%i %i %i",
			  g_iCrosshairAvailColors[i][0],
			  g_iCrosshairAvailColors[i][1],
			  g_iCrosshairAvailColors[i][2]);
	EngFuncs::CvarSetString( "cl_crosshair_color", curColor );
	uiCrosshair.crosshairSize.WriteCvar();
	uiCrosshair.crosshairType.WriteCvar();
	uiCrosshair.crosshairTranslucent.WriteCvar();

	Hide();
}

/*
=================
CMenuCrosshair::_Init
=================
*/
void CMenuCrosshair::_Init( void )
{
	banner.SetPicture( ART_XHAIR );

	crosshairView.SetRect( 72, 350, 200, 200 );
	crosshairView.SetNameAndStatus( "Crosshair preview", "Use dynamic crosshair" );
	crosshairView.hWhite = EngFuncs::PIC_Load("*white");

	static CStringArrayModel modelSizes( g_szCrosshairAvailSizes, ARRAYSIZE( g_szCrosshairAvailSizes ));
	crosshairSize.SetRect( 380, 300, 300, 26 );
	crosshairSize.SetNameAndStatus( "Crosshair Size", "Set crosshair size" );
	crosshairSize.Setup(&modelSizes);
	crosshairSize.LinkCvar("cl_crosshair_size", CMenuEditable::CVAR_STRING);

	static CStringArrayModel modelColors( g_szCrosshairAvailColors, ARRAYSIZE( g_szCrosshairAvailColors ));
	crosshairColor.SetRect( 380, 380, 300, 26 );
	crosshairColor.SetNameAndStatus( "Crosshair Color", "Set crosshair color" );
	crosshairColor.Setup(&modelColors);

	static CStringArrayModel modelTypes(g_szCrosshairTypes, ARRAYSIZE(g_szCrosshairTypes));
	crosshairType.SetRect( 380, 460, 300, 26 );
	crosshairType.SetNameAndStatus("Crosshair Shape", "Set crosshair shape");
	crosshairType.Setup(&modelTypes);
	crosshairType.LinkCvar("cl_crosshair_type", CMenuEditable::CVAR_VALUE);

	crosshairTranslucent.SetCoord( 380, 540 );
	crosshairTranslucent.SetNameAndStatus( "Translucent crosshair", "Render crosshair with additive blending" );
	crosshairTranslucent.LinkCvar( "cl_crosshair_translucent" );

	AddItem( background );
	AddItem( banner );

	enhancedXhair.SetRect( 72, 222, 340, 36 );
	enhancedXhair.SetCharSize( QM_SMALLFONT );

	AddItem( enhancedXhair );

	CMenuPicButton *done = AddButton( "Done", "Save crosshair settings and go back", PC_DONE, VoidCb( &CMenuCrosshair::SaveAndPopMenu ) );
	done->SetCoord( 72, 285 );

	AddItem( crosshairView );
	AddItem( crosshairSize );
	AddItem( crosshairColor );
	AddItem( crosshairType );
	AddItem( crosshairTranslucent );
}

/*
=================
UI_Crosshair_Precache
=================
*/
void UI_Crosshair_Precache( void )
{
	EngFuncs::PIC_Load( ART_BANNER );
}

/*
=================
UI_CrosshairEnhanced_Menu
=================
*/
void UI_CrosshairEnhanced_Precache( void )
{
	EngFuncs::PIC_Load( ART_BANNER );
}

void UI_CrosshairEnhanced_Menu( void )
{
	uiCrosshairEnhanced.Show();
}

/*
=================
UI_Crosshair_Menu
=================
*/
void UI_Crosshair_Menu( void )
{
	uiCrosshair.Show();

	char curColor[CS_SIZE];
	int rgb[3];
	strncpy( curColor, EngFuncs::GetCvarString("cl_crosshair_color"), CS_SIZE);
	sscanf( curColor, "%d %d %d", rgb, rgb + 1, rgb + 2 );

	int i;
	for( i = 1; i < 6; i++)
	{
		if( rgb[0] == g_iCrosshairAvailColors[i][0] &&
			rgb[1] == g_iCrosshairAvailColors[i][1] &&
			rgb[2] == g_iCrosshairAvailColors[i][2] )
			break;
	}

	if( i == 6 )
	{
		g_iCrosshairAvailColors[0][0] = rgb[0];
		g_iCrosshairAvailColors[0][1] = rgb[1];
		g_iCrosshairAvailColors[0][2] = rgb[2];
		uiCrosshair.crosshairColor.SetCurrentValue(curColor);
	}
	else
		uiCrosshair.crosshairColor.SetCurrentValue(i-1);
}


/*
=================
Enhanced crosshair page -- xhair_* cvars (spray rendered by cl_dll)
=================
*/
void CMenuCrosshairEnhanced::SyncColor()
{
	char buf[64];
	snprintf( buf, sizeof( buf ), "%d %d %d %d",
		(int)colR.GetCurrentValue(), (int)colG.GetCurrentValue(),
		(int)colB.GetCurrentValue(), (int)colA.GetCurrentValue() );
	EngFuncs::CvarSetString( "xhair_color", buf );
}

void CMenuCrosshairEnhanced::Show()
{
	BaseClass::Show();

	const char *colorStr = EngFuncs::GetCvarString( "xhair_color" );
	Q_strncpy( savedColor, colorStr ? colorStr : "", sizeof( savedColor ));
	savedGap = gap.GetCurrentValue();
	savedPad = pad.GetCurrentValue();
	savedSize = size.GetCurrentValue();
	savedThick = thick.GetCurrentValue();
	savedScale = dscale.GetCurrentValue();
}

void CMenuCrosshairEnhanced::Cancel()
{
	EngFuncs::CvarSetString( "xhair_color", savedColor );
	EngFuncs::CvarSetValue( "xhair_gap", savedGap );
	EngFuncs::CvarSetValue( "xhair_pad", savedPad );
	EngFuncs::CvarSetValue( "xhair_size", savedSize );
	EngFuncs::CvarSetValue( "xhair_thick", savedThick );
	EngFuncs::CvarSetValue( "xhair_dynamic_scale", savedScale );

	Hide();
}

void CMenuCrosshairEnhanced::SaveAndPopMenu()
{
	SyncColor();
	gap.WriteCvar();
	pad.WriteCvar();
	size.WriteCvar();
	thick.WriteCvar();
	dscale.WriteCvar();

	Hide();
}

/*
=================
CMenuCrosshairEnhanced::CXhairView::Draw
=================
*/
void CMenuCrosshairEnhanced::CXhairView::Draw()
{
	if( !owner ) return;

	UI_DrawString( font, m_scPos.x, m_scPos.y - m_scChSize * 1.6f, m_scSize.w, m_scChSize,
		"Crosshair Appearance", colorBase, m_scChSize, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );

	UI_FillRect( m_scPos, m_scSize, PackRGBA( 34, 40, 46, 255 ) );
	UI_DrawRectangle( m_scPos, m_scSize, uiInputFgColor );

	int gapv = (int)owner->gap.GetCurrentValue();
	int lenv = (int)owner->size.GetCurrentValue() * 3 + 6;
	int thickv = (int)owner->thick.GetCurrentValue();
	int r = (int)owner->colR.GetCurrentValue();
	int g = (int)owner->colG.GetCurrentValue();
	int b = (int)owner->colB.GetCurrentValue();
	int a = (int)owner->colA.GetCurrentValue();

	if( thickv < 1 ) thickv = 1;

	/* exact centre of the box; every line is symmetric around it */
	int cx = m_scPos.x + m_scSize.w / 2;
	int cy = m_scPos.y + m_scSize.h / 2;
	int half = thickv / 2;
	uint color = PackRGBA( r, g, b, a );

	// left / right arms
	UI_FillRect( Point( cx - gapv - lenv, cy - half ), Size( lenv, thickv ), color );
	UI_FillRect( Point( cx + gapv, cy - half ), Size( lenv, thickv ), color );

	// top / bottom arms (T-shape drops the top one)
	if( !owner->tshape.IsOn() )
		UI_FillRect( Point( cx - half, cy - gapv - lenv ), Size( thickv, lenv ), color );
	UI_FillRect( Point( cx - half, cy + gapv ), Size( thickv, lenv ), color );

	if( owner->dot.IsOn() )
		UI_FillRect( Point( cx - 2, cy - 2 ), Size( 4, 4 ), color );
}

void CMenuCrosshairEnhanced::_Init( void )
{
	banner.SetPicture( ART_XHAIR );

	AddItem( background );
	AddItem( banner );

	view.owner = this;
	view.SetRect( 600, 250, 220, 220 );

	char cr[64];
	const char *colorStr = EngFuncs::GetCvarString( "xhair_color" );
	Q_strncpy( cr, colorStr ? colorStr : "0 255 0 220", sizeof( cr ));

	int r0 = 0, g0 = 255, b0 = 0, a0 = 220;
	sscanf( cr, "%d %d %d %d", &r0, &g0, &b0, &a0 );

	// left column: colour sliders
	colR.SetNameAndStatus( "Red", "Crosshair red" );
	colR.Setup( 0.0f, 255.0f, 1.0f );
	colR.SetRect( 108, 300, 200, 24 );
	colR.SetCurrentValue( (float)r0 );

	colG.SetNameAndStatus( "Green", "Crosshair green" );
	colG.Setup( 0.0f, 255.0f, 1.0f );
	colG.SetRect( 108, 364, 200, 24 );
	colG.SetCurrentValue( (float)g0 );

	colB.SetNameAndStatus( "Blue", "Crosshair blue" );
	colB.Setup( 0.0f, 255.0f, 1.0f );
	colB.SetRect( 108, 428, 200, 24 );
	colB.SetCurrentValue( (float)b0 );

	colA.SetNameAndStatus( "Alpha", "Crosshair opacity" );
	colA.Setup( 0.0f, 255.0f, 1.0f );
	colA.SetRect( 108, 492, 200, 24 );
	colA.SetCurrentValue( (float)a0 );

	colR.onChanged = VoidCb( &CMenuCrosshairEnhanced::SyncColor );
	colG.onChanged = VoidCb( &CMenuCrosshairEnhanced::SyncColor );
	colB.onChanged = VoidCb( &CMenuCrosshairEnhanced::SyncColor );
	colA.onChanged = VoidCb( &CMenuCrosshairEnhanced::SyncColor );

	// right column: shape sliders
	gap.SetNameAndStatus( "Gap", "Crosshair line gap" );
	gap.Setup( 0.0f, 15.0f, 1.0f );
	gap.LinkCvar( "xhair_gap" );
	gap.SetRect( 336, 300, 200, 24 );

	pad.SetNameAndStatus( "Outline width", "Outline width outside the lines" );
	pad.Setup( 0.0f, 10.0f, 1.0f );
	pad.LinkCvar( "xhair_pad" );
	pad.SetRect( 336, 364, 200, 24 );

	size.SetNameAndStatus( "Size", "Crosshair line length" );
	size.Setup( 1.0f, 20.0f, 1.0f );
	size.LinkCvar( "xhair_size" );
	size.SetRect( 336, 428, 200, 24 );

	thick.SetNameAndStatus( "Thickness", "Crosshair line thickness" );
	thick.Setup( 1.0f, 10.0f, 1.0f );
	thick.LinkCvar( "xhair_thick" );
	thick.SetRect( 336, 492, 200, 24 );

	dscale.SetNameAndStatus( "Dynamic scaling", "Weapon accuracy effect on crosshair gap" );
	dscale.Setup( 0.0f, 2.0f, 0.05f );
	dscale.LinkCvar( "xhair_dynamic_scale" );
	dscale.SetRect( 336, 556, 200, 24 );

	// bottom toggles
	dynMove.SetCvar( "xhair_dynamic_move", "Dynamic on movement", "Gap changes with movement" );
	dynMove.SetRect( 108, 606, 320, 30 );
	dynMove.SetCharSize( QM_SMALLFONT );

	gapWeapon.SetCvar( "xhair_gap_useweaponvalue", "Use weapon gap value", "Use per-weapon gap while firing" );
	gapWeapon.SetRect( 108, 648, 240, 30 );
	gapWeapon.SetCharSize( QM_SMALLFONT );

	dot.SetCvar( "xhair_dot", "Dot", "Draw center dot" );
	dot.SetRect( 376, 648, 200, 30 );
	dot.SetCharSize( QM_SMALLFONT );

	additive.SetCvar( "xhair_additive", "Additive", "Additive blending" );
	additive.SetRect( 108, 690, 240, 30 );
	additive.SetCharSize( QM_SMALLFONT );

	tshape.SetCvar( "xhair_t", "T Shape", "Skip top line" );
	tshape.SetRect( 376, 690, 200, 30 );
	tshape.SetCharSize( QM_SMALLFONT );

	AddItem( view );
	AddItem( colR );
	AddItem( colG );
	AddItem( colB );
	AddItem( colA );
	AddItem( gap );
	AddItem( pad );
	AddItem( size );
	AddItem( thick );
	AddItem( dscale );
	AddItem( dynMove );
	AddItem( gapWeapon );
	AddItem( dot );
	AddItem( additive );
	AddItem( tshape );

	CMenuPicButton *cancel = AddButton( "Cancel", "Discard changes", PC_CANCEL, VoidCb( &CMenuCrosshairEnhanced::Cancel ) );
	cancel->SetCoord( 52, 186 );

	CMenuPicButton *done = AddButton( "Done", "Save enhanced crosshair settings", PC_DONE, VoidCb( &CMenuCrosshairEnhanced::SaveAndPopMenu ) );
	done->SetCoord( 170, 186 );
}

ADD_MENU( menu_crosshairenhanced, UI_CrosshairEnhanced_Precache, UI_CrosshairEnhanced_Menu );

ADD_MENU( menu_crosshair, UI_Crosshair_Precache, UI_Crosshair_Menu );
