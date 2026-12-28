//=========================================================================//
//      Flight and a new beginning of a computer player                    //
//=========================================================================//
//A good player whose town is overrun does not feed his last men into the
//battle. He sends some peasants away in time, with the treasury that is left,
//and starts again where the enemy is not. That is what this file does:
//
//  watch    is there still a town hall, and can the town be held? It is
//           hopeless when the enemies in it are twice as strong as all
//           soldiers and towers there, for some time
//  flee     up to 60 peasants (also those from the mines) walk to a safe
//           place with wood and stone, or a ferry takes them to another
//           shore. The army covers them instead of attacking man by man.
//  settle   they build a town hall there
//  move     the hall stands: from now on it is the centre of the town, and
//           the nation script builds everything again
//
//If the attack is beaten off before that, they go back to work.
//
//Part of the synchronized simulation: only game state, tmtmt, rando() and
//integers. Not saved: after loading, the situation is judged anew, and an
//unfinished town hall is found again.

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
#include "Newai.h"
#include "TopoGraf.h"
#include "ActiveScenary.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiEconomy.h"
#include "AiOutpost.h"
#include "AiRefuge.h"

extern int tmtmt;
void BuildObjLink( OneObject* OBJ );
void PerformUpgradeLink( OneObject* OBJ );
int GetTopology( int x, int y );

static const int kMen = 60;             //settlers
static const int kStep = 64;            //ticks between two looks
static const int kHopeless = 2000;      //the town must be lost for so long
static const int kTownArea = 15;        //cells around the centre
static const int kMinEnemy = 1500;      //less is a raid, not the end
static const int kTravel = 12000;       //nobody got there in this time: elsewhere
static const int kRetry = 500;
static const int kOpening = 6000;       //a new game begins without a town hall

enum { REF_NONE = 0, REF_FLEE, REF_SETTLE };

struct AirPlan
{
	int State;
	bool Sea;
	int X, Y;                           //cells of 256 pixels
	int BeachX, BeachY;
	int Since;                          //tick of the plan
	int Arrived;                        //first settler there, or -1
	int Next;                           //no new plan before this tick
	int Bad;                            //town hopeless since, or -1
	int Look;                           //tick of the last look
	int Note;                           //last line about a problem
	int Told;                           //last line about hidden peasants
	int Tries;                          //plans that failed
	int NoPlace;                        //attempts to find room for the hall
	bool Hall;                          //a town hall stands
	bool Had;                           //there was one before
	int Enemy, Own;                     //strength in the town, for the log
	word Site, SiteSN;
	word Men[kMen], MenSN[kMen];
	int Called[kMen];                   //a ferry waits for him since, or -1
};
static AirPlan Plan[8];

void AIR_Reset( byte NI )
{
	if (NI > 7)
	{
		return;
	}
	AirPlan* P = &Plan[NI];
	memset( P, 0, sizeof( *P ) );
	P->Bad = -1;
	P->Arrived = -1;
	P->Look = -1;
	P->Note = -1;
	P->Told = -1;
	P->Hall = true;
	P->Site = 0xFFFF;
	memset( P->Men, 0xFF, sizeof( P->Men ) );
}

bool AIR_Active( byte NI )
{
	return NI < 7 && Plan[NI].State != REF_NONE;
}

bool AIR_Place( byte NI, int* x, int* y )
{
	if (!AIR_Active( NI ))
	{
		return false;
	}
	*x = Plan[NI].X;
	*y = Plan[NI].Y;
	return true;
}

bool AIR_Sea( byte NI )
{
	return AIR_Active( NI ) && Plan[NI].Sea;
}

bool AIR_Beach( byte NI, int* x, int* y )
{
	if (!AIR_Sea( NI ))
	{
		return false;
	}
	*x = Plan[NI].BeachX;
	*y = Plan[NI].BeachY;
	return true;
}

//Not the same line again and again
static void Problem( int NI, const char* Text )
{
	AirPlan* P = &Plan[NI];
	if (P->Note < 0 || tmtmt < P->Note || tmtmt - P->Note > 6000)
	{
		P->Note = tmtmt;
		AIG_Note( byte( NI ), Text );
	}
}

