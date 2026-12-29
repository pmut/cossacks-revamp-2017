//=========================================================================//
//              The general: military leadership, engine side              //
//=========================================================================//
//The original army logic sent every army to the nearest enemy, sorted by
//unit type, without a plan and without remembering where the last ones
//died. For computer players on random maps the general takes over:
//
//  AIG_City       every 64 ticks: collects what is known about the enemy
//                 and the own armies, lets GeneralCore.cpp decide, merges
//                 armies at the rally point
//  AIG_ArmyStep   moves one army according to its order, in formation, and
//                 starts the battle when enemies are near
//
//All of this is part of the synchronized simulation: only game state, tmtmt
//and integers. The state is not saved; after loading, every machine starts
//anew alike and all armies gather. The general needs no LLM; if the adviser
//is on, its directives are wishes he may consider.
//
//What he decides is written to ai_general.log in the game folder.
//ai_general.cfg can give single nations the old army logic, to compare both
//in one game (single player only): a line "old=2,3". "pause=20" sets the
//minutes between two waves against human players (15), 0 = no pauses.
//"unite=0": computer players do not make alliances with each other.
//"strength=" and "adapt=" belong to AiBalance.cpp.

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
#include "StrategyResearch.h"
#include "TopoGraf.h"
#include "Safety.h"
#include "ActiveScenary.h"
#include "EinfoClass.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiEconomy.h"
#include "AiBalance.h"
#include "AiOutpost.h"
#include "AiRefuge.h"
#include "AiHelp.h"
#include "LlmCore.h"

extern City CITY[8];
extern int tmtmt;
extern int PeaceTimeLeft;
extern word NPlayers;
int AIG_FerryTarget( Brigade* BR, OneObject* Except );
int GetTopology( int x, int y );
int GetShipForce( byte Usage );
bool FindNearestWall( int* x, int* y, byte NI );

static const int kThinkTicks = 64;
static const int kStepTicks = 24;
static const int kFightDist = 6;       //cells; the battle code sees a little less
static const int kGrenadeDist = 8;
static const int kSiegeTicks = 3000;   //guns may shoot at a place for this long
static const int kRaidPause = 4000;    //ticks between two cavalry raids
static const int kMinute = 3500;       //ticks, about 58 per second
static const int kPauseMinutes = 15;   //between two waves against human players
static const int kBoarding = 2 * kMinute; //the ferries load this long before the next one
static const int kRallyKeep = 5000;    //the rally point stays for this long

#define AIG_GRID 128                    //squares of 2x2 cells per side
#define AIG_MAXOWN 256

static AigBrain Brain[8];
static AigSpot Spots[8][AIG_MAXSPOTS];
static int NSpots[8];
static bool Led[8][AIG_MAXARMIES];      //armies the general leads
static int SentState[8][AIG_MAXARMIES]; //order the current march belongs to
static int SentX[8][AIG_MAXARMIES];
static int SentY[8][AIG_MAXARMIES];
static int RallyX[8], RallyY[8], RallyTick[8];
static int LastRaid[8];
static int LastReport[8];
static int OldLogic = 0;                //bit mask from ai_general.cfg
static int EnemyClass[8][AIG_NCLASSES]; //enemy units per class
static int Mix[8][AIG_NCLASSES];        //AIG_MixPercent of this AI cycle
static bool MixAlternative[8];          //a missing class can be trained right now
static int MixTick[8];
static bool Away[8][AIG_MAXARMIES];     //landed on a foreign coast
static int OverseasSince[8];            //-1 = there is an enemy to march to
static int EnemyPower[8][8];            //fighting strength per enemy nation
static int HomeUnits[8], HomePower[8];  //armies at home that wait
static bool Embark[8];                  //soldiers go on board
static int BoardClass[8];               //class of the next passenger
static int BeachX[8], BeachY[8], BeachTick[8]; //landing place of the running operation
static int BeachCount[8], BeachSince[8], BeachFirst[8];
static int WaveTick[8];                 //the ferries put to sea, or -1
static int SeaUnits[8];                 //those of AttackUnits who are still at sea
static int RestTick[8];                 //the last tick in which landings had to wait
static int NoBeachSince[8];             //no place for a base found since, or -1
static int Escort[8];                   //percent of the fleet at the landing place
static bool AtFront[8][AIG_MAXARMIES];  //belongs to the forward base
static bool Helps[8][AIG_MAXARMIES];    //protects an allied player (AiHelp.cpp)
static int GunsNear[8][AIG_MAXARMIES];  //all guns around an army
static int MortarsNear[8][AIG_MAXARMIES]; //those that outrange towers
static int SiegeTick[8][AIG_MAXARMIES], SiegeX[8][AIG_MAXARMIES], SiegeY[8][AIG_MAXARMIES];
static AigTruce Truce;                  //one for all computer players
static bool TruceFresh = true;          //first look at this game
static bool UniteWish = true;            //from ai_general.cfg
static int PauseWish = kPauseMinutes;   //from ai_general.cfg
static int AttackUnits[8], AttackTick[8]; //soldiers on the attack against humans
static bool OnlyHumans[8];              //no other enemies left
static bool AnyHuman[8];                //at least one enemy is a human player
static int CalledBack[8];               //begin of the pause in which the armies were
#define AIG_MAXBAD 12
static int BadPlace[8][AIG_MAXBAD], BadUntil[8][AIG_MAXBAD], BadArea[8][AIG_MAXBAD];

//-------------------------------------------------------------------------//

static void CollectSpots( byte NI );

static void LogLine( int NI, const char* Text )
{
	FILE* F = fopen( "ai_general.log", "a" );
	if (F)
	{
		fprintf( F, "%7d nation %d: %s\n", tmtmt, NI, Text );
		fclose( F );
	}
}

static void CoreLog( const char* Text, void* User )
{
	LogLine( int( (AigBrain*) User - Brain ), Text );
}

static void ReadConfig()
{
	OldLogic = 0;
	PauseWish = kPauseMinutes;
	UniteWish = true;
	FILE* F = fopen( "ai_general.cfg", "r" );
	if (!F)
	{
		return;
	}
	char Line[128];
	while (fgets( Line, sizeof( Line ), F ))
	{
		if (!strncmp( Line, "unite=", 6 ))
		{
			UniteWish = atoi( Line + 6 ) != 0;
		}
		if (!strncmp( Line, "pause=", 6 ))
		{
			PauseWish = atoi( Line + 6 );
			PauseWish = PauseWish < 0 ? 0 : ( PauseWish > 120 ? 120 : PauseWish );
		}
		if (!strncmp( Line, "old=", 4 ))
		{
			for (char* c = Line + 4; *c; c++)
			{
				if (*c >= '0' && *c <= '6')
				{
					OldLogic |= 1 << ( *c - '0' );
				}
			}
		}
	}
	fclose( F );
}

void AIG_Reset( byte NI )
{
	if (NI > 7)
	{
		return;
	}
	AIG_ResetBrain( &Brain[NI] );
	NSpots[NI] = 0;
	memset( Led[NI], 0, sizeof( Led[NI] ) );
	for (int i = 0; i < AIG_MAXARMIES; i++)
	{
		SentState[NI][i] = -1;
	}
	RallyTick[NI] = -1;
	LastRaid[NI] = 0;
	LastReport[NI] = 0;
	memset( EnemyClass[NI], 0, sizeof( EnemyClass[NI] ) );
	MixTick[NI] = -1;
	memset( Away[NI], 0, sizeof( Away[NI] ) );
	memset( EnemyPower[NI], 0, sizeof( EnemyPower[NI] ) );
	OverseasSince[NI] = -1;
	HomeUnits[NI] = 0;
	HomePower[NI] = 0;
	Embark[NI] = false;
	BoardClass[NI] = 0;
	BeachTick[NI] = -1;
	BeachCount[NI] = 0;
	BeachSince[NI] = 0;
	BeachFirst[NI] = 0;
	WaveTick[NI] = -1;
	NoBeachSince[NI] = -1;
	RestTick[NI] = -1;
	Escort[NI] = 0;
	memset( AtFront[NI], 0, sizeof( AtFront[NI] ) );
	memset( Helps[NI], 0, sizeof( Helps[NI] ) );
	memset( BadUntil[NI], 0, sizeof( BadUntil[NI] ) );
	memset( GunsNear[NI], 0, sizeof( GunsNear[NI] ) );
	memset( MortarsNear[NI], 0, sizeof( MortarsNear[NI] ) );
	memset( SiegeTick[NI], 0xFF, sizeof( SiegeTick[NI] ) );
	AIG_ResetFerries( NI );
	AIG_ResetShips();
	AIE_Reset( NI );
	AIO_Reset( NI );
	AIR_Reset( NI );
	AIH_Reset( NI );
	memset( &Truce, 0, sizeof( Truce ) );
	Truce.Quiet = -1;
	TruceFresh = true;
	AttackUnits[NI] = 0;
	SeaUnits[NI] = 0;
	AttackTick[NI] = -1;
	OnlyHumans[NI] = false;
	AnyHuman[NI] = false;
	CalledBack[NI] = -1;
	ReadConfig();
}

//An alliance was made or left by this computer player. Attacks are planned
//anew, everything else goes on: the pause between the waves, the economy, and
//the men on board of the ferries.
void AIG_NewSides( byte NI )
{
	if (NI > 6 || !AIG_Active( NI ))
	{
		return;
	}
	City* CT = CITY + NI;
	AIG_ResetBrain( &Brain[NI] );
	for (int i = 0; i < AIG_MAXARMIES; i++)
	{
		SentState[NI][i] = -1;
	}
	memset( SiegeTick[NI], 0xFF, sizeof( SiegeTick[NI] ) );
	RallyTick[NI] = -1;
	MixTick[NI] = -1;
	BeachTick[NI] = -1;
	NoBeachSince[NI] = -1;
	CollectSpots( NI );
	if (AIO_NewSides( CT ))
	{
		AIG_TurnFerries( CT );
	}
}

bool AIG_MayUnite()
{//The file is local: not in a network game
	return NPlayers > 1 || UniteWish;
}

bool AIG_Active( byte NI )
{
	if (NI > 6 || SCENINF.hLib || !NATIONS[NI].AI_Enabled)
	{
		return false;
	}
	//The file is local: it must not make machines of a network game differ
	return NPlayers > 1 || !( OldLogic & ( 1 << NI ) );
}

//-------------------------------------------------------------------------//

int AIG_ClassOf( NewMonster* NM )
{
	if (NM->Building || NM->Wall || NM->LockType || NM->Peasant)
	{
		return AIG_NOFIGHT;
	}
	if (NM->Artilery)
	{
		return AIG_ART;
	}
	switch (NM->Usage)
	{
	case LightInfID:
	case WeakID:
		return AIG_MELEE;
	case StrelokID:
	case ArcherID:
		return AIG_SHOOT;
	case GrenaderID:
		return AIG_GREN;
	case FastHorseID:
		return AIG_LIGHTCAV;
	case HardHorceID:
		return AIG_HEAVYCAV;
	case HorseStrelokID:
		return AIG_DRAGOON;
	}
	return AIG_NOFIGHT;
}

//What it is worth to take or destroy this
static int ValueOf( OneObject* OB )
{
	NewMonster* NM = OB->newMons;
	if (NM->Peasant)
	{
		return 2;
	}
	if (NM->Artilery)
	{
		return 25;
	}
	if (!NM->Building || NM->Wall)
	{
		return 0;
	}
	if (NM->ArtDepo)
	{//Has no USAGE of its own
		return NM->Capture ? 50 : 17;
	}
	int V;
	switch (NM->Usage)
	{
	case MineID:
		V = 80;
		break;
	case CenterID:
		V = 120;
		break;
	case ArtDepoID:
	case PortID:
		V = 50;
		break;
	case FarmID:
		V = 5;
		break;
	case FieldID:
		return 0;
	case TowerID:
		V = 10;
		break;
	case SkladID:
	case MelnicaID:
		V = 25;
		break;
	default: //barracks, stables, academy, market, ...
		V = 45;
	}
	//What cannot be captured must be shot down first
	return NM->Capture ? V : V / 3 + 1;
}

