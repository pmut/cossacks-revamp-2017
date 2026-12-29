//=========================================================================//
//                    Strength of the computer players                     //
//=========================================================================//
//Two things decide how strong a computer player is allowed to be:
//
//  the slider      50 to 150 percent, for all of them (key Y in the game)
//  the adjustment  can be switched off: whoever is far ahead of the human
//                  players holds back, whoever is far behind does his best.
//                  Computer players without human enemies are not adjusted.
//
//What the level changes: how fast units are trained, how many peasants and
//ferries there are, how long the pauses between the waves are, and below 100
//also how large the army may become compared to the strongest enemy. The
//general plans as cleverly as always.
//
//The level is part of the synchronized simulation: it depends only on the
//state of the game and on game command 97 (AID_STRENGTH). The wish of the
//player is local, kept in ai_general.cfg ("strength=100", "adapt=1") and sent
//as a command, in a network game by the host only. Neither is stored in saved
//games; the wish is sent again after loading.

#include "ddini.h"
#include "ResFile.h"
#include "FastDraw.h"
#include "mgraph.h"
#include "mouse.h"
#include "menu.h"
#include "MapDiscr.h"
#include "multipl.h"
#include "fog.h"
#include "walls.h"
#include "Nature.h"
#include "Nucl.h"

#include "Megapolis.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "NewMon.h"
#include "ActiveScenary.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiAlliance.h"
#include "AiBalance.h"

extern City CITY[8];
extern int tmtmt;
extern word NPlayers;
extern byte PlayGameMode;
extern DWORD MyDPID;
extern DWORD ServerDPID;
void CmdAiDirective( byte NI, byte Param, int Value );

static const int kStep = 512;       //ticks, about 9 seconds

//Synchronized
static int Level = 100;             //the slider
static bool Adapt = true;
static int Factor[8];               //adjustment in percent, 0 = not known yet
static int Humans[8];               //strongest human enemy in percent of the own side, -1 = none
static int LastStep = -1;
static int Told[8];                 //level at the last line in the log

static bool WishRead = false;       //local, see below

//-------------------------------------------------------------------------//

void AIB_Reset()
{
	Level = 100;
	Adapt = true;
	LastStep = -1;
	WishRead = false; //the file may have been edited
	for (int i = 0; i < 8; i++)
	{
		Factor[i] = 0;
		Humans[i] = -1;
		Told[i] = 100;
	}
}

static int Pack( int L, bool A )
{
	return L | ( A ? 256 : 0 );
}

void AIB_Command( int Value )
{
	const int L = Value & 255;
	Level = L < AIG_LEVEL_MIN ? AIG_LEVEL_MIN : ( L > AIG_LEVEL_MAX ? AIG_LEVEL_MAX : L );
	Adapt = ( Value & 256 ) != 0;
}

int AIB_Level( byte NI )
{
	if (NI > 6 || !AIG_Active( NI ))
	{
		return 100;
	}
	return AIG_Level( Level, Adapt && Humans[NI] >= 0 && Factor[NI] ? Factor[NI] : 100 );
}

//Strength of a nation with all its friends
static int SideStrength( const int* S, int NI )
{
	int Sum = 0;
	for (int i = 0; i < 7; i++)
	{
		Sum += AIA_Alive( byte( i ) ) && AIA_Friends( byte( i ), byte( NI ) ) ? S[i] : 0;
	}
	return Sum;
}

void AIB_Step( byte NI )
{
	if (!AIG_Active( NI ) || ( LastStep >= 0 && tmtmt >= LastStep && tmtmt - LastStep < kStep ))
	{
		return;
	}
	LastStep = tmtmt;
	int S[8];
	AIA_Strengths( S );
	for (int i = 0; i < 7; i++)
	{
		Humans[i] = -1;
		if (!NATIONS[i].AI_Enabled || !AIA_Alive( byte( i ) ))
		{
			Factor[i] = 0;
			continue;
		}
		int Best = -1;
		for (int h = 0; h < 7; h++)
		{
			if (!NATIONS[h].AI_Enabled && AIA_Alive( byte( h ) ) && !AIA_Friends( byte( h ), byte( i ) ))
			{
				const int P = SideStrength( S, h );
				Best = P > Best ? P : Best;
			}
		}
		if (Best < 0)
		{
			Factor[i] = 0;
		}
		else
		{
			Humans[i] = AIG_ComparePercent( Best, SideStrength( S, i ) );
			//Not at once: a lost battle does not change everything
			Factor[i] = AIG_AdaptStep( Factor[i], AIG_AdaptGoal( Humans[i] ) );
		}
		const int L = AIB_Level( byte( i ) );
		if (abs( L - Told[i] ) >= 10)
		{
			Told[i] = L;
			char t[300];
			AIB_Report( &CITY[i], t );
			AIG_Note( byte( i ), t );
		}
	}
}