//-------------------------------------------------------------------------//
//                                Settlers                                 //
//-------------------------------------------------------------------------//

static OneObject* Man( const AirPlan* P, int i, int NI )
{
	OneObject* OB = P->Men[i] != 0xFFFF ? Group[P->Men[i]] : NULL;
	if (!OB || OB->Serial != P->MenSN[i] || OB->NNUM != NI || ( OB->Sdoxlo && !OB->Hidden ) || OB->BrigadeID != 0xFFFF)
	{
		return NULL;
	}
	return OB;
}

bool AIR_IsSettler( OneObject* OB )
{
	if (OB->NNUM > 6 || Plan[OB->NNUM].State == REF_NONE)
	{
		return false;
	}
	const AirPlan* P = &Plan[OB->NNUM];
	for (int i = 0; i < kMen; i++)
	{
		if (P->Men[i] == OB->Index && P->MenSN[i] == OB->Serial)
		{
			return true;
		}
	}
	return false;
}

static int CountMen( City* CT )
{
	AirPlan* P = &Plan[CT->NI];
	int N = 0;
	for (int i = 0; i < kMen; i++)
	{
		if (Man( P, i, CT->NI ))
		{
			N++;
		}
		else
		{
			P->Men[i] = 0xFFFF;
		}
	}
	return N;
}

static void ReleaseAll( City* CT )
{
	AirPlan* P = &Plan[CT->NI];
	for (int i = 0; i < kMen; i++)
	{
		OneObject* OB = Man( P, i, CT->NI );
		P->Men[i] = 0xFFFF;
		if (OB)
		{
			OB->DoNotCall = false;
			OB->NoBuilder = false;
			if (!OB->Hidden && !OB->UnlimitedMotion)
			{//The others are found by AIE_Peasants when they are ashore
				OB->Borg = 1;
				CT->Free.AddObject( OB );
			}
		}
	}
}

static int TopOf( OneObject* OB )
{
	int T = GetTopology( OB->RealX >> 4, OB->RealY >> 4 );
	return T < NAreas ? T : -1;
}

//Peasants who can be sent away: visible, and not needed for a forward base
static bool Available( OneObject* OB, int NI )
{
	return OB && OB->NNUM == NI && !OB->Sdoxlo && OB->newMons->Peasant && !OB->UnlimitedMotion
		&& !AIO_IsPioneer( OB ) && !AIR_IsSettler( OB );
}

//Peasants in mines (or wherever they are hidden) come out, one per building
//and look. The order to leave is carried out at once: whatever the building is
//doing otherwise, it may be the last one.
static void OpenMines( City* CT )
{
	int NI = CT->NI;
	bool Told = Plan[NI].Told >= 0 && tmtmt >= Plan[NI].Told && tmtmt - Plan[NI].Told < 6000;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* Peasant = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!Peasant || Peasant->NNUM != NI || !Peasant->newMons->Peasant || !Peasant->Hidden)
		{
			continue;
		}
		//Where is he?
		OneObject* House = NULL;
		int First = -1;
		for (int k = 0; k < MAXOBJECT && !House; k++)
		{
			OneObject* OB = Group[k];
			for (int j = 0; OB && j < OB->NInside && !House; j++)
			{
				if (OB->Inside[j] == Peasant->Index)
				{
					House = OB;
					First = j;
				}
			}
		}
		if (!Told)
		{
			Told = true;
			Plan[NI].Told = tmtmt;
			char t[200];
			if (House)
			{
				sprintf( t, "town: a peasant is hidden at %d,%d in nation %d's building (usage %d, %d inside, ready %d, order %d, upgrade %d)",
					House->RealX >> 12, House->RealY >> 12, int( House->NNUM ), int( House->newMons->Usage ), int( House->NInside ),
					House->Ready ? 1 : 0, House->LocalOrder ? 1 : 0,
					House->LocalOrder && House->LocalOrder->DoLink == &PerformUpgradeLink ? 1 : 0 );
			}
			else
			{
				sprintf( t, "town: a peasant is hidden at %d,%d, but not in any building", Peasant->RealX >> 12, Peasant->RealY >> 12 );
			}
			AIG_Note( byte( NI ), t );
		}
		if (!House)
		{//Forgotten by the game: he stands there again
			if (TopOf( Peasant ) >= 0)
			{
				CT->UnRegisterNewUnit( Peasant );
				Peasant->ShowMe();
				Peasant->UnlimitedMotion = false;
			}
			continue;
		}
		if (House->newMons->LockType || House->NNUM != NI || First != 0)
		{//On board of a ship, or it is not his turn yet
			continue;
		}
		if (House->LocalOrder && House->LocalOrder->DoLink == &PerformUpgradeLink)
		{
			House->Ready = true;
		}
		House->ClearOrders();
		CT->UnRegisterNewUnit( Peasant );
		House->LeaveMine( Peasant->NIndex );
		if (House->LocalOrder)
		{
			House->LocalOrder->info.BuildObj.ObjX = 1;
			House->LocalOrder->DoLink( House );
		}
	}
}