int AIG_CellsBetween( int x1, int y1, int x2, int y2, void* )
{
	int T1 = GetTopology( ( x1 << 8 ) + 128, ( y1 << 8 ) + 128 );
	int T2 = GetTopology( ( x2 << 8 ) + 128, ( y2 << 8 ) + 128 );
	if (T1 >= NAreas || T2 >= NAreas)
	{
		return -1;
	}
	if (T1 == T2)
	{
		return AIG_Dist( x1 - x2, y1 - y2 );
	}
	if (MotionLinks[T1 * NAreas + T2] >= 0xFFFE || LinksDist[T1 * NAreas + T2] >= 0xFFFE)
	{
		return -1;
	}
	return LinksDist[T1 * NAreas + T2] >> 2;
}

int AIG_TopAt( int x, int y )
{
	int T = GetTopology( ( x << 8 ) + 128, ( y << 8 ) + 128 );
	return T < NAreas ? T : -1;
}

bool AIG_Linked( int Top1, int Top2 )
{
	return Top1 >= 0 && Top2 >= 0 && Top1 < NAreas && Top2 < NAreas
		&& ( Top1 == Top2 || LinksDist[Top1 * NAreas + Top2] < 0xFFFE );
}

int AIG_NearestEnemy( byte NI, int x, int y, int* ex, int* ey )
{
	int Best = -1;
	for (int i = 0; NI < 8 && i < NSpots[NI]; i++)
	{
		const AigSpot& S = Spots[NI][i];
		int D = AIG_Dist( S.X - x, S.Y - y );
		D = D < 1 ? 1 : D;
		if (S.Building && S.Value > 0 && ( Best < 0 || D < Best ) && AIG_CellsBetween( x, y, S.X, S.Y, 0 ) >= 0)
		{
			Best = D;
			*ex = S.X;
			*ey = S.Y;
		}
	}
	return Best;
}

void AIG_Defeat( byte NI, int x, int y, int Power )
{
	if (NI < 8 && Power > 0)
	{
		AIG_RememberPlace( &Brain[NI], x, y, Power, tmtmt );
		AIG_AddOp( &Brain[NI], x, y, 0, 0, AIG_BASELOST, tmtmt );
	}
}

//Strength around a place, with towers. Building: cells to the nearest one.
static int Around( int NI, int x, int y, int r, int* Building )
{
	int P = 0;
	*Building = 1000;
	for (int i = 0; i < NSpots[NI]; i++)
	{
		const AigSpot& S = Spots[NI][i];
		int D = AIG_Dist( S.X - x, S.Y - y );
		if (D <= r)
		{
			P += S.Power + S.Towers;
		}
		if (S.Building && D < *Building)
		{
			*Building = D;
		}
	}
	return P;
}

bool AIG_FindSite( City* CT, int fx, int fy, int tx, int ty, int* x, int* y )
{
	int NI = CT->NI;
	int T = AIG_TopAt( fx, fy );
	int Goal = AIG_TopAt( tx, ty );
	if (T < 0 || Goal < 0)
	{
		return false;
	}
	bool Found = false;
	for (int n = 0; n < 400 && T != Goal; n++)
	{
		int Next = MotionLinks[T * NAreas + Goal];
		if (Next >= NAreas)
		{
			break;
		}
		T = Next;
		int cx = TopMap[T].x >> 2;
		int cy = TopMap[T].y >> 2;
		int Building;
		//The last safe place before the enemy, not one behind his lines
		if (Around( NI, cx, cy, 11, &Building ) > 60 || Building < 10)
		{
			if (Found)
			{
				break;
			}
			continue;
		}
		if (AIG_Dist( cx - fx, cy - fy ) >= 9 && AIG_Dist( cx - ( CT->CenterX >> 1 ), cy - ( CT->CenterY >> 1 ) ) >= 18)
		{
			Found = true;
			*x = cx;
			*y = cy;
		}
	}
	return Found;
}

int AIG_EnemyPowerNear( byte NI, int x, int y, int r )
{
	int P = 0;
	for (int i = 0; NI < 8 && i < NSpots[NI]; i++)
	{
		if (AIG_Dist( Spots[NI][i].X - x, Spots[NI][i].Y - y ) <= r)
		{
			P += Spots[NI][i].Power;
		}
	}
	return P;
}

int AIG_Safety( byte NI, int x, int y )
{
	int Best = 99;
	for (int i = 0; NI < 8 && i < NSpots[NI]; i++)
	{
		const AigSpot& S = Spots[NI][i];
		//Single riders are everywhere
		if (S.Building || S.Power + S.Towers > 60)
		{
			int D = AIG_Dist( S.X - x, S.Y - y );
			Best = D < Best ? D : Best;
		}
	}
	return Best;
}

void AIG_Moved( byte NI )
{
	if (NI < 8)
	{
		RallyTick[NI] = -1;
		OverseasSince[NI] = -1;
		//The beaten troops do not look for revenge at once
		Brain[NI].WaitSince = -1;
	}
}

//Guns fight on their own and leave their brigade meanwhile, so count those
//that stand around the army
static void CollectGuns( City* CT )
{
	int NI = CT->NI;
	memset( GunsNear[NI], 0, sizeof( GunsNear[NI] ) );
	memset( MortarsNear[NI], 0, sizeof( MortarsNear[NI] ) );
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->newMons->Artilery)
		{
			continue;
		}
		for (int a = 0; a < MaxArm && a < AIG_MAXARMIES; a++)
		{
			AI_Army* AR = CT->ARMS + a;
			if (Led[NI][a] && AR->Enabled && AIG_Dist( ( OB->RealX >> 12 ) - ( AR->x >> 8 ), ( OB->RealY >> 12 ) - ( AR->y >> 8 ) ) <= 5)
			{
				GunsNear[NI][a]++;
				MortarsNear[NI][a] += OB->newMons->Usage == SupMortID;
			}
		}
	}
}

//The army stays out of reach of the towers while its guns shoot
static bool Besieges( int NI, int Id, const AigArmyState* St, int Dist )
{
	const int Reach = MortarsNear[NI][Id] >= 3 ? 9 : ( GunsNear[NI][Id] >= 3 ? 7 : 0 );
	if (!Reach || Dist > Reach || Dist < 4)
	{
		return false;
	}
	bool Left = false;
	for (int i = 0; i < NSpots[NI] && !Left; i++)
	{
		const AigSpot& S = Spots[NI][i];
		Left = ( S.Towers > 0 || ( S.Building && S.Value > 0 ) ) && AIG_Dist( S.X - St->X, S.Y - St->Y ) <= 5;
	}
	if (!Left)
	{
		return false;
	}
	if (SiegeTick[NI][Id] < 0 || SiegeTick[NI][Id] > tmtmt || SiegeTick[NI][Id] < St->Since
		|| SiegeX[NI][Id] != St->X || SiegeY[NI][Id] != St->Y)
	{
		SiegeTick[NI][Id] = tmtmt;
		SiegeX[NI][Id] = St->X;
		SiegeY[NI][Id] = St->Y;
		char t[120];
		sprintf( t, "army %d besieges %d,%d with %d guns, %d of them mortars", Id, St->X, St->Y,
			GunsNear[NI][Id], MortarsNear[NI][Id] );
		LogLine( NI, t );
	}
	return tmtmt - SiegeTick[NI][Id] < kSiegeTicks;
}

//Do the armies leave the human players alone now?
static bool Pausing( int NI )
{
	return Truce.State == AIG_PAUSE && AIG_Active( byte( NI ) );
}

//The same for raids and the fleet without an order: they rest altogether,
//because nobody knows whom they would meet
static bool AllPause( int NI )
{
	return Pausing( NI ) && AnyHuman[NI];
}

static bool HumanAt( int NI, int x, int y );

//Landings: against other computer players the war goes on
static bool LandingPause( int NI )
{
	int bx, by;
	if (!AllPause( NI ))
	{
		return false;
	}
	return AIO_Sea( byte( NI ) ) && AIO_Place( byte( NI ), &bx, &by ) ? HumanAt( NI, bx, by ) : OnlyHumans[NI];
}

//The enemies as targets: in the pause without the human players
static AigSpot Calm[AIG_MAXSPOTS];
static const AigSpot* Targets( int NI )
{
	if (!Pausing( NI ))
	{
		return Spots[NI];
	}
	memcpy( Calm, Spots[NI], NSpots[NI] * sizeof( AigSpot ) );
	for (int i = 0; i < NSpots[NI]; i++)
	{
		Calm[i].Value = Calm[i].Human ? 0 : Calm[i].Value;
	}
	return Calm;
}

bool AIG_Rests( byte NI )
{
	return NI < 7 && LandingPause( NI );
}

//Belongs the place an army attacks to a human player?
static bool HumanAt( int NI, int x, int y )
{
	int Best = 1000;
	bool Human = false;
	for (int i = 0; i < NSpots[NI]; i++)
	{
		const AigSpot& S = Spots[NI][i];
		int D = AIG_Dist( S.X - x, S.Y - y );
		if (( S.Value > 0 || S.Towers ) && D < Best)
		{
			Best = D;
			Human = S.Human != 0;
		}
	}
	return Human;
}

static void UpdateTruce( int NI )
{
	//The file is local: in a network game everybody takes the same value
	const int Pause = ( NPlayers > 1 ? kPauseMinutes : PauseWish ) * kMinute / 100 * AIB_PausePercent();
	if (TruceFresh)
	{
		TruceFresh = false;
		if (tmtmt > 6000 && Pause)
		{//A loaded game: time to look around
			Truce.State = AIG_PAUSE;
			Truce.Since = tmtmt;
			Truce.Length = Pause < 5 * kMinute ? Pause : 5 * kMinute;
			LogLine( NI, "waves: loaded game, no attacks on human players for a while" );
			return;
		}
	}
	int All = 0;
	int Sea = 0;
	for (int i = 0; i < 7; i++)
	{
		const bool Now = AttackTick[i] >= 0 && tmtmt - AttackTick[i] < 500;
		All += Now ? AttackUnits[i] : 0;
		Sea += Now ? SeaUnits[i] : 0;
	}
	if (Truce.State == AIG_WAVE && All && All == Sea)
	{//Everybody is still at sea: the longest time of an attack begins ashore
		Truce.Since = tmtmt;
	}
	const int Total = Truce.Total;
	if (AIG_TruceStep( &Truce, tmtmt, All, Pause ))
	{
		char t[160];
		if (Truce.State == AIG_PAUSE)
		{
			sprintf( t, "waves: the attack is over (%d attackers), the next one not before %d", Total, tmtmt + Truce.Length );
		}
		else
		{
			sprintf( t, Truce.State == AIG_WAVE ? "waves: an attack on a human player begins" : "waves: the pause is over" );
		}
		LogLine( NI, t );
	}
}

static void CollectSpots( byte NI )
{
	static short Index[AIG_GRID * AIG_GRID];
	static int Best[AIG_MAXSPOTS]; //value of the object that gives the position
	memset( Index, 0xFF, sizeof( Index ) );
	memset( EnemyClass[NI], 0, sizeof( EnemyClass[NI] ) );
	memset( EnemyPower[NI], 0, sizeof( EnemyPower[NI] ) );
	int N = 0;
	AigSpot* SP = Spots[NI];
	byte Mask = NATIONS[NI].NMask;
	for (int MID = 0; MID < MAXOBJECT; MID++)
	{
		OneObject* OB = Group[MID];
		if (!OB || OB->Sdoxlo || OB->NNUM > 6 || ( OB->NMask & Mask ))
		{
			continue;
		}
		NewMonster* NM = OB->newMons;
		if (NM->LockType || NM->Wall)
		{
			continue;
		}
		int x = OB->RealX >> 12;
		int y = OB->RealY >> 12;
		if (x < 0 || y < 0 || ( x >> 1 ) >= AIG_GRID || ( y >> 1 ) >= AIG_GRID)
		{
			continue;
		}
		int Class = AIG_ClassOf( NM );
		int Power = AIG_UnitPower( Class, OB->MaxLife );
		if (Class >= 0)
		{
			EnemyClass[NI][Class]++;
			EnemyPower[NI][OB->NNUM] += Power;
		}
		int Tower = NM->Building && NM->Usage == TowerID && OB->Ready ? AIG_TowerPower() : 0;
		int Value = ValueOf( OB );
		if (!Power && !Tower && !Value)
		{
			continue;
		}
		int c = ( x >> 1 ) + ( y >> 1 ) * AIG_GRID;
		int s = Index[c];
		if (s < 0)
		{
			if (N >= AIG_MAXSPOTS)
			{
				continue;
			}
			s = N++;
			Index[c] = short( s );
			memset( &SP[s], 0, sizeof( SP[s] ) );
			Best[s] = -1;
		}
		SP[s].Power += Power;
		SP[s].Towers += Tower;
		SP[s].Value += Value;
		SP[s].Building |= NM->Building ? 1 : 0;
		if (Value > Best[s])
		{
			Best[s] = Value;
			SP[s].X = x;
			SP[s].Y = y;
			SP[s].Nation = OB->NNUM;
			SP[s].Human = !NATIONS[OB->NNUM].AI_Enabled;
		}
	}
	NSpots[NI] = N;
	OnlyHumans[NI] = N > 0;
	AnyHuman[NI] = false;
	for (int i = 0; i < N; i++)
	{
		OnlyHumans[NI] = OnlyHumans[NI] && ( !SP[i].Building || SP[i].Human );
		AnyHuman[NI] = AnyHuman[NI] || ( SP[i].Building && SP[i].Human );
	}
}

