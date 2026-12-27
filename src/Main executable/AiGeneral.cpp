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
//in one game (single player only): a line "old=2,3".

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

extern City CITY[8];
extern int tmtmt;
extern int PeaceTimeLeft;
extern word NPlayers;
int GetTopology( int x, int y );
bool FindNearestWall( int* x, int* y, byte NI );

static const int kThinkTicks = 64;
static const int kStepTicks = 24;
static const int kFightDist = 6;       //cells; the battle code sees a little less
static const int kGrenadeDist = 8;
static const int kRaidPause = 4000;    //ticks between two cavalry raids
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

//-------------------------------------------------------------------------//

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
	FILE* F = fopen( "ai_general.cfg", "r" );
	if (!F)
	{
		return;
	}
	char Line[128];
	while (fgets( Line, sizeof( Line ), F ))
	{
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
	ReadConfig();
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

static int CellsBetween( int x1, int y1, int x2, int y2, void* )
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

static void CollectSpots( byte NI )
{
	static short Index[AIG_GRID * AIG_GRID];
	static int Best[AIG_MAXSPOTS]; //value of the object that gives the position
	memset( Index, 0xFF, sizeof( Index ) );
	memset( EnemyClass[NI], 0, sizeof( EnemyClass[NI] ) );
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
}

static int CollectOwn( byte NI, int* OX, int* OY )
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
		if (x < 0 || y < 0 || ( x >> 1 ) >= AIG_GRID || ( y >> 1 ) >= AIG_GRID)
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
		int D = CellsBetween( hx, hy, S.X, S.Y, 0 );
		if (D >= 0 && D < BestD)
		{
			BestD = D;
			Goal = GetTopology( ( S.X << 8 ) + 128, ( S.Y << 8 ) + 128 );
		}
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

//Is this an army the general can lead at all?
static bool Leadable( City* CT, AI_Army* AR )
{
	return AR->Enabled && !AR->SpecialOrder && AR->NExBrigs && AIG_HasBattleOrder( AR ) && AR->TopPos >= 0 && AR->TopPos < NAreas
		&& CellsBetween( AR->x >> 8, AR->y >> 8, CT->CenterX >> 1, CT->CenterY >> 1, 0 ) >= 0;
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
	static int OX[AIG_MAXOWN], OY[AIG_MAXOWN];

	CollectSpots( byte( NI ) );
	UpdateRally( CT );
	int NA = 0;
	for (int i = 0; i < MaxArm && i < AIG_MAXARMIES; i++)
	{
		AI_Army* AR = CT->ARMS + i;
		Led[NI][i] = Leadable( CT, AR );
		if (Led[NI][i])
		{
			ArmyStats( AR, &Arm[NA] );
			Arm[NA].Id = i;
			Arm[NA].X = AR->x >> 8;
			Arm[NA].Y = AR->y >> 8;
			NA++;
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
	In.Stance = AI_Directive[NI][AID_STANCE];
	In.TargetNation = AID_PreferredEnemy( byte( NI ) );
	In.SizeFactor = AID_ArmySizeFactor( byte( NI ) );
	In.Spots = Spots[NI];
	In.NSpots = NSpots[NI];
	In.Armies = Arm;
	In.NArmies = NA;
	In.OwnX = OX;
	In.OwnY = OY;
	In.NOwn = CollectOwn( byte( NI ), OX, OY );
	In.WallX = -1;
	bool Reachable = false;
	for (int i = 0; i < NSpots[NI] && !Reachable; i++)
	{
		Reachable = Spots[NI][i].Value > 0
			&& CellsBetween( RallyX[NI], RallyY[NI], Spots[NI][i].X, Spots[NI][i].Y, 0 ) >= 0;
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
				if (CellsBetween( RallyX[NI], RallyY[NI], x, y, 0 ) >= 0)
				{
					In.WallX = x;
					In.WallY = y;
				}
			}
		}
	}
	In.Distance = &CellsBetween;
	In.User = B;
	In.Log = &CoreLog;
	AIG_Think( B, In, Ord );

	if (tmtmt < LastReport[NI] || tmtmt - LastReport[NI] >= 1500)
	{
		LastReport[NI] = tmtmt;
		Report( CT, Arm, NA );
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

void AIG_ArmyCreated( City* CT, int Id )
{
	AIG_NewArmy( &Brain[CT->NI], Id, tmtmt );
	SentState[CT->NI][Id] = -1;
	Led[CT->NI][Id] = false; //until the next AIG_City
}

bool AIG_RaidDue( City* CT )
{
	int NI = CT->NI;
	return CT->Difficulty && !PeaceTimeLeft && ( tmtmt < LastRaid[NI] || tmtmt - LastRaid[NI] >= kRaidPause );
}

void AIG_RaidStarted( City* CT )
{
	LastRaid[CT->NI] = tmtmt;
	LogLine( CT->NI, "cavalry raid starts" );
}

//-------------------------------------------------------------------------//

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
		//Not assigned yet: wait for the next AIG_City. Armies that cannot be
		//led (another island) are left to the old logic.
		if (!AIG_Active( byte( NI ) ) || ARM->SpecialOrder)
		{
			return false;
		}
		if (ARM->TopPos == -1)
		{
			ARM->Parad();
			return true;
		}
		return Leadable( ARM->CT, ARM );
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
	if (!CT || !AIG_Active( NT->NNUM ) || CT->Difficulty == 0 || !AID_IsArmyUnit( NT->Mon[NIndex] ))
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