//The land where the peasants are: the home land if there are any.
//Without visible peasants the mines have to give theirs back.
static int StartLand( City* CT, int* fx, int* fy )
{
	int NI = CT->NI;
	int Home = AIG_TopAt( CT->CenterX >> 1, CT->CenterY >> 1 );
	OneObject* AtHome = NULL;
	OneObject* Any = NULL;
	int N = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->newMons->Peasant || OB->UnlimitedMotion || TopOf( OB ) < 0)
		{
			continue;
		}
		N++;
		Any = Any ? Any : OB;
		if (!AtHome && AIG_Linked( Home, TopOf( OB ) ))
		{
			AtHome = OB;
		}
	}
	if (N < 10)
	{
		OpenMines( CT );
	}
	OneObject* From = AtHome ? AtHome : Any;
	if (!From)
	{
		return -1;
	}
	*fx = From->RealX >> 12;
	*fy = From->RealY >> 12;
	return TopOf( From );
}

//The nearest peasants join, until there are enough
static void Recruit( City* CT, int Land )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	static word Cand[ULIMIT];
	static int Dist[ULIMIT];
	int N = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU && N < ULIMIT; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (Available( OB, NI ) && AIG_Linked( Land, TopOf( OB ) ))
		{
			Cand[N] = OB->Index;
			Dist[N] = P->Sea ? N : AIG_Dist( ( OB->RealX >> 12 ) - P->X, ( OB->RealY >> 12 ) - P->Y );
			N++;
		}
	}
	for (int i = 0; i < kMen; i++)
	{
		if (P->Men[i] != 0xFFFF)
		{
			continue;
		}
		int Best = -1;
		for (int k = 0; k < N; k++)
		{
			if (Cand[k] != 0xFFFF && ( Best < 0 || Dist[k] < Dist[Best] ))
			{
				Best = k;
			}
		}
		if (Best < 0)
		{
			return;
		}
		OneObject* OB = Group[Cand[Best]];
		Cand[Best] = 0xFFFF;
		CT->UnRegisterNewUnit( OB );
		if (OB->BrigadeID != 0xFFFF)
		{
			continue;
		}
		OB->ClearOrders();
		OB->UnBlockUnit();
		OB->Borg = 1;
		OB->DoNotCall = true;
		OB->NoBuilder = true;
		P->Men[i] = OB->Index;
		P->MenSN[i] = OB->Serial;
		P->Called[i] = -1;
	}
}