//A new pause: who is attacking a human player goes back. Home: where to, or
//null for troops on a foreign coast who have nowhere to go.
static int CallBack( int NI, const AigArmy* Arm, int N, const int* Home )
{
	int Called = 0;
	for (int i = 0; i < N; i++)
	{
		AigArmyState* St = &Brain[NI].Army[Arm[i].Id];
		if (St->State != AIG_ATTACK || !HumanAt( NI, St->X, St->Y ))
		{
			continue;
		}
		St->State = Home ? AIG_RETREAT : AIG_GATHER;
		St->X = Home ? Home[0] : Arm[i].X;
		St->Y = Home ? Home[1] : Arm[i].Y;
		St->Since = tmtmt;
		St->Quiet = St->Stuck = 0;
		Called++;
	}
	return Called;
}

static int CountAttackers( int NI, const AigArmy* Arm, int N )
{
	int U = 0;
	for (int i = 0; i < N; i++)
	{
		const AigArmyState* St = &Brain[NI].Army[Arm[i].Id];
		U += St->State == AIG_ATTACK && HumanAt( NI, St->X, St->Y ) ? Arm[i].Units : 0;
	}
	return U;
}

static void UpdateMix( City* CT, Nation* NT );

//Front: only the buildings of the forward base, or only the others
static int CollectOwn( byte NI, int* OX, int* OY, bool Front )
{
	static byte Seen[AIG_GRID * AIG_GRID];
	memset( Seen, 0, sizeof( Seen ) );
	int NOwn = 0;
	int N = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < N && NOwn < AIG_MAXOWN; i++)
	{
		if (Units[i] == 0xFFFF)
		{
			continue;
		}
		OneObject* OB = Group[Units[i]];
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->NewBuilding || OB->newMons->Wall
			|| OB->newMons->Usage == FieldID)
		{
			continue;
		}
		int x = OB->RealX >> 12;
		int y = OB->RealY >> 12;
		if (x < 0 || y < 0 || ( x >> 1 ) >= AIG_GRID || ( y >> 1 ) >= AIG_GRID || AIO_Near( NI, x, y ) != Front)
		{
			continue;
		}
		byte* S = &Seen[( x >> 1 ) + ( y >> 1 ) * AIG_GRID];
		if (!*S)
		{
			*S = 1;
			OX[NOwn] = x;
			OY[NOwn] = y;
			NOwn++;
		}
	}
	return NOwn;
}

//The place where armies gather: about 10 cells from the town centre, on the
//way to the nearest important place of the enemy
static void UpdateRally( City* CT )
{
	int NI = CT->NI;
	if (RallyTick[NI] >= 0 && tmtmt >= RallyTick[NI] && tmtmt - RallyTick[NI] < kRallyKeep)
	{
		return;
	}
	int hx = CT->CenterX >> 1;
	int hy = CT->CenterY >> 1;
	RallyX[NI] = hx;
	RallyY[NI] = hy;
	RallyTick[NI] = tmtmt;
	int Home = GetTopology( ( hx << 8 ) + 128, ( hy << 8 ) + 128 );
	if (Home >= NAreas)
	{
		return;
	}
	int BestD = 0x7FFFFFFF;
	int Goal = -1;
	for (int i = 0; i < NSpots[NI]; i++)
	{
		const AigSpot& S = Spots[NI][i];
		if (S.Value < 40)
		{
			continue;
		}
		int D = AIG_CellsBetween( hx, hy, S.X, S.Y, 0 );
		if (D >= 0 && D < BestD)
		{
			BestD = D;
			Goal = GetTopology( ( S.X << 8 ) + 128, ( S.Y << 8 ) + 128 );
		}
	}
	if (OverseasSince[NI] >= 0 && Goal < 0)
	{//The army will leave by ferry: half way to the nearest beach
		int Near = 0x7FFFFFFF;
		for (int i = 0; i < NCost; i++)
		{
			int cx = COSTPL[i].xc >> 4;
			int cy = COSTPL[i].yc >> 4;
			int D = AIG_Dist( cx - hx, cy - hy );
			if (D < Near && D >= 6 && COSTPL[i].Island == CT->MyIsland && AIG_CellsBetween( hx, hy, cx, cy, 0 ) >= 0)
			{
				Near = D;
				Goal = GetTopology( ( ( hx + cx ) << 7 ) + 128, ( ( hy + cy ) << 7 ) + 128 );
			}
		}
		if (Near > 40 || Goal < 0 || Goal >= NAreas || LinksDist[Home * NAreas + Goal] >= 0xFFFE)
		{
			return;
		}
		RallyX[NI] = TopMap[Goal].x >> 2;
		RallyY[NI] = TopMap[Goal].y >> 2;
		return;
	}
	int T = Home;
	for (int n = 0; Goal >= 0 && n < 64 && T != Goal; n++)
	{
		int Next = MotionLinks[T * NAreas + Goal];
		if (Next >= NAreas || LinksDist[Next * NAreas + Home] > 48
			|| LinksDist[Next * NAreas + Home] * 3 > BestD * 4)
		{//far enough out, or already a third of the way
			break;
		}
		T = Next;
	}
	if (T != Home)
	{
		RallyX[NI] = TopMap[T].x >> 2;
		RallyY[NI] = TopMap[T].y >> 2;
	}
}

static void ArmyStats( AI_Army* AR, AigArmy* A )
{
	memset( A, 0, sizeof( *A ) );
	for (int b = 0; b < AR->NExBrigs; b++)
	{
		Brigade* BR = AR->ExBrigs[b].Brig;
		for (int j = 0; BR && j < BR->NMemb; j++)
		{
			if (BR->Memb[j] == 0xFFFF)
			{
				continue;
			}
			OneObject* OB = Group[BR->Memb[j]];
			if (OB && OB->Serial == BR->MembSN[j] && !OB->Sdoxlo)
			{
				int C = AIG_ClassOf( OB->newMons );
				if (C >= 0)
				{
					A->Units++;
					A->Class[C]++;
					A->Power += AIG_UnitPower( C, OB->MaxLife );
				}
			}
		}
	}
}

static void Report( City* CT, const AigArmy* Arm, int NA )
{
	static const char* Names[4] = { "gather", "attack", "defend", "retreat" };
	int NI = CT->NI;
	int Units[4] = { 0, 0, 0, 0 };
	int Class[AIG_NCLASSES];
	memset( Class, 0, sizeof( Class ) );
	for (int i = 0; i < NA; i++)
	{
		Units[Brain[NI].Army[Arm[i].Id].State] += Arm[i].Units;
		for (int c = 0; c < AIG_NCLASSES; c++)
		{
			Class[c] += Arm[i].Class[c];
		}
	}
	int Enemy = 0;
	for (int i = 0; i < NSpots[NI]; i++)
	{
		Enemy += Spots[NI][i].Power;
	}
	char t[256];
	sprintf( t, "status: %d armies, units %s %d, %s %d, %s %d, %s %d; waiting %d, garrison %d; enemy strength %d",
		NA, Names[0], Units[0], Names[1], Units[1], Names[2], Units[2], Names[3], Units[3],
		int( CT->Agressors.NMemb ), int( CT->Guards.NMemb + CT->Defenders.NMemb + CT->FreeArmy.NMemb ), Enemy );
	LogLine( NI, t );
	const int* E = EnemyClass[NI];
	sprintf( t, "enemy mix: melee %d, shooters %d, grenadiers %d, light cavalry %d, heavy cavalry %d, dragoons %d, artillery %d",
		E[0], E[1], E[2], E[3], E[4], E[5], E[6] );
	LogLine( NI, t );
	sprintf( t, "mix: melee %d, shooters %d, grenadiers %d, light cavalry %d, heavy cavalry %d, dragoons %d, artillery %d; rally %d,%d",
		Class[0], Class[1], Class[2], Class[3], Class[4], Class[5], Class[6], RallyX[NI], RallyY[NI] );
	LogLine( NI, t );
}

//Do the two places belong to different pieces of land? Walls do not count:
//the ground map does not know them.
static bool WaterBetween( int x1, int y1, int x2, int y2 )
{
	int N = AIG_Dist( x1 - x2, y1 - y2 ) * 4 + 1;
	int Wet = 0;
	for (int i = 0; i <= N; i++)
	{
		int tx = ( ( x1 * ( N - i ) + x2 * i ) << 2 ) / N;
		int ty = ( ( y1 * ( N - i ) + y2 * i ) << 2 ) / N;
		if (tx >= 0 && ty >= 0 && tx < WTopLx && ty < WTopLx && WTopRef[tx + ( ty << TopSH )] < 0xFFFE)
		{
			Wet++;
		}
	}
	return Wet >= 4;
}

static bool Ordinary( AI_Army* AR )
{
	return AR->Enabled && !AR->SpecialOrder && AR->NExBrigs && AIG_HasBattleOrder( AR ) && AR->TopPos >= 0 && AR->TopPos < NAreas;
}

//Is this an army the general can lead from home?
static bool Leadable( City* CT, AI_Army* AR )
{
	return Ordinary( AR ) && AIG_Linked( AR->TopPos, AIG_TopAt( CT->CenterX >> 1, CT->CenterY >> 1 ) );
}

//Can any enemy town be reached on foot?
static void UpdateOverseas( City* CT )
{
	int NI = CT->NI;
	int hx = CT->CenterX >> 1;
	int hy = CT->CenterY >> 1;
	bool Enemy = false;
	bool Reach = false;
	//A mine or a bridgehead of his on our island is not his town: only who has
	//at least a third of his buildings in reach lives here
	int All[8], Near[8];
	memset( All, 0, sizeof( All ) );
	memset( Near, 0, sizeof( Near ) );
	for (int i = 0; i < NSpots[NI]; i++)
	{
		const AigSpot& S = Spots[NI][i];
		if (S.Building && S.Value > 0)
		{
			Enemy = true;
			All[S.Nation & 7]++;
			Near[S.Nation & 7] += AIG_CellsBetween( hx, hy, S.X, S.Y, 0 ) >= 0;
		}
	}
	for (int e = 0; e < 7; e++)
	{
		Reach = Reach || ( Near[e] && Near[e] * 3 >= All[e] );
	}
	if (Enemy && !Reach)
	{//Behind a closed wall is not beyond the sea: is he on another island?
		memset( Near, 0, sizeof( Near ) );
		for (int i = 0; i < NSpots[NI]; i++)
		{
			const AigSpot& S = Spots[NI][i];
			if (S.Building && S.Value > 0)
			{
				Near[S.Nation & 7] += !WaterBetween( hx, hy, S.X, S.Y );
			}
		}
		for (int e = 0; e < 7; e++)
		{
			Reach = Reach || ( Near[e] && Near[e] * 3 >= All[e] );
		}
	}
	if (!Enemy || Reach)
	{
		OverseasSince[NI] = -1;
	}
	else if (OverseasSince[NI] < 0)
	{
		OverseasSince[NI] = tmtmt;
		RallyTick[NI] = -1;
		LogLine( NI, "nobody can be reached on foot: port, ferries, landing" );
	}
}