int AIB_Stages( byte NI, int Stages )
{
	const int L = AIB_Level( NI );
	if (L == 100 || Stages <= 0)
	{
		return Stages;
	}
	//Stored in 16 bits, and multiplied by each other in ProduceObjLink
	const int Max = Stages > 30000 ? Stages : 30000;
	int N = int( (__int64) Stages * 100 / L );
	N = N > Max ? Max : N;
	return N < 1 ? 1 : N;
}

bool AIB_ArmyFull( City* CT )
{
	const int NI = CT->NI;
	const int L = AIB_Level( byte( NI ) );
	if (L >= 100 || AID_UnderAttack( byte( NI ) ))
	{
		return false;
	}
	return AIG_ArmyPower( CT ) >= AIG_ARMY_FREE && AIG_StrengthPercent( CT ) >= AIG_ArmyLimit( L );
}

int AIB_PausePercent()
{
	int Sum = 0;
	int N = 0;
	for (int i = 0; i < 7; i++)
	{
		if (Humans[i] >= 0 && AIG_Active( byte( i ) ))
		{
			Sum += AIB_Level( byte( i ) );
			N++;
		}
	}
	return AIG_PausePercent( N ? Sum / N : 100 );
}

void AIB_Report( City* CT, char* Text )
{
	const int NI = CT->NI;
	sprintf( Text, "strength: %d%% in effect, slider %d%%, adjustment %s", AIB_Level( byte( NI ) ), Level, Adapt ? "on" : "off" );
	if (Humans[NI] >= 0)
	{
		sprintf( Text + strlen( Text ), "; strongest human enemy has %d%% of our side's strength; pauses %d%%%s",
			Humans[NI], AIB_PausePercent(), AIB_ArmyFull( CT ) ? "; army large enough for now" : "" );
	}
}

//-------------------------------------------------------------------------//
//                 Local part: the wish of the player                      //
//-------------------------------------------------------------------------//

static const char* kCfg = "ai_general.cfg";
static int WishLevel = 100;
static bool WishAdapt = true;
static DWORD LastSent = 0;

static void ReadWish()
{
	if (WishRead)
	{
		return;
	}
	WishRead = true;
	WishLevel = 100;
	WishAdapt = true;
	FILE* F = fopen( kCfg, "r" );
	if (!F)
	{
		return;
	}
	char Line[256];
	while (fgets( Line, sizeof( Line ), F ))
	{
		if (!strncmp( Line, "strength=", 9 ))
		{
			const int L = atoi( Line + 9 );
			WishLevel = L < AIG_LEVEL_MIN ? AIG_LEVEL_MIN : ( L > AIG_LEVEL_MAX ? AIG_LEVEL_MAX : L );
		}
		if (!strncmp( Line, "adapt=", 6 ))
		{
			WishAdapt = atoi( Line + 6 ) != 0;
		}
	}
	fclose( F );
}

bool AIB_MaySet()
{
	return !PlayGameMode && ( NPlayers < 2 || MyDPID == ServerDPID );
}

int AIB_WishLevel()
{
	ReadWish();
	return AIB_MaySet() ? WishLevel : Level;
}

bool AIB_WishAdapt()
{
	ReadWish();
	return AIB_MaySet() ? WishAdapt : Adapt;
}

void AIB_SetWish( int L, bool A )
{
	if (AIB_MaySet())
	{
		ReadWish();
		WishLevel = L < AIG_LEVEL_MIN ? AIG_LEVEL_MIN : ( L > AIG_LEVEL_MAX ? AIG_LEVEL_MAX : L );
		WishAdapt = A;
	}
}

void AIB_SaveWish()
{
	if (!AIB_MaySet())
	{
		return;
	}
	//The other settings in the file stay as they are
	std::string Rest;
	FILE* F = fopen( kCfg, "r" );
	if (F)
	{
		char Line[256];
		while (fgets( Line, sizeof( Line ), F ))
		{
			if (strncmp( Line, "strength=", 9 ) && strncmp( Line, "adapt=", 6 ))
			{
				Rest += Line;
			}
		}
		fclose( F );
	}
	if (!Rest.empty() && Rest[Rest.size() - 1] != '\n')
	{
		Rest += "\n";
	}
	F = fopen( kCfg, "w" );
	if (F)
	{
		fprintf( F, "%sstrength=%d\nadapt=%d\n", Rest.c_str(), WishLevel, WishAdapt ? 1 : 0 );
		fclose( F );
	}
}

void AIB_Bridge()
{
	if (!AIB_MaySet() || SCENINF.hLib || tmtmt < 16)
	{
		return;
	}
	ReadWish();
	const DWORD Now = GetTickCount();
	if (Pack( WishLevel, WishAdapt ) == Pack( Level, Adapt ) || Now - LastSent < 1000)
	{
		return;
	}
	LastSent = Now;
	CmdAiDirective( 0, AID_STRENGTH, Pack( WishLevel, WishAdapt ) );
}