OneObject* AIR_NextPassenger( City* CT )
{
	int NI = CT->NI;
	if (!AIR_Sea( byte( NI ) ))
	{
		return NULL;
	}
	AirPlan* P = &Plan[NI];
	const int There = AIG_TopAt( P->X, P->Y );
	for (int i = 0; i < kMen; i++)
	{
		OneObject* OB = Man( P, i, NI );
		if (OB && !OB->Hidden && !OB->UnlimitedMotion && !AIG_Linked( There, TopOf( OB ) )
			&& ( P->Called[i] < 0 || tmtmt - P->Called[i] > 4500 ))
		{
			P->Called[i] = tmtmt;
			OB->ClearOrders();
			OB->UnBlockUnit();
			return OB;
		}
	}
	return NULL;
}

//-------------------------------------------------------------------------//
//                              A safe place                               //
//-------------------------------------------------------------------------//

//Wood and stone near a cell of 256 pixels, 0..60
static int Riches( int x, int y )
{
	int W = AIE_ResAround( x * 2, y * 2, TreeID );
	int S = AIE_ResAround( x * 2, y * 2, StoneID );
	return ( W > 40 ? 40 : W ) + ( S > 20 ? 20 : S );
}

//Does the way lead through the enemy? Not at its beginning, they flee after all.
static bool RouteSafe( int NI, int From, int To )
{
	int fx = TopMap[From].x >> 2;
	int fy = TopMap[From].y >> 2;
	int T = From;
	for (int n = 0; n < 600 && T != To; n++)
	{
		T = MotionLinks[T * NAreas + To];
		if (T >= NAreas)
		{
			return false;
		}
		int x = TopMap[T].x >> 2;
		int y = TopMap[T].y >> 2;
		if (!( n & 1 ) && AIG_Dist( x - fx, y - fy ) > 8 && AIG_EnemyPowerNear( byte( NI ), x, y, 5 ) > 200)
		{
			return false;
		}
	}
	return true;
}

static bool FindLand( City* CT, int From, int MinSafe )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	int Best = 0;
	int BestA = -1;
	for (int a = 0; a < NAreas; a++)
	{
		if (!AIG_Linked( From, a ))
		{
			continue;
		}
		int x = TopMap[a].x >> 2;
		int y = TopMap[a].y >> 2;
		int Safe = AIG_Safety( byte( NI ), x, y );
		if (Safe < MinSafe)
		{
			continue;
		}
		Safe = Safe > 50 ? 50 : Safe;
		//TopMap distances are in cells of 64 pixels
		int Way = a == From ? 0 : LinksDist[From * NAreas + a] >> 2;
		int Score = 1000 + Safe * 4 - Way;
		if (Score + 60 <= Best)
		{
			continue;
		}
		Score += Riches( x, y );
		if (Score > Best && RouteSafe( NI, From, a ))
		{
			Best = Score;
			BestA = a;
		}
	}
	if (BestA < 0)
	{
		return false;
	}
	P->Sea = false;
	P->X = TopMap[BestA].x >> 2;
	P->Y = TopMap[BestA].y >> 2;
	return true;
}

static bool FindShore( City* CT, int MinSafe )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	OneObject* Ferry = NULL;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU && !Ferry; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (OB && OB->NNUM == NI && !OB->Sdoxlo && OB->newMons->LockType && OB->newMons->Transport)
		{
			Ferry = OB;
		}
	}
	if (!Ferry)
	{
		return false;
	}
	int Best = 0;
	bool Found = false;
	for (int i = 0; i < NCost; i++)
	{
		if (!COSTPL[i].Access || COSTPL[i].Island == CT->MyIsland || AIG_IsBadBeach( CT, i ))
		{
			continue;
		}
		int bx = COSTPL[i].xc >> 4;
		int by = COSTPL[i].yc >> 4;
		int Safe = AIG_Safety( byte( NI ), bx, by );
		if (Safe < MinSafe)
		{
			continue;
		}
		Safe = Safe > 50 ? 50 : Safe;
		int Score = 1000 + Safe * 4 - AIG_Dist( ( Ferry->RealX >> 12 ) - bx, ( Ferry->RealY >> 12 ) - by ) / 2;
		if (Score + 60 <= Best
			|| !AIG_SeaWay( Ferry->RealX >> 10, Ferry->RealY >> 10, COSTPL[i].xw >> 2, COSTPL[i].yw >> 2 ))
		{
			continue;
		}
		//Room for a town behind the beach?
		int Top = GetTopology( COSTPL[i].xc << 4, COSTPL[i].yc << 4 );
		if (Top >= NAreas)
		{
			continue;
		}
		int Room = 0;
		int Place = -1;
		int PlaceD = 1000;
		for (int a = 0; a < NAreas; a++)
		{
			int D = AIG_Dist( ( TopMap[a].x >> 2 ) - bx, ( TopMap[a].y >> 2 ) - by );
			if (D > 14 || !AIG_Linked( Top, a ))
			{
				continue;
			}
			Room++;
			D = D > 7 ? D - 7 : 7 - D;
			if (D < PlaceD)
			{
				PlaceD = D;
				Place = a;
			}
		}
		if (Room < 20 || Place < 0)
		{
			continue;
		}
		int x = TopMap[Place].x >> 2;
		int y = TopMap[Place].y >> 2;
		Score += Riches( x, y );
		if (Score > Best)
		{
			Best = Score;
			Found = true;
			P->Sea = true;
			P->X = x;
			P->Y = y;
			P->BeachX = bx;
			P->BeachY = by;
		}
	}
	return Found;
}