//When is the army strong enough to go on board, and when are enough gone?
static void UpdateEmbark( City* CT, const AigArmy* Arm, int NA )
{
	int NI = CT->NI;
	HomeUnits[NI] = 0;
	HomePower[NI] = 0;
	int Fighting = 0;
	for (int i = 0; i < NA; i++)
	{
		int S = Brain[NI].Army[Arm[i].Id].State;
		if (S == AIG_GATHER)
		{
			HomeUnits[NI] += Arm[i].Units;
			HomePower[NI] += Arm[i].Power;
		}
		Fighting += S == AIG_DEFEND ? Arm[i].Units : 0;
	}
	//A few raiders do not hold up a large army
	const bool Danger = Fighting * 4 > HomeUnits[NI];
	bool Go = Embark[NI];
	int hx, hy;
	const bool Help = AIH_Beach( byte( NI ), &hx, &hy );
	int Need = 60 + ( tmtmt / 1000 > 60 ? 60 : tmtmt / 1000 );
	if (AIO_Held( byte( NI ) ))
	{//Reinforcements for a base that stands
		Need = 45;
	}
	if (Help)
	{//Somebody has called for help: at once, and nobody else goes on board
		Go = AIH_Wanted( byte( NI ) );
	}
	else if (!Go)
	{
		//If the sea belongs to the enemy, the ferries would be sunk at the pier.
		//But nobody waits for better times forever.
		Go = HomeUnits[NI] >= Need && ( !AIE_SeaTooDangerous( CT ) || tmtmt / ( 2 * kMinute ) % 4 == 0 );
	}
	if (HomeUnits[NI] < 15 || Danger || PeaceTimeLeft || OverseasSince[NI] < 0
		|| ( !Help && LandingPause( NI ) && AIG_TruceLeft( &Truce, tmtmt ) > kBoarding )
		|| ( !Help && AID_Stance( byte( NI ) ) == 1 ))
	{
		Go = false;
	}
	if (Go != Embark[NI])
	{
		Embark[NI] = Go;
		char t[100];
		sprintf( t, Go ? "embarkation starts, %d units ready" : "embarkation ends, %d units stay", HomeUnits[NI] );
		LogLine( NI, t );
	}
}

static int FirstFerry( City* CT );
static bool PlanLanding( City* CT, OneObject* Ferry, int Power );
static void FillPlan( int NI, AigInput* In );
static bool WaitForDiversion( int NI );
static void Compare( City* CT );

//How much of the fleet is at the landing place?
static void UpdateEscort( City* CT )
{
	int NI = CT->NI;
	int bx, by;
	Escort[NI] = 0;
	if (!AIO_Beach( byte( NI ), &bx, &by ))
	{
		return;
	}
	int All = 0;
	int There = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : 0;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->newMons->LockType || OB->newMons->Transport || OB->newMons->Building)
		{
			continue;
		}
		int F = GetShipForce( OB->newMons->Usage );
		All += F;
		There += AIG_Dist( ( OB->RealX >> 12 ) - bx, ( OB->RealY >> 12 ) - by ) <= 14 ? F : 0;
	}
	Escort[NI] = All ? There * 100 / All : 100;
}

