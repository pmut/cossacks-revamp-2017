//=========================================================================//
//             Help for an allied player who has called for it             //
//=========================================================================//
//A human player calls (window "Alliances", key L). Every computer player who
//is his friend looks where the caller is in trouble: at the building with the
//strongest enemy troops around, or in the middle of his town if there are none.
//
//  on foot    the armies that wait at home march there, protect his buildings
//             like their own, and go home when it has been quiet for some time
//  by sea     the ferries and the warships go to a beach near by, before any
//             landing of their own. The soldiers stay there as a garrison as
//             long as the alliance lasts.
//
//Whoever has no soldiers to spare comes as soon as there are some. A computer
//player whose own town is in danger does not send anybody.
//
//The general leads the troops (AiGeneral.cpp), this file only says where to.
//
//Part of the synchronized simulation: only game state, tmtmt and integers.
//Not saved: after loading he has to call again.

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
#include <string.h>
#include "NewMon.h"
#include "TopoGraf.h"
#include "ActiveScenary.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiAlliance.h"
#include "AiRefuge.h"
#include "AiHelp.h"

extern City CITY[8];
extern int tmtmt;
extern int PeaceTimeLeft;
int GetTopology( int x, int y );

static const int kMinute = 3500;            //ticks
static const int kAgain = kMinute;          //between two calls
static const int kSend = 6 * kMinute;       //troops are sent for so long
static const int kStay = 10 * kMinute;      //on foot: home after this time,
static const int kLongest = 20 * kMinute;   //or this, if there is still fighting
static const int kQuiet = 3 * kMinute;      //or after this time without enemies
static const int kLook = 500;
static const int kThreat = 25;              //less is a lost rider
static const int kUnit = 13;                //strength of an ordinary soldier

#define AIH_GRID 128                        //squares of 2x2 cells per side
#define AIH_MAXCELLS 256

struct AihHelp
{
	int For;                                //whom, or -1
	int Since;                              //tick of the call
	int Look;                               //tick of the last look at the place
	int Top;                                //ground area of the place
	int X, Y;                               //cells
	bool Sea;
	bool Boats;                             //the ferries belong to the help
	int BeachX, BeachY;
	int Threat;                             //enemy strength at the place
	int Want;                               //units
	int There;                              //units
	int Quiet;                              //no enemies there since
	bool Told;                              //the caller knows that they come
};
static AihHelp Help[8];
static int Called[8];                       //last call of a player, or -1

void AIH_Reset( byte NI )
{
	if (NI < 8)
	{
		memset( &Help[NI], 0, sizeof( Help[NI] ) );
		Help[NI].For = -1;
		//Also those of the players who have no general
		memset( Called, 0xFF, sizeof( Called ) );
	}
}

bool AIH_Active( byte NI )
{
	return NI < 7 && AIG_Active( NI ) && Help[NI].For >= 0;
}

bool AIH_Place( byte NI, int* x, int* y )
{
	if (!AIH_Active( NI ))
	{
		return false;
	}
	*x = Help[NI].X;
	*y = Help[NI].Y;
	return true;
}

bool AIH_Sea( byte NI )
{
	return AIH_Active( NI ) && Help[NI].Sea;
}

bool AIH_Beach( byte NI, int* x, int* y )
{
	if (!AIH_Sea( NI ) || !Help[NI].Boats)
	{
		return false;
	}
	*x = Help[NI].BeachX;
	*y = Help[NI].BeachY;
	return true;
}

bool AIH_Wanted( byte NI )
{
	if (!AIH_Active( NI ) || tmtmt - Help[NI].Since > kSend)
	{
		return false;
	}
	const AihHelp* H = &Help[NI];
	return H->There + ( H->Sea ? AIG_MenOnBoard( CITY + NI ) : 0 ) < H->Want;
}