//-------------------------------------------------------------------------//
//                                The town                                 //
//-------------------------------------------------------------------------//

//Town halls, and the strength of both sides in the town. Site: an unfinished
//hall, or null.
static void LookAround( City* CT, OneObject** Site )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	int hx = CT->CenterX >> 1;
	int hy = CT->CenterY >> 1;
	P->Hall = false;
	P->Own = 0;
	*Site = NULL;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || OB->newMons->Wall || OB->newMons->LockType)
		{
			continue;
		}
		if (OB->NewBuilding && OB->newMons->Usage == CenterID)
		{
			if (OB->Stage < OB->Ref.General->MoreCharacter->ProduceStages)
			{
				*Site = OB;
			}
			else if (P->State != REF_SETTLE || OB->Index != P->Site)
			{
				P->Hall = true;
			}
			continue;
		}
		if (AIG_Dist( ( OB->RealX >> 12 ) - hx, ( OB->RealY >> 12 ) - hy ) > kTownArea + 2)
		{
			continue;
		}
		if (OB->NewBuilding)
		{
			P->Own += OB->newMons->Usage == TowerID && OB->Ready ? AIG_TowerPower() : 0;
			continue;
		}
		P->Own += AIG_UnitPower( AIG_ClassOf( OB->newMons ), OB->MaxLife );
	}
	P->Enemy = AIG_EnemyPowerNear( byte( NI ), hx, hy, kTownArea );
}

static void Begin( City* CT, int Land, const char* Why )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	P->State = REF_FLEE;
	P->Since = tmtmt;
	P->Arrived = -1;
	P->NoPlace = 0;
	P->Site = 0xFFFF;
	Recruit( CT, Land );
	char t[200];
	sprintf( t, "town: %s (enemy %d, own %d); %d peasants flee to %d,%d%s", Why, P->Enemy, P->Own, CountMen( CT ),
		P->X, P->Y, P->Sea ? " over the sea" : "" );
	AIG_Note( byte( NI ), t );
}

static void GiveUp( City* CT, int Pause )
{
	AirPlan* P = &Plan[CT->NI];
	ReleaseAll( CT );
	P->State = REF_NONE;
	P->Site = 0xFFFF;
	P->Next = tmtmt + Pause;
}