void AIG_City( City* CT )
{
	int NI = CT->NI;
	AigBrain* B = &Brain[NI];
	if (B->LastThink >= 0 && tmtmt >= B->LastThink && tmtmt - B->LastThink < kThinkTicks)
	{
		return;
	}
	if (B->LastThink < 0)
	{
		LogLine( NI, "=== the general takes command" );
	}

	static AigArmy Arm[AIG_MAXARMIES];
	static AigOrder Ord[AIG_MAXARMIES];
	static AigArmy Far[AIG_MAXARMIES];
	static AigOrder FarOrd[AIG_MAXARMIES];
	static int OX[AIG_MAXOWN], OY[AIG_MAXOWN];
	static AigArmy Front[AIG_MAXARMIES];
	static AigOrder FrontOrd[AIG_MAXARMIES];
	static AigArmy Aid[AIG_MAXARMIES];
	static AigOrder AidOrd[AIG_MAXARMIES];

	CollectSpots( byte( NI ) );
	UpdateOverseas( CT );
	UpdateRally( CT );
	//The town is given up: the army covers the settlers
	bool Flight = false;
	{
		int rx, ry;
		if (!AIR_Sea( byte( NI ) ) && AIR_Place( byte( NI ), &rx, &ry )
			&& AIG_Linked( AIG_TopAt( CT->CenterX >> 1, CT->CenterY >> 1 ), AIG_TopAt( rx, ry ) ))
		{
			Flight = true;
			RallyX[NI] = rx;
			RallyY[NI] = ry;
			RallyTick[NI] = -1; //anew as soon as this is over
		}
	}
	int NA = 0;
	int NF = 0;
	int NB = 0;
	int NH = 0;
	int bx = 0;
	int by = 0;
	int ax = 0;
	int ay = 0;
	AIO_Find( CT );
	const bool HasBase = AIO_Place( byte( NI ), &bx, &by );
	const bool SeaBase = AIO_Sea( byte( NI ) );
	const int BaseTop = HasBase ? AIG_TopAt( bx, by ) : -1;
	const bool HasAid = AIH_Place( byte( NI ), &ax, &ay );
	const bool SeaAid = AIH_Sea( byte( NI ) );
	const int AidTop = HasAid ? AIG_TopAt( ax, ay ) : -1;
	for (int i = 0; i < MaxArm && i < AIG_MAXARMIES; i++)
	{
		AI_Army* AR = CT->ARMS + i;
		Led[NI][i] = Leadable( CT, AR );
		//Who belongs to the forward base?
		const bool There = HasBase && Ordinary( AR ) && AIG_Linked( AR->TopPos, BaseTop );
		//Who protects a friend? Whoever landed on his island, or was sent there
		if (!HasAid || !Ordinary( AR ) || !AIG_Linked( AR->TopPos, AidTop ))
		{
			Helps[NI][i] = false;
		}
		else if (SeaAid && !Led[NI][i] && !There)
		{
			Helps[NI][i] = true;
		}
		if (Helps[NI][i])
		{
			AtFront[NI][i] = false;
			Away[NI][i] = SeaAid;
			Led[NI][i] = true;
			ArmyStats( AR, &Aid[NH] );
			Aid[NH].Id = i;
			Aid[NH].X = AR->x >> 8;
			Aid[NH].Y = AR->y >> 8;
			NH++;
			continue;
		}
		if (!There)
		{
			AtFront[NI][i] = false;
		}
		else if (SeaBase ? !Led[NI][i] : AIG_Dist( ( AR->x >> 8 ) - bx, ( AR->y >> 8 ) - by ) <= 12)
		{
			AtFront[NI][i] = true;
		}
		if (AtFront[NI][i])
		{
			Away[NI][i] = SeaBase;
			Led[NI][i] = true;
			ArmyStats( AR, &Front[NB] );
			Front[NB].Id = i;
			Front[NB].X = AR->x >> 8;
			Front[NB].Y = AR->y >> 8;
			NB++;
			continue;
		}
		if (Led[NI][i])
		{
			ArmyStats( AR, &Arm[NA] );
			Arm[NA].Id = i;
			Arm[NA].X = AR->x >> 8;
			Arm[NA].Y = AR->y >> 8;
			NA++;
		}
		Away[NI][i] = !Led[NI][i] && Ordinary( AR );
		if (Away[NI][i])
		{
			Led[NI][i] = true;
			ArmyStats( AR, &Far[NF] );
			Far[NF].Id = i;
			Far[NF].X = AR->x >> 8;
			Far[NF].Y = AR->y >> 8;
			NF++;
		}
	}

	AigInput In;
	memset( &In, 0, sizeof( In ) );
	In.Tick = tmtmt;
	In.Peace = PeaceTimeLeft != 0;
	In.Difficulty = CT->Difficulty;
	In.RallyX = RallyX[NI];
	In.RallyY = RallyY[NI];
	In.HomeX = CT->CenterX >> 1;
	In.HomeY = CT->CenterY >> 1;
	In.Stance = AID_Stance( byte( NI ) );
	In.TargetNation = AID_PreferredEnemy( byte( NI ) );
	In.SizeFactor = AID_ArmySizeFactor( byte( NI ) );
	FillPlan( NI, &In );
	In.Spots = Spots[NI];
	In.NSpots = NSpots[NI];
	In.Armies = Arm;
	In.NArmies = NA;
	In.OwnX = OX;
	In.OwnY = OY;
	In.NOwn = CollectOwn( byte( NI ), OX, OY, false );
	//While there is a forward base, the attacks start there; the army at home
	//only guards the town and sends reinforcements
	const bool Wait = WaitForDiversion( NI );
	In.Hold = ( HasBase && !SeaBase ) || Wait;
	In.MayBase = AIO_MayPlan( byte( NI ) ) && OverseasSince[NI] < 0 && CT->UnitAmount[CT->Nat->UID_PEASANT] >= 60;
	In.WallX = -1;
	bool Reachable = false;
	for (int i = 0; i < NSpots[NI] && !Reachable; i++)
	{
		Reachable = Spots[NI][i].Value > 0
			&& AIG_CellsBetween( RallyX[NI], RallyY[NI], Spots[NI][i].X, Spots[NI][i].Y, 0 ) >= 0;
	}
	if (!Reachable && NSpots[NI] && !In.Peace)
	{
		int wx = ( RallyX[NI] << 8 ) + 128;
		int wy = ( RallyY[NI] << 8 ) + 128;
		if (FindNearestWall( &wx, &wy, byte( NI ) ))
		{//The nearest place in front of the wall we can walk to
			for (int k = 0; k <= 8 && In.WallX < 0; k++)
			{
				int x = ( wx >> 8 ) + ( RallyX[NI] - ( wx >> 8 ) ) * k / 16;
				int y = ( wy >> 8 ) + ( RallyY[NI] - ( wy >> 8 ) ) * k / 16;
				if (AIG_CellsBetween( RallyX[NI], RallyY[NI], x, y, 0 ) >= 0)
				{
					In.WallX = x;
					In.WallY = y;
				}
			}
		}
	}
	In.Distance = &AIG_CellsBetween;
	In.User = B;
	In.Log = &CoreLog;
	if (Flight)
	{//Nobody runs into the lost town man by man
		In.HomeX = In.RallyX;
		In.HomeY = In.RallyY;
		In.NOwn = 0;
		In.Hold = 1;
		In.MayBase = 0;
		In.WallX = -1;
	}
	CollectGuns( CT );
	UpdateTruce( NI );
	if (Pausing( NI ))
	{//Humans are no targets now, but whoever comes near is fought as always
		if (CalledBack[NI] != Truce.Since)
		{
			CalledBack[NI] = Truce.Since;
			if (SeaBase && !AIO_Held( byte( NI ) ) && !OnlyHumans[NI] && HumanAt( NI, bx, by ))
			{//Now against the other computer players
				AIO_Cancel( CT, "pause, no landing at a human player" );
				AIG_TurnFerries( CT );
			}
			const int Home[2] = { In.RallyX, In.RallyY };
			const int Base[2] = { bx, by };
			int N = CallBack( NI, Arm, NA, Home ) + CallBack( NI, Front, NB, Base ) + CallBack( NI, Far, NF, 0 );
			if (N)
			{
				char t[100];
				sprintf( t, "waves: %d armies break off their attack", N );
				LogLine( NI, t );
			}
		}
		In.Spots = Targets( NI );
		In.WallX = -1;
	}
	AIG_Think( B, In, Ord );
	UpdateEmbark( CT, Arm, NA );
	int AidUnits = 0;
	int AidArrived = 0;
	bool AidThought = false;
	for (int i = 0; i < NH; i++)
	{
		AidUnits += Aid[i].Units;
		AidArrived += AIG_Dist( Aid[i].X - ax, Aid[i].Y - ay ) <= 14 ? Aid[i].Units : 0;
	}
	if (NH && AIH_Active( byte( NI ) ))
	{//The buildings of the friend are protected like the own ones
		static int HX[AIG_MAXOWN], HY[AIG_MAXOWN];
		AigInput Friend = In;
		Friend.Armies = Aid;
		Friend.NArmies = NH;
		Friend.RallyX = Friend.HomeX = ax;
		Friend.RallyY = Friend.HomeY = ay;
		Friend.OwnX = HX;
		Friend.OwnY = HY;
		Friend.NOwn = AIH_Buildings( byte( NI ), HX, HY, AIG_MAXOWN );
		Friend.Front = 1;
		Friend.Hold = 1;
		Friend.MayBase = 0;
		Friend.WallX = -1;
		const int Wait = B->WaitFront;
		AIG_Think( B, Friend, AidOrd );
		B->WaitFront = Wait;
		AidThought = true;
	}
	AIH_Step( CT, HomePower[NI], AidUnits, AidArrived );
	if (AIH_Wanted( byte( NI ) ) && !AIH_Sea( byte( NI ) ) && !In.Peace)
	{//On foot: whole armies that have nothing else to do
		for (int i = 0; i < NA && AIH_Wanted( byte( NI ) ); i++)
		{
			AigArmyState* St = &B->Army[Arm[i].Id];
			if (St->State != AIG_GATHER || Ord[i].MergeInto >= 0 || Arm[i].Units < 20
				|| !AIH_Place( byte( NI ), &ax, &ay ))
			{
				continue;
			}
			Helps[NI][Arm[i].Id] = true;
			St->X = ax;
			St->Y = ay;
			AidUnits += Arm[i].Units;
			AIH_Sent( byte( NI ), Arm[i].Units );
			AIH_Step( CT, HomePower[NI], AidUnits, AidArrived );
		}
	}
	int sx, sy;
	const bool Rescue = AIH_Beach( byte( NI ), &sx, &sy );
	if (B->SiteWish)
	{
		B->SiteWish = 0;
		int x, y;
		if (AIG_FindSite( CT, RallyX[NI], RallyY[NI], B->SiteX, B->SiteY, &x, &y ))
		{
			AIO_Plan( CT, x, y, false, 0, 0 );
		}
		else
		{//The usual attack from home then
			AIO_Pause( byte( NI ), 5000 );
		}
	}
	else if (Embark[NI] && !Rescue && OverseasSince[NI] >= 0 && AIO_MayPlan( byte( NI ) ))
	{//The place is chosen before the ferries are full: the fleet goes ahead
		int Ferry = FirstFerry( CT );
		if (Ferry >= 0)
		{
			PlanLanding( CT, Group[Ferry], HomePower[NI] < 5000 ? HomePower[NI] : 5000 );
		}
	}
	AIG_FleetCare( CT );
	UpdateEscort( CT );
	int AtBase = 0;
	for (int i = 0; i < NB; i++)
	{
		AtBase += AIG_Dist( Front[i].X - bx, Front[i].Y - by ) <= 11 ? Front[i].Power : 0;
	}
	if (NB)
	{//The same rules as at home, with the base as home
		In.Armies = Front;
		In.NArmies = NB;
		In.RallyX = In.HomeX = bx;
		In.RallyY = In.HomeY = by;
		In.NOwn = CollectOwn( byte( NI ), OX, OY, true );
		if (In.NOwn < AIG_MAXOWN)
		{
			OX[In.NOwn] = bx;
			OY[In.NOwn] = by;
			In.NOwn++;
		}
		In.Front = 1;
		In.MayBase = 0;
		In.WallX = -1;
		In.Stance = In.Stance == 1 ? 0 : In.Stance;
		//First build, then attack; but not forever if the peasants are gone
		In.Hold = Wait || !AIO_Held( byte( NI ) ) || ( !AIO_Ready( byte( NI ) ) && AIO_Age( byte( NI ) ) < 7000 );
		AIG_Think( B, In, FrontOrd );
		In.Front = 0;
		In.Hold = 0;
	}
	AIO_Step( CT, AtBase );
	if (HasBase && !SeaBase && !AIO_Sea( byte( NI ) ) && AIO_Active( byte( NI ) ))
	{//Reinforcements march in groups, not man by man
		for (int i = 0; i < NA; i++)
		{
			AigArmyState* St = &B->Army[Arm[i].Id];
			if (St->State == AIG_GATHER && !Helps[NI][Arm[i].Id] && Ord[i].MergeInto < 0 && Arm[i].Units >= 36 && !In.Peace
				&& AID_Stance( byte( NI ) ) != 1 && AIG_Dist( Arm[i].X - RallyX[NI], Arm[i].Y - RallyY[NI] ) <= 7)
			{
				AtFront[NI][Arm[i].Id] = true;
				St->X = bx;
				St->Y = by;
			}
		}
	}
	if (NF)
	{
		In.Armies = Far;
		In.NArmies = NF;
		In.Peace = In.Peace || ( Pausing( NI ) && OnlyHumans[NI] );
		AIG_ThinkAway( B, In, FarOrd );
	}
	SeaUnits[NI] = 0;
	//Who throws the enemy off the own island does not attack him: 2100 men tore
	//down one building there, and that was the wave
	AttackUnits[NI] = ( OverseasSince[NI] >= 0 ? 0 : CountAttackers( NI, Arm, NA ) ) + CountAttackers( NI, Front, NB ) + CountAttackers( NI, Far, NF );
	if (SeaBase && !Rescue && AnyHuman[NI] && HumanAt( NI, bx, by ) && !AIR_Sea( byte( NI ) ))
	{//A landing is one attack from the first ferry to the last: the pause does
		//not begin while the second crossing is on its way
		SeaUnits[NI] = AIG_MenAtSea( CT );
		AttackUnits[NI] += SeaUnits[NI];
		for (int i = 0; i < NB && Truce.State == AIG_WAVE; i++)
		{
			const AigArmyState* St = &B->Army[Front[i].Id];
			AttackUnits[NI] += St->State == AIG_ATTACK && HumanAt( NI, St->X, St->Y ) ? 0 : Front[i].Units;
		}
	}
	AttackTick[NI] = tmtmt;

	if (tmtmt < LastReport[NI] || tmtmt - LastReport[NI] >= 1500)
	{
		LastReport[NI] = tmtmt;
		Report( CT, Arm, NA );
		Compare( CT );
		char t[400];
		AIB_Report( CT, t );
		LogLine( NI, t );
		AIE_Report( CT, t );
		LogLine( NI, t );
		AIE_ReportNavy( CT, t );
		LogLine( NI, t );
		AIG_FleetReport( CT, t );
		if (t[0])
		{
			LogLine( NI, t );
		}
		AIG_FerryReport( CT, t );
		if (t[0])
		{
			LogLine( NI, t );
		}
		AIE_ReportGuns( CT, t );
		LogLine( NI, t );
		int Units = 0;
		int Power = 0;
		for (int i = 0; i < NB; i++)
		{
			Units += Front[i].Units;
			Power += Front[i].Power;
		}
		if (PeaceTimeLeft)
		{
			sprintf( t, "waves: peace time, %d seconds left", PeaceTimeLeft );
			LogLine( NI, t );
		}
		if (Truce.State == AIG_PAUSE)
		{
			sprintf( t, "waves: pause, %d ticks left", AIG_TruceLeft( &Truce, tmtmt ) );
			LogLine( NI, t );
		}
		AIH_Report( CT, t );
		if (t[0])
		{
			LogLine( NI, t );
		}
		AIR_Report( CT, t );
		if (t[0])
		{
			LogLine( NI, t );
		}
		AIO_Report( CT, t );
		sprintf( t + strlen( t ), "; soldiers %d (%d) in %d armies, escort %d%%", Units, Power, NB, Escort[NI] );
		LogLine( NI, t );
		if (OverseasSince[NI] >= 0 || NF)
		{
			int Units = 0;
			for (int i = 0; i < NF; i++)
			{
				Units += Far[i].Units;
			}
			sprintf( t, "overseas: nobody in reach on foot %d, embarking %d, stance %d (adviser %d), ferries wanted %d, landed armies %d with %d units",
				OverseasSince[NI] >= 0 ? 1 : 0, Embark[NI] ? 1 : 0, AID_Stance( byte( NI ) ), AI_Directive[NI][AID_STANCE],
				AIG_FerriesWanted( CT ), NF, Units );
			LogLine( NI, t );
		}
	}
	for (int i = 0; i < NF; i++)
	{
		if (FarOrd[i].MergeInto >= 0 && !AIG_InBattle( CT->ARMS + Far[i].Id ))
		{
			AIG_MergeArmies( CT, FarOrd[i].MergeInto, Far[i].Id );
			Led[NI][Far[i].Id] = false;
		}
	}
	for (int i = 0; i < NH && AidThought; i++)
	{
		if (AidOrd[i].MergeInto >= 0 && !AIG_InBattle( CT->ARMS + Aid[i].Id ))
		{
			AIG_MergeArmies( CT, AidOrd[i].MergeInto, Aid[i].Id );
			Led[NI][Aid[i].Id] = false;
		}
	}
	for (int i = 0; i < NB; i++)
	{
		if (FrontOrd[i].MergeInto >= 0 && !AIG_InBattle( CT->ARMS + Front[i].Id ))
		{
			AIG_MergeArmies( CT, FrontOrd[i].MergeInto, Front[i].Id );
			Led[NI][Front[i].Id] = false;
		}
	}
	for (int i = 0; i < NA; i++)
	{
		if (Ord[i].MergeInto >= 0 && !AIG_InBattle( CT->ARMS + Arm[i].Id ))
		{
			AIG_MergeArmies( CT, Ord[i].MergeInto, Arm[i].Id );
			Led[NI][Arm[i].Id] = false;
		}
	}
}

bool AIG_Overseas( byte NI )
{
	return NI < 7 && AIG_Active( NI ) && OverseasSince[NI] >= 0;
}

int AIG_FerriesWanted( City* CT )
{
	int NI = CT->NI;
	if (OverseasSince[NI] < 0)
	{
		return 0;
	}
	//The first one early: it takes a while to get to the beach
	//Several at once: a landing with one ferry full of men is hopeless
	//2000 men who wait at home are no help to 500 on the beach
	int Most = ( CT->Difficulty >= 2 ? 14 : 8 ) * AIB_Level( byte( NI ) ) / 100;
	Most = Most < 3 ? 3 : ( Most > 14 ? 14 : Most );
	int Want = HomeUnits[NI] < 40 ? 1 : 3 + HomeUnits[NI] / 130;
	return Want > Most ? Most : Want;
}

bool AIG_Embarking( City* CT )
{
	return Embark[CT->NI];
}

OneObject* AIG_NextPassenger( City* CT )
{
	int NI = CT->NI;
	if (!Embark[NI])
	{
		return 0;
	}
	//One of each kind in turn: every ferry carries a mixed force
	for (int n = 0; n < AIG_NCLASSES; n++)
	{
		int Class = BoardClass[NI];
		BoardClass[NI] = ( Class + 1 ) % AIG_NCLASSES;
		for (int a = 0; a < MaxArm && a < AIG_MAXARMIES; a++)
		{
			AI_Army* AR = CT->ARMS + a;
			if (!AR->Enabled || !Led[NI][a] || Away[NI][a] || Brain[NI].Army[a].State != AIG_GATHER)
			{
				continue;
			}
			for (int b = 0; b < AR->NExBrigs; b++)
			{
				Brigade* BR = AR->ExBrigs[b].Brig;
				//From the end: officer and drummer are the first members
				for (int j = BR ? BR->NMemb - 1 : -1; j >= 0; j--)
				{
					OneObject* OB = BR->Memb[j] != 0xFFFF ? Group[BR->Memb[j]] : 0;
					if (OB && OB->Serial == BR->MembSN[j] && !OB->Sdoxlo && !OB->UnlimitedMotion
						&& AIG_ClassOf( OB->newMons ) == Class)
					{
						return OB;
					}
				}
			}
		}
	}
	return 0;
}

bool AIG_IsBadBeach( City* CT, int Place )
{
	for (int i = 0; i < AIG_MAXBAD; i++)
	{
		const int Bad = BadPlace[CT->NI][i];
		if (BadUntil[CT->NI][i] > tmtmt && Bad >= 0 && Bad < NCost
			&& AIG_Dist( COSTPL[Bad].xc - COSTPL[Place].xc, COSTPL[Bad].yc - COSTPL[Place].yc ) <= BadArea[CT->NI][i])
		{
			return true;
		}
	}
	return false;
}

