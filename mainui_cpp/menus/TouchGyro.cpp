/*
TouchGyro.cpp - Gyroscope options page (ported from Xash3D-FWGS touch menu)

All controls are self drawn: the packaged build carries no gfx/shell
checkbox/slider art, so stock CMenuCheckBox would be invisible.

cvars live in the client dll (cl_dll/gyro.cpp).
*/

#include "Framework.h"
#include "Bitmap.h"
#include "PicButton.h"
#include "Slider.h"

#define ART_BANNER "gfx/shell/head_gyro"

/*
=================
CGyroToggle -- self drawn checkbox row
=================
*/
class CGyroToggle : public CMenuBaseItem
{
public:
	const char *pszCvar;
	bool bDown;

	CGyroToggle() : pszCvar( NULL ), bDown( false ) {}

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
			else if( !inRect && bDown )
			{
				bDown = false;
			}
		}
		else
		{
			bDown = false;
		}

		return inRect;
	}
};

/*
=================
CGyroLabel -- plain text row
=================
*/
class CGyroLabel : public CMenuBaseItem
{
public:
	void Draw() override
	{
		UI_DrawString( font, m_scPos.x, m_scPos.y, m_scSize.w, m_scSize.h,
			szName, colorBase, m_scChSize, QM_LEFT,
			ETF_SHADOW | ETF_NOSIZELIMIT | ETF_FORCECOL );
	}
};

/*
=================
CMenuTouchGyro
=================
*/
static class CMenuTouchGyro : public CMenuFramework
{
private:
	void _Init();
	void _VidInit();

	float saved[7];

public:
	CMenuTouchGyro() : CMenuFramework( "CMenuTouchGyro" ) {}

	void SaveAndPopMenu();
	void Cancel();

	CGyroToggle	enable;

	CGyroLabel	sensTitle;
	CGyroLabel	deadTitle;

	CMenuSlider	pitch;
	CGyroToggle	pitchInv;
	CMenuSlider	yaw;
	CGyroToggle	yawInv;
	CMenuSlider	roll;
	CGyroToggle	rollInv;

	CMenuSlider	deadPitch;
	CMenuSlider	deadYaw;
	CMenuSlider	deadRoll;
} uiTouchGyro;

void CMenuTouchGyro::SaveAndPopMenu()
{
	pitch.WriteCvar();
	yaw.WriteCvar();
	roll.WriteCvar();
	deadPitch.WriteCvar();
	deadYaw.WriteCvar();
	deadRoll.WriteCvar();

	CMenuFramework::SaveAndPopMenu();
}

void CMenuTouchGyro::Cancel()
{
	const char *names[7] =
	{
		"gyro_enable", "gyro_pitch_invert", "gyro_yaw_invert", "gyro_roll_invert",
		"gyro_pitch", "gyro_yaw", "gyro_roll"
	};
	float values[7] =
	{
		saved[0], saved[1], saved[2], saved[3], saved[4], saved[5], saved[6]
	};

	for( int i = 0; i < 7; i++ )
		EngFuncs::CvarSetValue( names[i], values[i] );

	Hide();
}