int AIH_MayCall( byte By )
{
	bool Any = false;
	for (int i = 0; i < 7; i++)
	{
		Any = Any || ( i != By && AIG_Active( byte( i ) ) && AIA_Alive( byte( i ) ) && AIA_Friends( By, byte( i ) ) );
	}
	if (!Any || By > 6)
	{
		return AIH_NO_ALLY;
	}
	if (PeaceTimeLeft)
	{
		return AIH_PEACE;
	}
	return Called[By] >= 0 && tmtmt >= Called[By] && tmtmt - Called[By] < kAgain ? AIH_WAIT : AIH_READY;
}

int AIH_Status( byte NI, byte For, int* Units )
{
	*Units = 0;
	if (!AIH_Active( NI ) || Help[NI].For != For)
	{
		return 0;
	}
	*Units = Help[NI].There + ( Help[NI].Sea && Help[NI].Boats ? AIG_MenAtSea( CITY + NI ) : 0 );
	return *Units ? 2 : ( tmtmt - Help[NI].Since <= kSend ? 1 : 0 );
}

//-------------------------------------------------------------------------//

static bool IsBuilding( OneObject* OB, int NI )
{
	return OB && OB->NNUM == NI && !OB->Sdoxlo && OB->NewBuilding && !OB->newMons->Wall && OB->newMons->Usage != FieldID;
}

static int BuildingsOf( int NI, int* OX, int* OY, int Max )
{
	static byte Seen[AIH_GRID * AIH_GRID];
	memset( Seen, 0, sizeof( Seen ) );
	int N = 0;
	for (int i = 0; i < NtNUnits[NI] && N < Max; i++)
	{
		OneObject* OB = NatList[NI][i] != 0xFFFF ? Group[NatList[NI][i]] : 0;
		if (!IsBuilding( OB, NI ))
		{
			continue;
		}
		const int x = OB->RealX >> 12;
		const int y = OB->RealY >> 12;
		if (x < 0 || y < 0 || ( x >> 1 ) >= AIH_GRID || ( y >> 1 ) >= AIH_GRID)
		{
			continue;
		}
		byte* S = &Seen[( x >> 1 ) + ( y >> 1 ) * AIH_GRID];
		if (!*S)
		{
			*S = 1;
			OX[N] = x;
			OY[N] = y;
			N++;
		}
	}
	return N;
}

int AIH_Buildings( byte NI, int* OX, int* OY, int Max )
{
	return AIH_Active( NI ) ? BuildingsOf( Help[NI].For, OX, OY, Max ) : 0;
}

//Enemy soldiers per square, as his friend sees them
static void EnemyMap( int For, int* P )
{
	memset( P, 0, AIH_GRID * AIH_GRID * sizeof( int ) );
	const byte Mask = NATIONS[For].NMask;
	for (int MID = 0; MID < MAXOBJECT; MID++)
	{
		OneObject* OB = Group[MID];
		if (!OB || OB->Sdoxlo || OB->NNUM > 6 || ( OB->NMask & Mask ) || OB->newMons->LockType || OB->newMons->Building)
		{
			continue;
		}
		const int x = OB->RealX >> 13;
		const int y = OB->RealY >> 13;
		if (x >= 0 && y >= 0 && x < AIH_GRID && y < AIH_GRID)
		{
			P[x + y * AIH_GRID] += AIG_UnitPower( AIG_ClassOf( OB->newMons ), OB->MaxLife );
		}
	}
}

//The nearest beach from which the place can be reached on foot
static bool FindBeach( City* CT, int Top, int x, int y, int* bx, int* by )
{
	OneObject* Ferry = 0;
	for (int i = 0; i < NtNUnits[CT->NI] && !Ferry; i++)
	{
		OneObject* OB = NatList[CT->NI][i] != 0xFFFF ? Group[NatList[CT->NI][i]] : 0;
		Ferry = OB && OB->NNUM == CT->NI && !OB->Sdoxlo && OB->newMons->LockType && OB->newMons->Transport ? OB : 0;
	}
	int Best = 1000;
	for (int i = 0; i < NCost; i++)
	{
		if (!COSTPL[i].Access || COSTPL[i].Island == CT->MyIsland || AIG_IsBadBeach( CT, i ))
		{
			continue;
		}
		const int cx = COSTPL[i].xc >> 4;
		const int cy = COSTPL[i].yc >> 4;
		//Not into the middle of the enemies
		const int D = AIG_Dist( cx - x, cy - y ) + ( AIG_EnemyPowerNear( byte( CT->NI ), cx, cy, 5 ) > 100 ? 15 : 0 );
		if (D < Best && D <= 60 && AIG_Linked( Top, AIG_TopAt( cx, cy ) )
			&& ( !Ferry || AIG_SeaWay( Ferry->RealX >> 10, Ferry->RealY >> 10, COSTPL[i].xw >> 2, COSTPL[i].yw >> 2 ) ))
		{
			Best = D;
			*bx = cx;
			*by = cy;
		}
	}
	return Best < 1000;
}