void AIG_BadBeach( City* CT, int Place, OneObject* Ferry, int Phase )
{
	int NI = CT->NI;
	if (Place < 0 || Place >= NCost)
	{
		return;
	}
	int Slot = 0;
	for (int i = 1; i < AIG_MAXBAD; i++)
	{
		Slot = BadUntil[NI][i] < BadUntil[NI][Slot] ? i : Slot;
	}
	BadPlace[NI][Slot] = Place;
	BadUntil[NI][Slot] = tmtmt + 8000;
	//At home something is built along the shore: the next place is no better.
	//Units of 16 pixels.
	BadArea[NI][Slot] = Phase ? 24 : 96;
	if (( COSTPL[Place].xc >> 4 ) == BeachX[NI] && ( COSTPL[Place].yc >> 4 ) == BeachY[NI])
	{//Then the others need not come here either
		BeachTick[NI] = -1;
	}
	char t[200];
	sprintf( t, "a ferry cannot get to its beach and tries another one (%s, at %d,%d, beach %d,%d, %d on board, order %d, lock %d)",
		Phase ? "landing" : "loading", Ferry->RealX >> 12, Ferry->RealY >> 12, COSTPL[Place].xc >> 4, COSTPL[Place].yc >> 4,
		int( Ferry->NInside ), Ferry->LocalOrder ? 1 : 0, Ferry->LLock ? 1 : 0 );
	LogLine( NI, t );
}

static int WaterArea( int x, int y )
{
	for (int r = 0; r < 8; r++)
	{
		for (int j = 0; j < Rarr[r].N; j++)
		{
			int xx = x + Rarr[r].xi[j];
			int yy = y + Rarr[r].yi[j];
			if (xx >= 0 && yy >= 0 && xx < WTopLx && yy < WTopLx && WTopRef[xx + ( yy << TopSH )] < GTOP[1].NAreas)
			{
				return WTopRef[xx + ( yy << TopSH )];
			}
		}
	}
	return -1;
}

int AIG_WaterAreaAt( int x, int y )
{
	return WaterArea( x, y );
}

bool AIG_SeaWay( int x1, int y1, int x2, int y2 )
{
	int A = WaterArea( x1, y1 );
	int B = WaterArea( x2, y2 );
	return A >= 0 && B >= 0 && ( A == B || GTOP[1].MotionLinks[A * GTOP[1].NAreas + B] < 0xFFFE );
}

//Places this ferry can go to
static AigCoast* CollectCoast( City* CT, OneObject* Ferry )
{
	static AigCoast* Coast = 0;
	static int MaxCoast = 0;
	int N = NCost;
	if (N > MaxCoast)
	{
		MaxCoast = N + 64;
		Coast = (AigCoast*) realloc( Coast, MaxCoast * sizeof( AigCoast ) );
	}
	for (int i = 0; i < N; i++)
	{
		Coast[i].X = COSTPL[i].xc >> 4;
		Coast[i].Y = COSTPL[i].yc >> 4;
		Coast[i].Free = COSTPL[i].Access && COSTPL[i].Island != CT->MyIsland
			&& ( COSTPL[i].Transport == 0xFFFF || COSTPL[i].Transport == 0 || COSTPL[i].Transport == Ferry->Index )
			&& !AIG_IsBadBeach( CT, i )
			&& AIG_SeaWay( Ferry->RealX >> 10, Ferry->RealY >> 10, COSTPL[i].xw >> 2, COSTPL[i].yw >> 2 );
	}
	//Places that other ferries of ours are heading for
	for (int b = 0; b < MaxBrig; b++)
	{
		int P = AIG_FerryTarget( CT->Brigs + b, Ferry );
		if (P >= 0 && P < N)
		{
			Coast[P].Free = 0;
		}
	}
	return Coast;
}

static int FirstFerry( City* CT )
{
	int NU = NtNUnits[CT->NI];
	word* Units = NatList[CT->NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : 0;
		if (OB && OB->NNUM == CT->NI && !OB->Sdoxlo && OB->newMons->LockType && OB->newMons->Transport)
		{
			return OB->Index;
		}
	}
	return -1;
}

static void CoastInput( City* CT, AigInput* In )
{
	memset( In, 0, sizeof( *In ) );
	In->Tick = tmtmt;
	In->Difficulty = CT->Difficulty;
	In->TargetNation = AID_PreferredEnemy( byte( CT->NI ) );
	FillPlan( CT->NI, In );
	In->Spots = Targets( CT->NI );
	In->NSpots = NSpots[CT->NI];
	if (In->TargetNation < 0 && Truce.Length > 0 && !Pausing( CT->NI ))
	{//Between two pauses it is the turn of the human players
		int Best = 0;
		for (int e = 0; e < 7; e++)
		{
			if (!NATIONS[e].AI_Enabled && EnemyPower[CT->NI][e] > Best)
			{
				Best = EnemyPower[CT->NI][e];
				In->TargetNation = e;
			}
		}
	}
	In->Distance = &AIG_CellsBetween;
}

//Chooses the beach and the place of the base behind it
static bool PlanLanding( City* CT, OneObject* Ferry, int Power )
{
	int NI = CT->NI;
	if (NoBeachSince[NI] < 0 || NoBeachSince[NI] > tmtmt)
	{
		NoBeachSince[NI] = tmtmt;
	}
	AigInput In;
	CoastInput( CT, &In );
	//The longer nothing is found, the more he dares
	int Dare = 1 + ( tmtmt - NoBeachSince[NI] ) / 1500;
	const AigCoast* Coast = CollectCoast( CT, Ferry );
	int P = AIG_ChooseCoast( In, &Brain[NI], Coast, NCost, Power * ( Dare > 10 ? 10 : Dare ), -1, -1, 0 );
	if (P < 0)
	{
		return false;
	}
	NoBeachSince[NI] = -1;
	const int px = Coast[P].X;
	const int py = Coast[P].Y;
	//Some way inland, so that the beach stays free, rather towards the enemy
	int Top = GetTopology( COSTPL[P].xc << 4, COSTPL[P].yc << 4 );
	int ex = px;
	int ey = py;
	AIG_NearestEnemy( byte( NI ), px, py, &ex, &ey );
	int Best = 1000;
	int x = px;
	int y = py;
	for (int a = 0; a < NAreas; a++)
	{
		int cx = TopMap[a].x >> 2;
		int cy = TopMap[a].y >> 2;
		int D = AIG_Dist( cx - px, cy - py );
		if (D < 3 || D > 8 || !AIG_Linked( Top, a ))
		{
			continue;
		}
		int Building;
		int Danger = Around( NI, cx, cy, 8, &Building );
		int Score = ( D > 5 ? D - 5 : 5 - D ) * 4 + AIG_Dist( cx - ex, cy - ey ) + ( Danger ? 30 : 0 ) + ( Building < 8 ? 30 : 0 );
		if (Score < Best)
		{
			Best = Score;
			x = cx;
			y = cy;
		}
	}
	AIO_Plan( CT, x, y, true, px, py );
	return true;
}

static int CountFerries( int NI )
{
	int N = 0;
	for (int i = 0; i < NtNUnits[NI]; i++)
	{
		OneObject* OB = NatList[NI][i] != 0xFFFF ? Group[NatList[NI][i]] : 0;
		N += OB && OB->NNUM == NI && !OB->Sdoxlo && OB->newMons->LockType && OB->newMons->Transport;
	}
	return N;
}

bool AIG_WaveSails( City* CT, int Loaded, int All, int Men, int Waited )
{
	int NI = CT->NI;
	int hx, hy;
	const bool Rescue = AIH_Beach( byte( NI ), &hx, &hy ) && !AIR_Sea( byte( NI ) );
	if (LandingPause( NI ) && !Rescue && !AIR_Sea( byte( NI ) ))
	{//On board already, but not yet
		RestTick[NI] = tmtmt;
		return false;
	}
	if (WaveTick[NI] >= 0 && tmtmt >= WaveTick[NI] && tmtmt - WaveTick[NI] < 400)
	{
		return true;
	}
	if (Rescue)
	{//Help comes early or not at all
		if (Loaded < All && Waited < 500)
		{
			return false;
		}
		WaveTick[NI] = tmtmt;
		AIH_Sent( byte( NI ), Men );
		return true;
	}
	if (RestTick[NI] >= 0 && RestTick[NI] <= tmtmt && tmtmt - RestTick[NI] < Waited)
	{//The time in the port during the pause does not count: they sailed without
		//the fleet that was nearly there
		Waited = tmtmt - RestTick[NI];
	}
	const bool Held = AIO_Held( byte( NI ) );
	if (AIR_Sea( byte( NI ) ))
	{//Settlers do not wait for a fleet
		return true;
	}
	//The first wave must be able to stay there; later ones may be smaller, but
	//with pauses between the waves each of them has to count
	int Fleet = AIG_FerriesWanted( CT );
	const int Alive = CountFerries( NI );
	//Six or more: do not wait for those that are still to be built
	Fleet = Alive >= 6 && Fleet > Alive ? Alive : Fleet;
	Fleet = Fleet > All ? Fleet : All;
	int Need = Held ? 2 : 4;
	Need = Fleet * 3 / 4 > Need ? Fleet * 3 / 4 : Need;
	Need = Need > Fleet ? Fleet : Need;
	if (Loaded < Need && Waited < ( Held ? 2500 : 8000 ))
	{
		return false;
	}
	//The warships clear the way first
	if (AIO_Sea( byte( NI ) ) && AIE_FleetForce( CT ) >= 10 && Escort[NI] < 40 && Waited < 9000)
	{
		return false;
	}
	WaveTick[NI] = tmtmt;
	char t[100];
	sprintf( t, "a wave puts to sea: %d ferries, %d men, escort %d%%", Loaded, Men, Escort[NI] );
	LogLine( NI, t );
	return true;
}

int AIG_FleetHome( City* CT )
{
	int NI = CT->NI;
	int hx, hy;
	if (AIH_Beach( byte( NI ), &hx, &hy ))
	{
		return -1;
	}
	if (!AllPause( NI ) || AIG_TruceLeft( &Truce, tmtmt ) <= kBoarding)
	{//The warships put to sea before the ferries
		return -1;
	}
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : 0;
		if (OB && OB->NNUM == NI && !OB->Sdoxlo && OB->NewBuilding && OB->newMons->Usage == PortID)
		{
			int A = WaterArea( OB->RealX >> 10, OB->RealY >> 10 );
			if (A >= 0)
			{
				return A;
			}
		}
	}
	return -1;
}

bool AIG_FleetReturns( City* CT, int Area )
{
	const int Home = AIG_FleetHome( CT );
	if (Home < 0 || Area < 0 || Area >= GTOP[1].NAreas || Area == Home
		|| GTOP[1].MotionLinks[Home + Area * GTOP[1].NAreas] >= 0xFFFE)
	{
		return false;
	}
	return AIG_Dist( GTOP[1].TopMap[Area].x - GTOP[1].TopMap[Home].x, GTOP[1].TopMap[Area].y - GTOP[1].TopMap[Home].y ) > 48;
}

int AIG_FleetGoal( City* CT, Brigade* BR )
{
	int NI = CT->NI;
	int bx, by;
	const int Home = AIG_FleetHome( CT );
	if (Home >= 0)
	{
		return Home;
	}
	if (!AIG_Active( byte( NI ) ) || ( !AIH_Beach( byte( NI ), &bx, &by ) && !AIO_Beach( byte( NI ), &bx, &by ) ))
	{
		return -1;
	}
	if (BR->Direction)
	{//Galleys guard the own coast, unless there is nothing else
		for (int i = 0; i < 128; i++)
		{
			int ID = CT->WaterBrigs[i];
			if (ID != 0xFFFF && CT->Brigs[ID].Enabled && CT->Brigs[ID].NMemb && !CT->Brigs[ID].Direction)
			{
				return -1;
			}
		}
	}
	int Beach = -1;
	for (int i = 0; i < NCost && Beach < 0; i++)
	{
		if (( COSTPL[i].xc >> 4 ) == bx && ( COSTPL[i].yc >> 4 ) == by)
		{
			Beach = WaterArea( COSTPL[i].xw >> 2, COSTPL[i].yw >> 2 );
		}
	}
	if (Beach < 0)
	{
		Beach = WaterArea( bx << 2, by << 2 );
	}
	if (Beach < 0)
	{
		return -1;
	}
	//Near the beach, but not in front of it: the ferries need the room
	int Best = Beach;
	int BestD = 1000;
	for (int a = 0; a < GTOP[1].NAreas; a++)
	{
		int D = AIG_Dist( ( GTOP[1].TopMap[a].x >> 2 ) - bx, ( GTOP[1].TopMap[a].y >> 2 ) - by );
		D = D > 8 ? D - 8 : ( 8 - D ) * 2;
		if (D < BestD && D <= 8 && ( a == Beach || GTOP[1].MotionLinks[Beach * GTOP[1].NAreas + a] < 0xFFFE ))
		{
			BestD = D;
			Best = a;
		}
	}
	return Best;
}