//The new hall is the centre of the town from now on
static void Move( City* CT, OneObject* Hall )
{
	int NI = CT->NI;
	int cx = Hall->RealX >> 11;
	int cy = Hall->RealY >> 11;
	//Every search starts at the centre: it must be on open ground
	bool Found = false;
	for (int r = 0; r < 12 && !Found; r++)
	{
		for (int j = 0; j < Rarr[r].N && !Found; j++)
		{
			int x = cx + Rarr[r].xi[j];
			int y = cy + Rarr[r].yi[j];
			if (x > 0 && y > 0 && AIG_Linked( AIG_TopAt( Plan[NI].X, Plan[NI].Y ), GetTopology( x << 7, y << 7 ) ))
			{
				CT->CenterX = short( x );
				CT->CenterY = short( y );
				Found = true;
			}
		}
	}
	if (!Found)
	{
		CT->CenterX = short( cx );
		CT->CenterY = short( cy );
	}
	CT->LFarmRadius = 0;
	CT->LFarmIndex = 0;
	//Only four mills are kept in mind, and those of the old town would count
	int N = 0;
	for (int i = 0; i < CT->NMeln; i++)
	{
		OneObject* OB = CT->MelnID[i] != 0xFFFF ? Group[CT->MelnID[i]] : NULL;
		if (OB && OB->Serial == CT->MelnSN[i] && OB->NNUM == NI
			&& AIG_Dist( ( OB->RealX >> 12 ) - ( cx >> 1 ), ( OB->RealY >> 12 ) - ( cy >> 1 ) ) <= 20)
		{
			CT->MelnID[N] = CT->MelnID[i];
			CT->MelnSN[N] = CT->MelnSN[i];
			N++;
		}
	}
	CT->NMeln = byte( N );
	if (!N)
	{
		CT->NFields = 0;
		CT->MaxFields = 0;
		CT->FieldReady = false;
	}
	//Nobody goes back to the building sites of the old town
	N = 0;
	for (int i = 0; i < CT->NConstructions; i++)
	{
		OneObject* OB = CT->Construction[i] != 0xFFFF ? Group[CT->Construction[i]] : NULL;
		if (OB && OB->Serial == CT->ConstructionSN[i]
			&& AIG_Dist( ( OB->RealX >> 12 ) - ( cx >> 1 ), ( OB->RealY >> 12 ) - ( cy >> 1 ) ) <= 20)
		{
			CT->Construction[N] = CT->Construction[i];
			CT->ConstructionSN[N] = CT->ConstructionSN[i];
			CT->ConstructionTime[N] = CT->ConstructionTime[i];
			N++;
		}
	}
	CT->NConstructions = word( N );
	AIE_Moved( byte( NI ) );
	AIG_Moved( byte( NI ) );
}

//-------------------------------------------------------------------------//
//                                 Steps                                   //
//-------------------------------------------------------------------------//

static bool Builds( OneObject* OB, word Site )
{
	for (Order1* O = OB->LocalOrder; O; O = O->NextOrder)
	{
		if (O->DoLink == &BuildObjLink && O->info.BuildObj.ObjIndex == Site)
		{
			return true;
		}
	}
	return false;
}

//Everybody to the place of the new town. Returns how many are there.
static int March( City* CT )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	const int There = AIG_TopAt( P->X, P->Y );
	int Near = 0;
	for (int i = 0; i < kMen; i++)
	{
		OneObject* OB = Man( P, i, NI );
		if (!OB || OB->Hidden || OB->UnlimitedMotion)
		{
			continue;
		}
		OB->DoNotCall = true;
		OB->NoBuilder = true;
		if (AIG_Dist( ( OB->RealX >> 12 ) - P->X, ( OB->RealY >> 12 ) - P->Y ) <= 6)
		{
			Near++;
		}
		else if (!OB->LocalOrder && AIG_Linked( There, TopOf( OB ) ))
		{
			OB->UnBlockUnit();
			OB->NewMonsterSmartSendTo( ( P->X << 8 ) + 128, ( P->Y << 8 ) + 128, 0, 0, 128 + 16, 0 );
		}
	}
	return Near;
}