//Where does he need help? False: he cannot be reached
static bool Locate( City* CT, AihHelp* H, bool First )
{
	static int P[AIH_GRID * AIH_GRID];
	static int OX[AIH_MAXCELLS], OY[AIH_MAXCELLS];
	const int NI = CT->NI;
	const int N = BuildingsOf( H->For, OX, OY, AIH_MAXCELLS );
	const int Home = AIG_TopAt( CT->CenterX >> 1, CT->CenterY >> 1 );
	EnemyMap( H->For, P );
	int Best = -1;
	int BestScore = -1;
	int BestTop = -1;
	int BestThreat = 0;
	for (int i = 0; i < N; i++)
	{
		const int Top = AIG_TopAt( OX[i], OY[i] );
		const bool Land = AIG_Linked( Home, Top );
		//Whoever is there already stays on that piece of land
		if (Top < 0 || ( !Land && !AIG_Overseas( byte( NI ) ) ) || ( !First && !AIG_Linked( Top, H->Top ) ))
		{
			continue;
		}
		int Threat = 0;
		for (int dy = -4; dy <= 4; dy++)
		{
			for (int dx = -4; dx <= 4; dx++)
			{
				const int x = ( OX[i] >> 1 ) + dx;
				const int y = ( OY[i] >> 1 ) + dy;
				Threat += x >= 0 && y >= 0 && x < AIH_GRID && y < AIH_GRID ? P[x + y * AIH_GRID] : 0;
			}
		}
		Threat = Threat < kThreat ? 0 : ( Threat > 100000 ? 100000 : Threat );
		int Around = 0;
		for (int k = 0; k < N; k++)
		{
			Around += AIG_Dist( OX[i] - OX[k], OY[i] - OY[k] ) <= 8;
		}
		const int Score = Threat * 1000 + Around + ( Land ? 300 : 0 );
		if (Score > BestScore)
		{
			BestScore = Score;
			BestThreat = Threat;
			BestTop = Top;
			Best = i;
		}
	}
	if (Best < 0)
	{
		return false;
	}
	const bool Sea = !AIG_Linked( Home, BestTop );
	if (Sea && ( First || H->Boats ))
	{
		int bx, by;
		if (FindBeach( CT, BestTop, OX[Best], OY[Best], &bx, &by ))
		{
			H->BeachX = bx;
			H->BeachY = by;
		}
		else if (First)
		{
			return false;
		}
	}
	H->Sea = Sea;
	H->Top = BestTop;
	H->X = TopMap[BestTop].x >> 2;
	H->Y = TopMap[BestTop].y >> 2;
	H->Threat = BestThreat;
	H->Look = tmtmt;
	return true;
}

//-------------------------------------------------------------------------//

static void Tell( int NI, const char* Fmt, int Units )
{
	char a[40], b[40], t[200];
	AIA_Name( NI, a );
	AIA_Name( Help[NI].For, b );
	sprintf( t, Fmt, a, b, Units );
	AIA_Tell( NI, t );
}

static void Stop( int NI )
{
	Help[NI].For = -1;
	Help[NI].Boats = false;
	Help[NI].There = 0;
}