void AIG_SortUnits( City* CT )
{
	int NI = CT->NI;
	int Home = AIG_TopAt( CT->CenterX >> 1, CT->CenterY >> 1 );
	if (Home < 0)
	{
		return;
	}
	Brigade* AG = &CT->Agressors;
	for (int i = AG->NMemb - 1; i >= 0; i--)
	{
		OneObject* OB = i < AG->NMemb && AG->Memb[i] != 0xFFFF ? Group[AG->Memb[i]] : 0;
		if (!OB || OB->Serial != AG->MembSN[i] || OB->Sdoxlo || OB->UnlimitedMotion)
		{
			continue;
		}
		int Top = GetTopology( OB->RealX >> 4, OB->RealY >> 4 );
		if (Top >= NAreas)
		{
			continue;
		}
		if (!AIG_Linked( Home, Top ) || ( !AIO_Sea( byte( NI ) ) && AIO_Near( byte( NI ), OB->RealX >> 12, OB->RealY >> 12 ) ))
		{//From barracks beyond the sea or at the forward base
			CT->UnRegisterNewUnit( OB );
			if (OB->BrigadeID == 0xFFFF)
			{
				CT->Settlers.AddObject( OB );
				OB->DoNotCall = true;
			}
		}
	}
}

int AIG_LandingPlace( City* CT, OneObject* Ferry, int Waited )
{
	int NI = CT->NI;
	int bx, by;
	if (AIR_Beach( byte( NI ), &bx, &by ))
	{//The town is lost: everybody to the new shore
		AigInput Near;
		CoastInput( CT, &Near );
		return AIG_ChooseCoast( Near, 0, CollectCoast( CT, Ferry ), NCost, 0, bx, by, Waited > 2500 ? 40 : ( Waited > 800 ? 26 : 14 ) );
	}
	if (AIH_Beach( byte( NI ), &bx, &by ))
	{//A friend has called
		AigInput Near;
		CoastInput( CT, &Near );
		return AIG_ChooseCoast( Near, 0, CollectCoast( CT, Ferry ), NCost, 0, bx, by, Waited > 2500 ? 40 : 20 );
	}
	if (CT->Difficulty)
	{
		if (!AIO_Active( byte( NI ) ))
		{
			PlanLanding( CT, Ferry, Ferry->NInside * 40 );
		}
		if (!AIO_Beach( byte( NI ), &bx, &by ))
		{
			return -1;
		}
		//All to the same place, whatever happens: better to wait than to land
		//alone somewhere else
		AigInput Near;
		CoastInput( CT, &Near );
		return AIG_ChooseCoast( Near, 0, CollectCoast( CT, Ferry ), NCost, 0, bx, by, Waited > 5000 ? 60 : ( Waited > 2500 ? 26 : 14 ) );
	}
	const AigCoast* Coast = CollectCoast( CT, Ferry );
	int N = NCost;
	AigInput In;
	memset( &In, 0, sizeof( In ) );
	In.Tick = tmtmt;
	In.Difficulty = CT->Difficulty;
	In.TargetNation = AID_PreferredEnemy( byte( NI ) );
	In.Spots = Spots[NI];
	In.NSpots = NSpots[NI];
	In.Distance = &AIG_CellsBetween;
	int Power = Ferry->NInside * 16;
	int P = -1;
	if (BeachTick[NI] >= 0 && tmtmt >= BeachTick[NI] && tmtmt - BeachTick[NI] < 3000)
	{
		P = AIG_ChooseCoast( In, 0, Coast, N, Power, BeachX[NI], BeachY[NI], 14 );
	}
	if (P < 0)
	{
		//The first ferry decides for the whole wave
		int Dare = 2 + ( Waited > 0 ? Waited / 800 : 0 );
		P = AIG_ChooseCoast( In, 0, Coast, N, Power * ( Dare > 20 ? 20 : Dare ), -1, -1, 0 );
		if (P >= 0)
		{
			BeachX[NI] = Coast[P].X;
			BeachY[NI] = Coast[P].Y;
			BeachTick[NI] = tmtmt;
			char t[100];
			sprintf( t, "landing at %d,%d, %d on board of the first ferry", BeachX[NI], BeachY[NI], int( Ferry->NInside ) );
			LogLine( NI, t );
		}
	}
	return P;
}

bool AIG_LandedReady( City* CT )
{
	int NI = CT->NI;
	int N = CT->Settlers.NMemb;
	if (N != BeachCount[NI] || tmtmt < BeachSince[NI])
	{
		BeachCount[NI] = N;
		BeachSince[NI] = tmtmt;
	}
	if (!N || BeachFirst[NI] > tmtmt)
	{
		BeachFirst[NI] = tmtmt;
	}
	//At barracks somebody new comes all the time
	return N && ( N >= 80 || tmtmt - BeachSince[NI] >= 80 || tmtmt - BeachFirst[NI] >= 400 );
}

void AIG_Note( byte NI, const char* Text )
{
	LogLine( NI, Text );
}

int AIG_Mix( City* CT, int Class )
{
	UpdateMix( CT, CT->Nat );
	return Class >= 0 && Class < AIG_NCLASSES ? Mix[CT->NI][Class] : 0;
}

int AIG_ArmyPower( City* CT )
{
	Nation* NT = CT->Nat;
	int Own = 0;
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		if (CT->UnitAmount[u])
		{
			Own += CT->UnitAmount[u] * AIG_UnitPower( AIG_ClassOf( NT->Mon[u]->newMons ), NT->Mon[u]->MoreCharacter->Life );
		}
	}
	return Own;
}

int AIG_StrengthPercent( City* CT )
{
	int NI = CT->NI;
	const int Own = AIG_ArmyPower( CT );
	int Enemy = 600; //he surely has something we do not know of
	for (int e = 0; e < 7; e++)
	{
		Enemy = EnemyPower[NI][e] > Enemy ? EnemyPower[NI][e] : Enemy;
	}
	int P = Own / 10 * 100 / ( Enemy / 10 );
	return P > 1000 ? 1000 : P;
}

void AIG_ArmyCreated( City* CT, int Id )
{
	AIG_NewArmy( &Brain[CT->NI], Id, tmtmt );
	SentState[CT->NI][Id] = -1;
	AtFront[CT->NI][Id] = false;
	Helps[CT->NI][Id] = false;
	Led[CT->NI][Id] = false; //until the next AIG_City
}

bool AIG_RaidDue( City* CT )
{
	int NI = CT->NI;
	return CT->Difficulty && !PeaceTimeLeft && !AllPause( NI ) && OverseasSince[NI] < 0 && ( tmtmt < LastRaid[NI] || tmtmt - LastRaid[NI] >= kRaidPause );
}

void AIG_RaidStarted( City* CT )
{
	LastRaid[CT->NI] = tmtmt;
	LogLine( CT->NI, "cavalry raid starts" );
}

//-------------------------------------------------------------------------//

//Which kind of place is this, and how many towers guard it?
static int KindOfPlace( int NI, int x, int y, int* Towers )
{
	int Rank = 0;
	*Towers = 0;
	for (int MID = 0; MID < MAXOBJECT; MID++)
	{
		OneObject* OB = Group[MID];
		if (!OB || OB->Sdoxlo || !OB->NewBuilding || OB->NNUM > 6 || ( OB->NMask & NATIONS[NI].NMask )
			|| AIG_Dist( ( OB->RealX >> 12 ) - x, ( OB->RealY >> 12 ) - y ) > 6)
		{
			continue;
		}
		const byte Use = OB->newMons->Usage;
		*Towers += Use == TowerID;
		const int R = Use == CenterID ? 4 : ( Use == PortID ? 3 : ( Use == MineID ? 2
			: ( AID_IsArmyProducer( OB->Nat, OB->NIndex ) ? 1 : 0 ) ) );
		Rank = R > Rank ? R : Rank;
	}
	static const int Kind[5] = { 4, 3, 1, 2, 0 };
	return Kind[Rank];
}

//Can troops land near this place?
static bool ShoreNear( City* CT, int x, int y )
{
	for (int i = 0; i < NCost; i++)
	{
		const int cx = COSTPL[i].xc >> 4;
		const int cy = COSTPL[i].yc >> 4;
		if (COSTPL[i].Access && COSTPL[i].Island != CT->MyIsland && AIG_Dist( cx - x, cy - y ) <= 30
			&& AIG_CellsBetween( cx, cy, x, y, 0 ) >= 0)
		{
			return true;
		}
	}
	return false;
}