static void StartHall( City* CT )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	word Kind = CT->Nat->UID_PEASANT;
	for (int i = 0; i < kMen; i++)
	{
		OneObject* OB = Man( P, i, NI );
		if (OB && !OB->Hidden)
		{
			Kind = OB->NIndex;
			break;
		}
	}
	int Percent = 0;
	int Town = AIE_TownType( CT, Kind, &Percent );
	if (Town < 0)
	{
		Problem( NI, "town: a new town hall is not available" );
		return;
	}
	if (Percent > 100)
	{//Every hall that still stands triples the price
		Problem( NI, "town: a new town hall is too expensive now, the settlers wait" );
		return;
	}
	int IDX = AIE_PlaceTown( CT, word( Town ), P->X * 2, P->Y * 2, AIG_TopAt( P->X, P->Y ) );
	if (IDX < 0)
	{
		if (++P->NoPlace > 6)
		{
			Problem( NI, "town: no room for a town hall there" );
			P->Tries++;
			GiveUp( CT, kStep );
		}
		return;
	}
	P->Site = word( IDX );
	P->SiteSN = Group[IDX]->Serial;
	P->State = REF_SETTLE;
	char t[120];
	sprintf( t, "town: a new town hall is being built at %d,%d", Group[IDX]->RealX >> 12, Group[IDX]->RealY >> 12 );
	AIG_Note( byte( NI ), t );
}

static void Settle( City* CT )
{
	int NI = CT->NI;
	AirPlan* P = &Plan[NI];
	OneObject* Hall = Group[P->Site];
	if (!Hall || Hall->Serial != P->SiteSN || Hall->NNUM != NI || Hall->Sdoxlo)
	{
		P->State = REF_FLEE;
		P->Site = 0xFFFF;
		return;
	}
	if (Hall->Stage >= Hall->Ref.General->MoreCharacter->ProduceStages)
	{
		//Saved meanwhile? Then it is just one more town hall.
		const bool Keep = P->Hall && P->Bad < 0;
		if (!Keep)
		{
			Move( CT, Hall );
		}
		AIG_Note( byte( NI ), Keep ? "town: the new town hall stands, the old town as well"
			: "town: the new town hall stands, a new beginning" );
		P->Tries = 0;
		P->Bad = -1;
		GiveUp( CT, 6000 );
		return;
	}
	if (tmtmt - P->Since > 2 * kTravel)
	{
		AIG_Note( byte( NI ), "town: the new town hall is not getting finished" );
		P->Tries++;
		GiveUp( CT, kStep );
		return;
	}
	March( CT );
	const int Land = AIG_TopAt( P->X, P->Y );
	for (int i = 0; i < kMen; i++)
	{
		OneObject* OB = Man( P, i, NI );
		if (OB && !OB->Hidden && !OB->UnlimitedMotion && AIG_Linked( Land, TopOf( OB ) )
			&& AIG_Dist( ( OB->RealX >> 12 ) - P->X, ( OB->RealY >> 12 ) - P->Y ) <= 14 && !Builds( OB, P->Site ))
		{
			OB->UnBlockUnit();
			OB->BuildObj( P->Site, 128 + 16, true, 0 );
		}
	}
	Hall->ClearBuildPt();
	if (AIE_SiteStalled( Hall, 600 ))
	{
		AIE_RestartSite( Hall );
	}
}