void CMenuTouchGyro::_Init()
{
	banner.SetPicture( ART_BANNER );

	enable.SetCvar( "gyro_enable", "Enable built-in gyroscope", "Aim with the device gyroscope" );
	enable.SetCharSize( QM_SMALLFONT );

	sensTitle.SetNameAndStatus( "Sensitivity", "" );
	sensTitle.SetCharSize( QM_SMALLFONT );

	deadTitle.SetNameAndStatus( "Deadzone", "" );
	deadTitle.SetCharSize( QM_SMALLFONT );

	pitch.SetNameAndStatus( "Pitch sensitivity", "Gyro sensitivity: pitch" );
	pitch.Setup( 0.0f, 3.0f, 0.05f );
	pitch.LinkCvar( "gyro_pitch" );

	pitchInv.SetCvar( "gyro_pitch_invert", "Invert", "Invert pitch axis" );
	pitchInv.SetCharSize( QM_SMALLFONT );

	yaw.SetNameAndStatus( "Yaw", "Gyro sensitivity: yaw" );
	yaw.Setup( 0.0f, 3.0f, 0.05f );
	yaw.LinkCvar( "gyro_yaw" );

	yawInv.SetCvar( "gyro_yaw_invert", "Invert", "Invert yaw axis" );
	yawInv.SetCharSize( QM_SMALLFONT );

	roll.SetNameAndStatus( "Roll", "Gyro sensitivity: roll" );
	roll.Setup( 0.0f, 3.0f, 0.05f );
	roll.LinkCvar( "gyro_roll" );

	rollInv.SetCvar( "gyro_roll_invert", "Invert", "Invert roll axis" );
	rollInv.SetCharSize( QM_SMALLFONT );

	deadPitch.SetNameAndStatus( "Pitch sensitivity", "Pitch deadzone (deg/s)" );
	deadPitch.Setup( 0.0f, 10.0f, 0.1f );
	deadPitch.LinkCvar( "gyro_pitch_deadzone" );

	deadYaw.SetNameAndStatus( "Yaw", "Yaw deadzone (deg/s)" );
	deadYaw.Setup( 0.0f, 10.0f, 0.1f );
	deadYaw.LinkCvar( "gyro_yaw_deadzone" );

	deadRoll.SetNameAndStatus( "Roll", "Roll deadzone (deg/s)" );
	deadRoll.Setup( 0.0f, 10.0f, 0.1f );
	deadRoll.LinkCvar( "gyro_roll_deadzone" );

	AddItem( background );
	AddItem( banner );

	AddItem( enable );
	AddItem( sensTitle );
	AddItem( deadTitle );

	AddItem( pitch );
	AddItem( pitchInv );
	AddItem( yaw );
	AddItem( yawInv );
	AddItem( roll );
	AddItem( rollInv );

	AddItem( deadPitch );
	AddItem( deadYaw );
	AddItem( deadRoll );

	CMenuPicButton *done = AddButton( "Done", "Save gyroscope settings", PC_DONE,
		VoidCb( &CMenuTouchGyro::SaveAndPopMenu ) );
	done->SetCoord( 52, 190 );

	CMenuPicButton *cancel = AddButton( "Cancel", "Discard changes", PC_CANCEL, VoidCb( &CMenuTouchGyro::Cancel ) );
	cancel->SetCoord( 170, 190 );
}

void CMenuTouchGyro::_VidInit()
{
	enable.SetRect( 72, 250, 400, 30 );

	/* sensitivity block sits further right, deadzone block follows it */
	sensTitle.SetRect( 112, 312, 200, 22 );
	deadTitle.SetRect( 480, 312, 220, 22 );

	pitch.SetRect( 112, 384, 210, 24 );
	pitchInv.SetRect( 340, 380, 90, 30 );
	yaw.SetRect( 112, 456, 210, 24 );
	yawInv.SetRect( 340, 452, 90, 30 );
	roll.SetRect( 112, 528, 210, 24 );
	rollInv.SetRect( 340, 524, 90, 30 );

	deadPitch.SetRect( 480, 384, 220, 24 );
	deadYaw.SetRect( 480, 456, 220, 24 );
	deadRoll.SetRect( 480, 528, 220, 24 );

	/* remember values so Cancel can put them back */
	saved[0] = EngFuncs::GetCvarFloat( "gyro_enable" );
	saved[1] = EngFuncs::GetCvarFloat( "gyro_pitch_invert" );
	saved[2] = EngFuncs::GetCvarFloat( "gyro_yaw_invert" );
	saved[3] = EngFuncs::GetCvarFloat( "gyro_roll_invert" );
	saved[4] = EngFuncs::GetCvarFloat( "gyro_pitch" );
	saved[5] = EngFuncs::GetCvarFloat( "gyro_yaw" );
	saved[6] = EngFuncs::GetCvarFloat( "gyro_roll" );
}

void UI_TouchGyro_Precache()
{
	EngFuncs::PIC_Load( ART_BANNER );
}

void UI_TouchGyro_Menu()
{
	uiTouchGyro.Show();
}

ADD_MENU( menu_touchgyro, UI_TouchGyro_Precache, UI_TouchGyro_Menu );