void AIG_PlanOptions( byte NI, LlmNation* Out )
{
	Out->NOptions = 0;
	Out->NOps = 0;
	if (NI > 6 || !AIG_Active( NI ))
	{
		return;
	}
	//The search takes a moment: not on every call. Only for this machine, the
	//game itself does not depend on it.
	static LlmOption Known[8][LLM_MAX_OPTIONS];
	static int NKnown[8];
	static int KnownTick[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
	City* CT = CITY + NI;
	const int hx = CT->CenterX >> 1;
	const int hy = CT->CenterY >> 1;
	if (KnownTick[NI] < 0 || tmtmt < KnownTick[NI] || tmtmt - KnownTick[NI] > 1500)
	{
		KnownTick[NI] = tmtmt;
		NKnown[NI] = 0;
		static int Worth[AIG_MAXSPOTS], Guard[AIG_MAXSPOTS];
		static bool Off[AIG_MAXSPOTS];
		const int N = NSpots[NI];
		for (int i = 0; i < N; i++)
		{
			const AigSpot& S = Spots[NI][i];
			Off[i] = !S.Building || S.Value < 20;
			Worth[i] = 0;
			Guard[i] = 0;
			for (int k = 0; k < N && !Off[i]; k++)
			{
				const int D = AIG_Dist( Spots[NI][k].X - S.X, Spots[NI][k].Y - S.Y );
				Worth[i] += D <= 6 ? Spots[NI][k].Value : 0;
				Guard[i] += D <= 7 ? Spots[NI][k].Power + Spots[NI][k].Towers : 0;
			}
		}
		for (int Try = 0; Try < 40 && NKnown[NI] < LLM_MAX_OPTIONS; Try++)
		{//In turn: the most valuable place, and the best one for its defence
			int Best = -1;
			int BestScore = 0;
			for (int i = 0; i < N; i++)
			{
				const int Score = Off[i] ? 0 : ( NKnown[NI] & 1 ? Worth[i] * 100 / ( 3 + Guard[i] / 100 ) : Worth[i] );
				if (Score > BestScore)
				{
					BestScore = Score;
					Best = i;
				}
			}
			if (Best < 0)
			{
				break;
			}
			const AigSpot& S = Spots[NI][Best];
			const int Way = AIG_CellsBetween( hx, hy, S.X, S.Y, 0 );
			const bool Possible = Way >= 0 || ShoreNear( CT, S.X, S.Y );
			for (int i = 0; i < N; i++)
			{//Every place once
				Off[i] = Off[i] || AIG_Dist( Spots[NI][i].X - S.X, Spots[NI][i].Y - S.Y ) <= ( Possible ? 14 : 5 );
			}
			if (!Possible)
			{
				continue;
			}
			LlmOption* O = &Known[NI][NKnown[NI]++];
			O->X = S.X;
			O->Y = S.Y;
			O->Owner = S.Nation;
			O->Value = Worth[Best];
			O->Defence = Guard[Best];
			O->Sea = Way < 0 ? 1 : 0;
			O->Distance = Way >= 0 ? Way : AIG_Dist( S.X - hx, S.Y - hy );
			O->Kind = KindOfPlace( NI, S.X, S.Y, &O->Towers );
			O->Beaten = AIG_MemoryAt( &Brain[NI], S.X, S.Y, tmtmt );
		}
	}
	Out->NOptions = NKnown[NI];
	memcpy( Out->Options, Known[NI], sizeof( Known[NI] ) );
	const AigBrain* B = &Brain[NI];
	for (int k = B->NOps - 1; k >= 0 && k >= B->NOps - AIG_MAXOPS && Out->NOps < LLM_MAX_OPS; k--)
	{
		const AigOp& P = B->Ops[k % AIG_MAXOPS];
		LlmOp* O = &Out->Ops[Out->NOps++];
		O->MinutesAgo = ( tmtmt - P.Tick ) / kMinute;
		O->X = P.X;
		O->Y = P.Y;
		O->Sent = P.Sent;
		O->Left = P.Left;
		O->Result = P.Result;
		O->Owner = -1;
		int Near = 9;
		for (int i = 0; i < NSpots[NI]; i++)
		{
			const int D = AIG_Dist( Spots[NI][i].X - P.X, Spots[NI][i].Y - P.Y );
			if (Spots[NI][i].Building && D < Near)
			{
				Near = D;
				O->Owner = Spots[NI][i].Nation;
			}
		}
	}
}

int AIG_Phase( int* Minutes )
{
	*Minutes = ( AIG_TruceLeft( &Truce, tmtmt ) + kMinute - 1 ) / kMinute;
	return Truce.State == AIG_PAUSE ? 2 : ( Truce.State == AIG_WAVE ? 1 : 0 );
}

//Wishes of the adviser that the general takes into account
static void FillPlan( int NI, AigInput* In )
{
	bool Diversion = false;
	In->PlanTick = AID_Plan( byte( NI ), &In->PlanX, &In->PlanY, &Diversion );
	In->Diversion = In->PlanTick && Diversion;
}

//The main attack gives a friend's diversion some minutes to begin first
static bool WaitForDiversion( int NI )
{
	int x, y;
	bool Diversion;
	if (Truce.State != AIG_CALM || !Truce.Length || tmtmt - Truce.Since > 2 * kMinute
		|| !AID_Plan( byte( NI ), &x, &y, &Diversion ) || Diversion)
	{
		return false;
	}
	for (int i = 0; i < 7; i++)
	{
		if (i != NI && NATIONS[i].AI_Enabled && NtNUnits[i] && ( NATIONS[i].NMask & NATIONS[NI].NMask )
			&& AID_Plan( byte( i ), &x, &y, &Diversion ) && Diversion && !AttackUnits[i])
		{
			return true;
		}
	}
	return false;
}

//How is this computer player doing? To compare those with and without the
//adviser. Only for the log.
static void Compare( City* CT )
{
	const int NI = CT->NI;
	const char* Advice = AID_AdviceText( byte( NI ) );
	if (!Advice[0])
	{
		return;
	}
	Nation* NT = CT->Nat;
	int Lost = 0;
	for (int u = 0; u < NT->NMon; u++)
	{
		if (AIG_ClassOf( NT->Mon[u]->newMons ) >= 0)
		{
			Lost += NT->NKilled[u];
		}
	}
	char t[240];
	sprintf( t, "compare: %s; score %d, strength %d%% of the strongest enemy, soldiers lost in the whole game %d; since the start or loading: places taken %d, attacks beaten %d of %d",
		Advice, int( CT->Account ), AIG_StrengthPercent( CT ), Lost, Brain[NI].Won, Brain[NI].Lost, Brain[NI].NOps );
	LogLine( NI, t );
	int x, y;
	bool Diversion;
	static const char* Focus[5] = { "balanced", "infantry", "cavalry", "siege", "fleet" };
	if (AID_Plan( byte( NI ), &x, &y, &Diversion ))
	{
		const int F = AID_Focus( byte( NI ) );
		sprintf( t, "plan: %s at %d,%d, focus %s, %d defeats there", Diversion ? "diversion" : "main attack", x, y,
			Focus[F < 0 || F > 4 ? 0 : F], Brain[NI].PlanTick == AID_Plan( byte( NI ), &x, &y, &Diversion ) ? Brain[NI].PlanFails : 0 );
		LogLine( NI, t );
	}
}

static AigArmyState* StateOf( AI_Army* ARM )
{
	int NI = ARM->CT->NI;
	int Id = int( ARM - ARM->CT->ARMS );
	if (Id < 0 || Id >= AIG_MAXARMIES || ARM->SpecialOrder || !Led[NI][Id] || !AIG_Active( byte( NI ) ))
	{
		return 0;
	}
	return &Brain[NI].Army[Id];
}

bool AIG_Leads( AI_Army* ARM )
{
	return StateOf( ARM ) != 0;
}

bool AIG_NoFight( AI_Army* ARM )
{
	AigArmyState* St = StateOf( ARM );
	return St && ( St->State == AIG_RETREAT || PeaceTimeLeft );
}

bool AIG_OrderChanged( AI_Army* ARM )
{
	AigArmyState* St = StateOf( ARM );
	if (!St)
	{
		return false;
	}
	int NI = ARM->CT->NI;
	int Id = int( ARM - ARM->CT->ARMS );
	if (SentState[NI][Id] < 0)
	{
		return false;
	}
	return SentState[NI][Id] != St->State
		|| AIG_Dist( SentX[NI][Id] - St->X, SentY[NI][Id] - St->Y ) > 5;
}

bool AIG_ArmyStep( AI_Army* ARM )
{
	AigArmyState* St = StateOf( ARM );
	int NI = ARM->CT->NI;
	int Id = int( ARM - ARM->CT->ARMS );
	if (!St)
	{
		//Not assigned yet: wait for the next AIG_City
		if (!AIG_Active( byte( NI ) ) || ARM->SpecialOrder)
		{
			return false;
		}
		if (ARM->TopPos == -1)
		{
			ARM->Parad();
			return true;
		}
		return Ordinary( ARM );
	}

	//The armies take turns
	if (( ( tmtmt >> 3 ) + Id ) % ( kStepTicks / 8 ))
	{
		return true;
	}
	ARM->Parad();
	if (ARM->TopPos < 0 || ARM->TopPos >= NAreas)
	{
		return true;
	}
	int ax = ARM->x >> 8;
	int ay = ARM->y >> 8;

	//Enemies near: fight, unless on the retreat
	if (St->State != AIG_RETREAT && !PeaceTimeLeft)
	{
		bool Enemy = false;
		for (int i = 0; i < NSpots[NI] && !Enemy; i++)
		{
			const AigSpot& S = Spots[NI][i];
			Enemy = ( S.Power > 0 || ( S.Value > 0 && St->State == AIG_ATTACK ) )
				&& AIG_Dist( S.X - ax, S.Y - ay ) <= kFightDist;
		}
		if (Enemy)
		{
			AIG_Fight( ARM );
			if (AIG_InBattle( ARM ))
			{
				return true;
			}
		}
		if (St->State == AIG_ATTACK && AIG_Dist( St->X - ax, St->Y - ay ) <= kGrenadeDist)
		{
			ARM->SendGrenaders();
		}
	}

	if (St->State == AIG_ATTACK && !PeaceTimeLeft
		&& Besieges( NI, Id, St, AIG_Dist( St->X - ax, St->Y - ay ) ))
	{
		return true;
	}
	int Hold = St->State == AIG_GATHER ? 4 : ( St->State == AIG_ATTACK ? 1 : 2 );
	int d = AIG_Dist( St->X - ax, St->Y - ay );
	if (d <= Hold)
	{
		if (St->State == AIG_ATTACK && !PeaceTimeLeft)
		{//Also against walls and buildings that are not in the list
			AIG_Fight( ARM );
		}
		return true;
	}
	int tx = ( St->X << 8 ) + 128;
	int ty = ( St->Y << 8 ) + 128;
	int My = ARM->TopPos;
	int Goal = GetTopology( tx, ty );
	if (Goal >= NAreas)
	{
		return true;
	}
	int Next = My == Goal ? Goal : int( MotionLinks[My * NAreas + Goal] );
	if (Next < NAreas && Next != Goal
		&& AIG_Dist( ( TopMap[Next].x << 6 ) - ARM->x, ( TopMap[Next].y << 6 ) - ARM->y ) < 200)
	{//Practically there: do not wait for the last man to cross the border
		int Then = MotionLinks[Next * NAreas + Goal];
		Next = Then < NAreas ? Then : Next;
	}
	if (Next >= NAreas)
	{
		return true;
	}
	SentState[NI][Id] = St->State;
	SentX[NI][Id] = St->X;
	SentY[NI][Id] = St->Y;
	if (Next != Goal)
	{//March from area to area; the army waits for its stragglers in each
		tx = ( TopMap[Next].x << 6 ) + 32;
		ty = ( TopMap[Next].y << 6 ) + 32;
	}
	AIG_FormationSendTo( ARM, tx, ty, tx - ARM->x, ty - ARM->y );
	return true;
}

//-------------------------------------------------------------------------//

//Once per AI cycle: which classes are missing, and can one of them be
//trained now?
static void UpdateMix( City* CT, Nation* NT )
{
	int NI = CT->NI;
	if (MixTick[NI] == tmtmt)
	{
		return;
	}
	MixTick[NI] = tmtmt;
	int Own[AIG_NCLASSES];
	memset( Own, 0, sizeof( Own ) );
	for (int u = 0; u < NT->NMon; u++)
	{
		int C = AIG_ClassOf( NT->Mon[u]->newMons );
		if (C >= 0)
		{
			Own[C] += CT->UnitAmount[u];
		}
	}
	for (int c = 0; c < AIG_NCLASSES; c++)
	{
		Mix[NI][c] = AIG_MixPercent( c, Own, EnemyClass[NI] );
		//The adviser wants more of something
		const bool Rider = c == AIG_LIGHTCAV || c == AIG_HEAVYCAV || c == AIG_DRAGOON;
		const int Focus = c == AIG_ART ? 0 : AID_Focus( byte( NI ) );
		if (Focus == 1 || Focus == 2)
		{
			Mix[NI][c] = Mix[NI][c] * ( Rider == ( Focus == 2 ) ? 150 : 75 ) / 100;
		}
	}
	MixAlternative[NI] = false;
	for (int u = 0; u < NT->NMon && !MixAlternative[NI]; u++)
	{
		word prid = CT->PRPIndex[u];
		if (prid == 0xFFFF || !AID_IsArmyUnit( NT->Mon[u] ))
		{
			continue;
		}
		int C = AIG_ClassOf( NT->Mon[u]->newMons );
		MixAlternative[NI] = C >= 0 && C != AIG_ART && Mix[NI][C] >= 130 && CT->Prop[prid].Percent <= 50;
	}
}

void AIG_UnitWish( Nation* NT, word NIndex, int* Max, int* CostPercent, int* Probability )
{
	City* CT = NT->CITY;
	if (!CT || !AIG_Active( NT->NNUM ) || !AID_IsArmyUnit( NT->Mon[NIndex] ))
	{
		return;
	}
	if (AIB_ArmyFull( CT ))
	{//Holds back (AiBalance.cpp)
		*Max = 0;
		return;
	}
	if (CT->Difficulty == 0)
	{
		return;
	}
	int C = AIG_ClassOf( NT->Mon[NIndex]->newMons );
	if (C < 0)
	{
		return;
	}
	UpdateMix( CT, NT );
	int M = Mix[CT->NI][C];
	if (M >= 130)
	{//Missing: worth more of the stock
		if (*CostPercent < 50)
		{
			*CostPercent = 50;
		}
		*Probability = 100;
	}
	else if (M <= 70 && MixAlternative[CT->NI] && !AID_UnderAttack( CT->NI ) && ( ( tmtmt >> 3 ) & 31 ))
	{//Too many already, and a missing kind can be trained now. One cycle in
		//32 lets it pass, in case the script never asks for the missing kind.
		*Max = 0;
	}
}