void AIR_Step( City* CT )
{
	int NI = CT->NI;
	if (NI > 6 || CT->Difficulty == 0)
	{
		return;
	}
	AirPlan* P = &Plan[NI];
	if (P->Look >= 0 && tmtmt >= P->Look && tmtmt - P->Look < kStep)
	{
		return;
	}
	const bool First = P->Look < 0;
	P->Look = tmtmt;
	if (First)
	{//The general has not looked at the map yet
		return;
	}
	OneObject* Site;
	LookAround( CT, &Site );
	P->Had = P->Had || P->Hall;
	if (!P->Had && tmtmt < kOpening)
	{//The script builds the first one
		return;
	}
	const bool Lost = P->Enemy >= kMinEnemy && P->Enemy > 2 * P->Own
		&& ( AID_UnderAttack( byte( NI ) ) || AID_BuildingsLostRecently( byte( NI ) ) );
	if (!Lost)
	{//Once they are fleeing, a short pause of the enemy does not count
		if (P->State == REF_NONE || P->Enemy * 4 < P->Own * 5 || P->Enemy < kMinEnemy / 3)
		{
			P->Bad = -1;
		}
	}
	else if (P->Bad < 0)
	{
		P->Bad = tmtmt;
	}

	if (P->State == REF_NONE)
	{
		const bool Hopeless = P->Bad >= 0 && tmtmt - P->Bad >= kHopeless;
		if (( P->Hall && !Hopeless ) || P->Next > tmtmt)
		{
			return;
		}
		int fx, fy;
		const int Land = StartLand( CT, &fx, &fy );
		if (Land < 0)
		{
			P->Next = tmtmt + kStep;
			if (!P->Hall)
			{
				Problem( NI, "town: lost, and no peasant is in sight" );
			}
			return;
		}
		if (!P->Hall && Site && AIG_Linked( Land, AIG_TopAt( Site->RealX >> 12, Site->RealY >> 12 ) )
			&& AIG_Safety( byte( NI ), Site->RealX >> 12, Site->RealY >> 12 ) >= 9)
		{//Somebody has begun one already
			P->X = Site->RealX >> 12;
			P->Y = Site->RealY >> 12;
			P->Sea = false;
			Begin( CT, Land, "no town hall, one is being built" );
			P->Site = Site->Index;
			P->SiteSN = Site->Serial;
			P->State = REF_SETTLE;
			return;
		}
		if (FindLand( CT, Land, 24 ) || FindShore( CT, 20 ) || FindLand( CT, Land, 16 )
			|| ( P->Tries >= 2 && !P->Hall && ( FindLand( CT, Land, 10 ) || FindShore( CT, 10 ) ) ))
		{
			Begin( CT, Land, P->Hall ? "cannot be held" : "lost" );
			return;
		}
		P->Tries++;
		P->Next = tmtmt + kRetry;
		Problem( NI, "town: no safe place for a new one" );
		return;
	}

	int Men = CountMen( CT );
	if (P->State == REF_FLEE && P->Hall && P->Bad < 0)
	{
		AIG_Note( byte( NI ), "town: the danger is over, the settlers return" );
		GiveUp( CT, 1500 );
		return;
	}
	if (Men < 10)
	{//Too few for a town: also those who come out of the mines now
		int fx, fy;
		const int Land = StartLand( CT, &fx, &fy );
		if (Land >= 0)
		{
			Recruit( CT, Land );
			Men = CountMen( CT );
		}
	}
	if (!Men)
	{//All dead: others try it
		int fx, fy;
		const int Land = StartLand( CT, &fx, &fy );
		if (Land >= 0)
		{
			P->Tries++;
			GiveUp( CT, kStep );
		}
		return;
	}
	if (P->State == REF_SETTLE)
	{
		Settle( CT );
		return;
	}
	const int Near = March( CT );
	if (AIG_Safety( byte( NI ), P->X, P->Y ) < 8 || tmtmt - P->Since > kTravel)
	{
		AIG_Note( byte( NI ), "town: that place is no good any more" );
		P->Tries++;
		GiveUp( CT, kStep );
		return;
	}
	if (Near && P->Arrived < 0)
	{
		P->Arrived = tmtmt;
	}
	if (Near >= 8 || Near * 2 >= Men || ( Near && tmtmt - P->Arrived > 800 ))
	{
		StartHall( CT );
	}
}

void AIR_Report( City* CT, char* Text )
{
	const AirPlan* P = &Plan[CT->NI];
	Text[0] = 0;
	if (P->Hall && P->State == REF_NONE && P->Bad < 0)
	{
		return;
	}
	int N = 0;
	for (int i = 0; i < kMen; i++)
	{
		N += P->Men[i] != 0xFFFF;
	}
	sprintf( Text, "town: %s, %s; enemy %d, own %d; %d settlers, place %d,%d%s", P->Hall ? "town hall stands" : "no town hall",
		P->State == REF_NONE ? "watching" : ( P->State == REF_FLEE ? "fleeing" : "building" ), P->Enemy, P->Own, N,
		P->X, P->Y, P->Sea ? " over the sea" : "" );
}