void AIH_Call( byte By )
{
	if (AIH_MayCall( By ) != AIH_READY || !AIA_Alive( By ))
	{
		return;
	}
	Called[By] = tmtmt;
	char a[40], t[200];
	AIA_Name( By, a );
	sprintf( t, "%s calls for help", a );
	AIA_Tell( By, t );
	for (int i = 0; i < 7; i++)
	{
		if (i == By || !AIG_Active( byte( i ) ) || !AIA_Alive( byte( i ) ) || !AIA_Friends( By, byte( i ) ))
		{
			continue;
		}
		AihHelp* H = &Help[i];
		if (H->For >= 0 && H->For != By && tmtmt - H->Since < kSend)
		{
			AIA_Name( i, a );
			sprintf( t, "%s is helping somebody else", a );
			AIA_Tell( By, t );
			continue;
		}
		const bool Same = H->For == By;
		if (!Same)
		{
			Stop( i );
			H->For = By;
		}
		if (!CITY[i].CenterFound || AIR_Active( byte( i ) ) || !Locate( CITY + i, H, !H->There ))
		{
			Tell( i, "%s cannot send troops to %s", 0 );
			if (!Same)
			{
				Stop( i );
			}
			continue;
		}
		int Want = H->Threat * 3 / 2 / kUnit;
		Want = Want < 80 ? 80 : ( Want > 400 ? 400 : Want );
		H->Want = H->There + Want;
		H->Since = tmtmt;
		H->Quiet = tmtmt;
		H->Boats = H->Sea;
		H->Told = false;
		Tell( i, H->Sea ? "%s gathers troops for %s and sends them by sea" : "%s gathers troops for %s", 0 );
	}
}

void AIH_Sent( byte NI, int Units )
{
	if (AIH_Active( NI ) && !Help[NI].Told)
	{
		Help[NI].Told = true;
		Tell( NI, "%s: soldiers are on their way to %s (%d)", Units );
	}
}

void AIH_Step( City* CT, int HomePower, int There, int Arrived )
{
	const int NI = CT->NI;
	if (!AIH_Active( byte( NI ) ))
	{
		return;
	}
	AihHelp* H = &Help[NI];
	H->There = There;
	const int Age = tmtmt - H->Since;
	if (Age < 0 || AIR_Active( byte( NI ) ) || !AIA_Alive( byte( H->For ) ) || !AIA_Friends( byte( NI ), byte( H->For ) ))
	{
		Stop( NI );
		return;
	}
	if (tmtmt - H->Look >= kLook && !Locate( CT, H, false ))
	{//His last building there is lost
		Tell( NI, "%s cannot help %s any more", 0 );
		Stop( NI );
		return;
	}
	if (H->Threat || !Arrived)
	{
		H->Quiet = tmtmt;
	}
	if (H->Sea)
	{
		const int OnBoard = AIG_MenOnBoard( CT );
		if (H->Boats && !AIH_Wanted( byte( NI ) ) && ( !OnBoard || Age > 2 * kSend ))
		{//All have been landed: the ferries are free for other things
			H->Boats = false;
		}
		if (!H->Boats && !There)
		{
			if (!H->Told)
			{
				Tell( NI, "%s had no soldiers to spare for %s", 0 );
			}
			Stop( NI );
		}
		return;
	}
	const int Danger = AIG_EnemyPowerNear( byte( NI ), CT->CenterX >> 1, CT->CenterY >> 1, 12 );
	if (Danger > 500 && Danger > HomePower)
	{
		Tell( NI, "%s needs its troops at home and leaves %s", 0 );
		Stop( NI );
	}
	else if (( !There && Age > kSend ) || tmtmt - H->Quiet > kQuiet || ( Age > kStay && !H->Threat ) || Age > kLongest)
	{
		Tell( NI, There ? "%s has helped %s, its soldiers go home" : "%s had no soldiers to spare for %s", 0 );
		Stop( NI );
	}
}

void AIH_Report( City* CT, char* Text )
{
	const AihHelp* H = &Help[CT->NI];
	Text[0] = 0;
	if (AIH_Active( byte( CT->NI ) ))
	{
		sprintf( Text, "help: for nation %d at %d,%d%s, enemy strength %d, units %d of %d%s", H->For, H->X, H->Y,
			H->Sea ? " by sea" : "", H->Threat, H->There, H->Want, H->Boats ? ", ferries busy" : "" );
	}
}
