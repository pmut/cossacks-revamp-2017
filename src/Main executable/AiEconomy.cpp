//=========================================================================//
//             Economy of a computer player: many things at once           //
//=========================================================================//
//The original economy works in series: one building project at a time (and a
//search for a place that fails blocks all others), one order per kind of
//building and cycle, and peasants without a tree near their storehouse or a
//ripe field stand around for good. For computer players on random maps this
//file adds:
//
//  AIE_Peasants / AIE_Worker   every peasant has a job
//  AIE_Urgent                  what the war needs first, with everything it
//                              depends on: market, port, naval research,
//                              warships, ferries, towers, artillery
//  AIE_Expand                  every idle barracks, stable and town hall gets
//                              an order; more of them when all are busy
//
//The nation scripts keep running; they decide the order of development.
//
//Part of the synchronized simulation: only game state, tmtmt, rando() and
//integers. Nothing here is saved, after loading every machine starts alike.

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
#include "mapsprites.h"
#include <stdio.h>
#include <string.h>
#include "NewMon.h"
#include "Newai.h"
#include "StrategyResearch.h"
#include "TopoGraf.h"
#include "Safety.h"
#include "ActiveScenary.h"
#include "EinfoClass.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiBalance.h"
#include "AiEconomy.h"
#include "AiOutpost.h"
#include "AiRefuge.h"

extern int tmtmt;
extern byte CannonState;
extern byte NPORTS;
extern short PORTSX[32];
extern short PORTSY[32];
extern int PortBuiX, PortBuiY;
extern int SsMaxX;
extern int SsMaxY;
int GetTopology( int x, int y );
void GetUnitCost( byte NI, word NIndex, int* Cost );
int CheckCreationAbility( byte NI, NewMonster* NM, int* x2i, int* y2i, word* BLD, int NBLD );
int SmartCreationUnit( byte NI, int NIndex, int x, int y );
void TakeResLink( OneObject* OBJ );
void BuildObjLink( OneObject* OBJ );
void ProduceObjLink( OneObject* OBJ );
void NewMonsterSendToLink( OneObject* OB );
void NewMonsterSmartSendToLink( OneObject* OBJ );
int GetShipForce( byte Usage );

static const int kCycle = 8;            //ticks between two calls
static const int kIdleTicks = 24;       //without an order for this long = idle
static const int kStuckTicks = 600;     //the same in a brigade with a task of its own
static const int kJobsPerCycle = 60;    //searches for work per cycle
static const int kEmptyTicks = 256;     //a storehouse without resources around is skipped
static const int kRetryTicks = 160;     //pause after a building found no place
static const int kMaxStores = 32;

struct AieStore
{
	word ID;
	word SN;
	int x, y;               //pixels
	int Empty[2];           //[0] wood, [1] stone: nothing left until this tick
};

static AieStore Store[8][kMaxStores];
static int NStore[8];
static int StoreTick[8];
static word Idle[ULIMIT];               //ticks without an order, per peasant
static int NextTry[8][2048];
static int Unemployed[8];               //in the last cycle
static int CountTowers( City* CT );
static int MaxTowers( City* CT );
static int WoodGone[8];                 //workers that found no wood / stone
static int StoneGone[8];
static int StoreSearch[8];              //next search for a storehouse place
static int PortRing[8], PortPos[8], PortPass[8], PortWait[8];
static int NPeasants[8], NIdleProducers[8], NProducers[8];
//When did somebody work on a building last?
struct SiteTrack
{
	int Tick, Life;
	word Serial;
};
static SiteTrack SiteTr[ULIMIT + 1];

void AIE_Reset( byte NI )
{
	if (NI > 7)
	{
		return;
	}
	NStore[NI] = 0;
	StoreTick[NI] = -1;
	memset( Store[NI], 0, sizeof( Store[NI] ) );
	memset( Idle, 0, sizeof( Idle ) );
	memset( NextTry[NI], 0, sizeof( NextTry[NI] ) );
	Unemployed[NI] = 0;
	WoodGone[NI] = 0;
	StoneGone[NI] = 0;
	StoreSearch[NI] = 0;
	PortRing[NI] = 0;
	PortPos[NI] = 0;
	PortPass[NI] = 0;
	PortWait[NI] = 0;
	NPeasants[NI] = 0;
	NIdleProducers[NI] = 0;
	NProducers[NI] = 0;
	memset( SiteTr, 0, sizeof( SiteTr ) );
}

//Has nobody worked on this building for so long?
bool AIE_SiteStalled( OneObject* OB, int Ticks )
{
	SiteTrack* T = SiteTr + OB->Index;
	if (T->Serial != OB->Serial || T->Life != int( OB->Life ) || T->Tick > tmtmt || !T->Tick)
	{
		T->Serial = OB->Serial;
		T->Life = OB->Life;
		T->Tick = tmtmt;
		return false;
	}
	if (tmtmt - T->Tick < Ticks)
	{
		return false;
	}
	T->Tick = tmtmt;
	return true;
}

//Frees the places around the site. Peasants who stand there without working
//forget their order; returns how many. Those on the way go on.
int AIE_RestartSite( OneObject* Site )
{
	int N = 0;
	int NU = NtNUnits[Site->NNUM];
	word* Units = NatList[Site->NNUM];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != Site->NNUM || OB->Sdoxlo || !OB->newMons->Peasant || OB->UnlimitedMotion
			|| Norma( OB->RealX - Site->RealX, OB->RealY - Site->RealY ) > ( 4 << 12 ))
		{
			continue;
		}
		for (Order1* O = OB->LocalOrder; O; O = O->NextOrder)
		{
			if (O->DoLink == &BuildObjLink)
			{
				if (O->info.BuildObj.ObjIndex == Site->Index)
				{
					OB->ClearOrders();
					OB->UnBlockUnit();
					N++;
				}
				break;
			}
		}
	}
	Site->ClearBuildPt();
	return N;
}

//-------------------------------------------------------------------------//
//                                Peasants                                 //
//-------------------------------------------------------------------------//

static void CollectStores( City* CT )
{
	int NI = CT->NI;
	if (StoreTick[NI] == tmtmt)
	{
		return;
	}
	StoreTick[NI] = tmtmt;
	static AieStore Old[kMaxStores];
	int NOld = NStore[NI];
	memcpy( Old, Store[NI], sizeof( Old ) );
	int N = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	const int Any = ( 1 << TreeID ) | ( 1 << StoneID );
	for (int i = 0; i < NU && N < kMaxStores; i++)
	{
		if (Units[i] == 0xFFFF)
		{
			continue;
		}
		OneObject* OB = Group[Units[i]];
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->NewBuilding || !OB->Ready || !( OB->AbRes & Any ))
		{
			continue;
		}
		AieStore* S = &Store[NI][N++];
		S->ID = OB->Index;
		S->SN = OB->Serial;
		S->x = OB->RealX >> 4;
		S->y = OB->RealY >> 4;
		S->Empty[0] = OB->AbRes & ( 1 << TreeID ) ? 0 : 0x7FFFFFFF;
		S->Empty[1] = OB->AbRes & ( 1 << StoneID ) ? 0 : 0x7FFFFFFF;
		for (int k = 0; k < NOld; k++)
		{
			if (Old[k].ID == S->ID && Old[k].SN == S->SN)
			{
				S->Empty[0] = Old[k].Empty[0];
				S->Empty[1] = Old[k].Empty[1];
			}
		}
	}
	NStore[NI] = N;
}

//The order that counts: the one behind a mere walk to the place
static Order1* RealOrder( OneObject* OB )
{
	Order1* OR1 = OB->LocalOrder;
	if (OR1 && OR1->DoLink == &NewMonsterSendToLink && OR1->NextOrder)
	{
		OR1 = OR1->NextOrder;
	}
	if (OR1 && OR1->DoLink == &NewMonsterSmartSendToLink && OR1->NextOrder)
	{
		OR1 = OR1->NextOrder;
	}
	return OR1;
}

static bool Gathers( OneObject* OB )
{
	return OB->LocalOrder && OB->LocalOrder->DoLink == &TakeResLink;
}

//Wood or stone near any own storehouse, the nearest first
static bool GiveWork( OneObject* OB, City* CT, byte ResID )
{
	if (!OB->newMons->WorkTree.Enabled || !OB->newMons->WorkStone.Enabled)
	{
		return false;
	}
	CollectStores( CT );
	int NI = CT->NI;
	for (int Pass = 0; Pass < 2; Pass++)
	{
		int r = ( ResID == StoneID ) != ( Pass == 1 ) ? 1 : 0;
		byte Res = byte( r ? StoneID : TreeID );
		for (int Try = 0; Try < 4; Try++)
		{
			int Best = -1;
			int BestD = 0x7FFFFFFF;
			for (int i = 0; i < NStore[NI]; i++)
			{
				AieStore* S = &Store[NI][i];
				if (S->Empty[r] > tmtmt)
				{
					continue;
				}
				int D = Norma( ( OB->RealX >> 4 ) - S->x, ( OB->RealY >> 4 ) - S->y );
				if (D < BestD)
				{
					BestD = D;
					Best = i;
				}
			}
			if (Best < 0)
			{
				break;
			}
			AieStore* S = &Store[NI][Best];
			//The place itself is built over, so look at points around it
			int Valid = 0;
			for (int t = 0; t < 6; t++)
			{
				int px = S->x + ( rando() & 1023 ) - 512;
				int py = S->y + ( rando() & 1023 ) - 512;
				if (px < 64 || py < 64 || SafeTopRef( px >> 6, py >> 6 ) >= 0xFFFE)
				{
					continue;
				}
				Valid++;
				int Found = OB->TakeResource( px, py, Res, 128, 0 );
				if (Gathers( OB ))
				{
					return true;
				}
				if (Found != INITBEST)
				{//He himself cannot work now; that says nothing about the place
					return false;
				}
			}
			S->Empty[r] = tmtmt + ( Valid > 1 ? kEmptyTicks : 64 );
		}
		if (Pass == 0)
		{
			( r ? StoneGone[NI] : WoodGone[NI] )++;
		}
	}
	return false;
}

//What is scarcer in the stock?
static byte ScarceRes( City* CT )
{
	return byte( XRESRC( CT->NI, StoneID ) < XRESRC( CT->NI, TreeID ) ? StoneID : TreeID );
}

static bool GiveFieldWork( OneObject* OB, City* CT )
{
	for (int j = 0; j < 20 && CT->FieldReady && CT->NFields; j++)
	{
		int k = ( int( rando() ) * CT->NFields ) >> 15;
		OneSprite* OS = &Sprites[CT->FieldsID[k]];
		if (OS->Enabled && OS->OC->ResType == FoodID)
		{
			OB->TakeResource( OS->x, OS->y, FoodID, 128, 0 );
			if (Gathers( OB ))
			{
				return true;
			}
		}
	}
	return false;
}

int AIE_Worker( OneObject* OB, City* CT, byte ResID )
{
	if (OB->UnlimitedMotion)
	{
		return -1;
	}
	if (OB->LocalOrder && OB->EnemyID != 0xFFFF && rando() > 1000)
	{
		return -1;
	}
	OB->DoNotCall = false;
	OB->NoBuilder = false;
	Order1* OR1 = RealOrder( OB );
	if (OR1)
	{
		if (OR1->DoLink == &BuildObjLink)
		{
			return CT->Builders.ID;
		}
		if (OR1->DoLink == &TakeResLink)
		{
			if (OR1->info.TakeRes.ResID == ResID)
			{
				return -1;
			}
			//He helps out elsewhere. Back to the own job now and then, but not
			//with something in his hands and not in the middle of the way.
			if (OB->RAmount || ( ResID == FoodID && !CT->FieldReady )
				|| rando() > ( ResID == FoodID ? 3000 : 300 ))
			{
				return -1;
			}
		}
	}
	if (ResID == FoodID)
	{
		if (!GiveFieldWork( OB, CT ) && !Gathers( OB ))
		{//Nothing is ripe: no reason to stand around
			GiveWork( OB, CT, ScarceRes( CT ) );
		}
		return -1;
	}
	GiveWork( OB, CT, ResID );
	return -1;
}

void AIE_Peasants( City* CT )
{
	int NI = CT->NI;
	Unemployed[NI] = 0;
	NPeasants[NI] = 0;
	int Jobs = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		word MID = Units[i];
		if (MID == 0xFFFF)
		{
			continue;
		}
		OneObject* OB = Group[MID];
		if (!OB || OB->NNUM != NI || !OB->newMons->Peasant)
		{
			continue;
		}
		NPeasants[NI]++;
		if (OB->Sdoxlo || OB->Hidden || OB->LocalOrder || OB->UnlimitedMotion || OB->InArmy || AIO_IsPioneer( OB ) || AIR_IsSettler( OB ))
		{
			Idle[MID] = 0;
			continue;
		}
		if (Idle[MID] < 60000)
		{
			Idle[MID] += kCycle;
		}
		if (Idle[MID] < kIdleTicks)
		{
			continue;
		}
		word Br = OB->BrigadeID;
		const bool Worker = Br == CT->OnField.ID || Br == CT->OnWood.ID || Br == CT->OnStone.ID
			|| Br == CT->Free.ID || Br == CT->Builders.ID;
		if (!Worker)
		{
			if (Br != 0xFFFF)
			{//A party for a mine whose task has ended or cannot be done, or
				//one man too many for the mine
				if (Idle[MID] < kStuckTicks)
				{
					continue;
				}
				CT->UnRegisterNewUnit( OB );
			}
			if (OB->BrigadeID == 0xFFFF)
			{
				OB->Borg = 1;
				CT->Free.AddObject( OB );
			}
			OB->DoNotCall = false;
			OB->NoBuilder = false;
		}
		Unemployed[NI]++;
		if (Jobs >= kJobsPerCycle)
		{
			continue;
		}
		Jobs++;
		OB->UnBlockUnit();
		if (( Br == CT->OnField.ID && GiveFieldWork( OB, CT ) )
			|| GiveWork( OB, CT, Br == CT->OnStone.ID ? byte( StoneID ) : ( Br == CT->OnWood.ID ? byte( TreeID ) : ScarceRes( CT ) ) ))
		{
			Unemployed[NI]--;
			Idle[MID] = 0;
		}
	}
}

//-------------------------------------------------------------------------//
//                                Building                                 //
//-------------------------------------------------------------------------//

//Largest share of a stock one unit costs, in percent; 1000 = not affordable
static int CostPercent( byte NI, word NIndex )
{
	int Cost[8];
	GetUnitCost( NI, NIndex, Cost );
	int P = 0;
	for (int i = 0; i < 8; i++)
	{
		if (Cost[i] <= 0)
		{
			continue;
		}
		int Stock = XRESRC( NI, i );
		if (Stock < Cost[i])
		{
			return 1000;
		}
		int p = Cost[i] > 1000000 ? 1000 : Cost[i] * 100 / Stock;
		P = p > P ? p : P;
	}
	return P;
}

static int UpgradePercent( int NI, NewUpgrade* U )
{
	int P = 0;
	for (int i = 0; i < 8; i++)
	{
		if (!U->Cost[i])
		{
			continue;
		}
		int Stock = XRESRC( NI, i );
		if (Stock < U->Cost[i])
		{
			return 1000;
		}
		int p = int( U->Cost[i] ) * 100 / Stock;
		P = p > P ? p : P;
	}
	return P;
}

static bool BuiltByPeasants( City* CT, word NIndex )
{
	Nation* NT = CT->Nat;
	word P = NT->UID_PEASANT;
	for (int i = 0; i < NT->PACount[P]; i++)
	{
		if (NT->PAble[P][i] == NIndex)
		{
			return true;
		}
	}
	return false;
}

bool AIE_MayBuild( City* CT, word NIndex )
{
	int NI = CT->NI;
	if (NIndex >= 2048 || NextTry[NI][NIndex] > tmtmt || CT->NConstructions >= 60
		|| CostPercent( byte( NI ), NIndex ) > 100)
	{
		return false;
	}
	byte Use = CT->Nat->Mon[NIndex]->newMons->Usage;
	if (Use == FarmID)
	{
		return true;
	}
	//Towers do not compete with the other buildings
	if (Use == TowerID && CountTowers( CT ) >= MaxTowers( CT ))
	{
		return false;
	}
	//The more hands, the more sites; houses do not count
	int Sites = 0;
	for (int i = 0; i < CT->NConstructions; i++)
	{
		OneObject* OB = CT->Construction[i] != 0xFFFF ? Group[CT->Construction[i]] : NULL;
		if (OB && OB->Serial == CT->ConstructionSN[i] && OB->newMons->Usage != FarmID
			&& ( OB->newMons->Usage == TowerID ) == ( Use == TowerID ))
		{
			Sites++;
		}
	}
	int Max = 1 + CT->UnitAmount[CT->Nat->UID_PEASANT] / 15;
	Max = Max > 8 ? 8 : Max;
	if (Use == TowerID)
	{
		Max = Max > 3 ? 3 : Max;
	}
	return Sites < Max;
}

void AIE_BuildFailed( City* CT, word NIndex )
{
	if (NIndex < 2048)
	{
		NewMonster* NM = CT->Nat->Mon[NIndex]->newMons;
		int Pause = NM->Port ? 0 : ( NIndex == CT->Nat->UID_HOUSE ? 16 : kRetryTicks );
		NextTry[CT->NI][NIndex] = tmtmt + Pause;
	}
}

bool AIE_NeedFarm( City* CT )
{
	int People = CT->Nat->NGidot;
	int Room = CT->Nat->NFarms + CT->FarmsUnderConstruction;
	if (Room == 0 && People < 10)
	{
		return false;
	}
	//Producers stop as soon as there is no room: with many of them the
	//reserve has to be larger
	int Reserve = 6 + People / 4 + 3 * NProducers[CT->NI];
	Reserve = Reserve > 120 ? 120 : Reserve;
	return Room - People < Reserve;
}

//A port at a pond is worth nothing when the enemy lives beyond the sea
static bool ToForeignCoast( City* CT, int wx, int wy )
{
	if (!AIG_Overseas( CT->NI ))
	{
		return true;
	}
	bool Foreign = false;
	for (int i = 0; i < NCost; i++)
	{
		if (COSTPL[i].Island != CT->MyIsland)
		{
			Foreign = true;
			if (AIG_SeaWay( wx, wy, COSTPL[i].xw >> 2, COSTPL[i].yw >> 2 ))
			{
				return true;
			}
		}
	}
	return !Foreign;
}

//A place on the coast. The original search tried one place per cycle, took
//the whole strip along the water for possible and gave up after five.
bool AIE_FindPortPlace( City* CT, word NIndex, int* x, int* y )
{
	int NI = CT->NI;
	if (PortWait[NI] > tmtmt)
	{
		return false;
	}
	GeneralObject* GO = CT->Nat->Mon[NIndex];
	NPORTS = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU && NPORTS < 32; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (OB && OB->NNUM == NI && !OB->Sdoxlo && OB->newMons->Usage == PortID)
		{
			PORTSX[NPORTS] = OB->RealX >> 11;
			PORTSY[NPORTS] = OB->RealY >> 11;
			NPORTS++;
		}
	}
	int Home = GetTopology( CT->CenterX << 7, CT->CenterY << 7 );
	if (Home >= NAreas)
	{
		return false;
	}
	int MaxX = msx >> 2;
	int MaxY = msy >> 2;
	SsMaxX = MaxX; //used by CheckPort
	SsMaxY = MaxY;
	int Tests = 0;
	for (int Looked = 0; Looked < 4000 && Tests < 12; Looked++)
	{
		if (PortRing[NI] >= RRad)
		{//Once around. Second pass: also where enemy ships are in sight
			PortRing[NI] = 0;
			PortPos[NI] = 0;
			PortPass[NI]++;
			if (!( PortPass[NI] & 1 ))
			{//Nothing at all: do not search on every cycle for the rest of the game
				PortWait[NI] = tmtmt + 1500;
			}
			break;
		}
		Radio* R = &Rarr[PortRing[NI]];
		if (PortPos[NI] >= R->N)
		{
			PortRing[NI]++;
			PortPos[NI] = 0;
			continue;
		}
		int cx = CT->CenterX + R->xi[PortPos[NI]];
		int cy = CT->CenterY + R->yi[PortPos[NI]];
		PortPos[NI]++;
		if (cx < 6 || cy < 6 || cx >= MaxX - 6 || cy >= MaxY - 6)
		{
			continue;
		}
		word Top = TopRef[cx + cx + ( cy << ( TopSH + 1 ) )];
		if (Top >= NAreas || LinksDist[Home * NAreas + Top] >= 0xFFFE
			|| ( Top != Home && LinksDist[Home * NAreas + Top] > 240 )
			|| ( !( PortPass[NI] & 1 ) && GNFO.EINF[NI]->GetSafeVal( cx, cy ) )
			|| !CheckPort( cx, cy ))
		{
			continue;
		}
		int px = ( cx << 11 ) + 1024;
		int py = ( cy << 11 ) + 1024;
		Tests++;
		if (CheckCreationAbility( byte( NI ), GO->newMons, &px, &py, NULL, 0 ) != -1 && ToForeignCoast( CT, PortBuiX >> 2, PortBuiY >> 2 ))
		{
			*x = px;
			*y = py;
			return true;
		}
	}
	return false;
}

//Builds the thing, or what it depends on. True: it is there or in work.
static bool Require( City* CT, word NIndex, int Deep )
{
	if (CT->UnitAmount[NIndex])
	{
		return true;
	}
	Nation* NT = CT->Nat;
	GeneralObject* GO = NT->Mon[NIndex];
	if (GO->ManualDisable)
	{
		return false;
	}
	if (GO->Enabled)
	{
		if (GO->newMons->Building && BuiltByPeasants( CT, NIndex ) && CostPercent( CT->NI, NIndex ) <= 100)
		{
			CT->BuildNow( NIndex );
		}
		return false;
	}
	if (Deep > 4)
	{
		return false;
	}
	for (int i = 0; i < NT->NCOND; i++)
	{
		if (NT->CLRef[i][0] != NIndex)
		{
			continue;
		}
		for (int j = 0; j < NT->CLSize[i]; j++)
		{
			word uc = NT->CLRef[i][j + 1];
			if (uc < 2048 && !CT->UnitAmount[uc])
			{
				Require( CT, uc, Deep + 1 );
			}
		}
	}
	return false;
}

//Usage says little about ships; sort them by what they can do
static int FindUnit( City* CT, bool Port, bool Ferry )
{
	Nation* NT = CT->Nat;
	int Found = -1;
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		NewMonster* NM = NT->Mon[u]->newMons;
		if (NT->Mon[u]->ManualDisable)
		{
			continue;
		}
		if (( Port && NM->Building && NM->Usage == PortID && BuiltByPeasants( CT, word( u ) ) )
			|| ( Ferry && !NM->Building && NM->LockType && NM->Transport ))
		{
			if (Found < 0 || NT->Mon[u]->Enabled)
			{
				Found = u;
			}
		}
	}
	return Found;
}

//Resources around a cell of 128 pixels
static int ResAround( int cx, int cy, byte Res )
{
	int Sum = 0;
	for (int dx = -3; dx <= 3; dx++)
	{
		for (int dy = -3; dy <= 3; dy++)
		{
			int x = cx + dx;
			int y = cy + dy;
			if (x < 0 || y < 0 || x >= VAL_SPRNX || y >= VAL_SPRNX)
			{
				continue;
			}
			int c = x + ( y << SprShf );
			for (int i = 0; SpRefs[c] && i < NSpri[c]; i++)
			{
				OneSprite* OS = &Sprites[SpRefs[c][i]];
				if (OS->Enabled && OS->OC->ResType == Res)
				{
					Sum++;
				}
			}
		}
	}
	return Sum;
}

//A new storehouse where there still is wood or stone
static void NewStore( City* CT )
{
	int NI = CT->NI;
	const bool Wood = WoodGone[NI] > 3;
	const bool Stone = StoneGone[NI] > 3;
	WoodGone[NI] -= ( WoodGone[NI] + 7 ) >> 3;
	StoneGone[NI] -= ( StoneGone[NI] + 7 ) >> 3;
	if (( !Wood && !Stone ) || StoreSearch[NI] > tmtmt)
	{
		return;
	}
	Nation* NT = CT->Nat;
	int U = -1;
	for (int u = 0; u < NT->NMon && u < 2048 && U < 0; u++)
	{
		if (NT->Mon[u]->newMons->Building && NT->Mon[u]->newMons->Usage == SkladID && BuiltByPeasants( CT, word( u ) ))
		{
			U = u;
		}
	}
	if (U < 0 || !NT->Mon[U]->Enabled || CT->UnitAmount[U] >= 20 || CT->UnitAmount[U] > CT->ReadyAmount[U]
		|| CostPercent( byte( NI ), word( U ) ) > 100 || !AIE_MayBuild( CT, word( U ) ))
	{
		return;
	}
	StoreSearch[NI] = tmtmt + 256;
	int Home = GetTopology( CT->CenterX << 7, CT->CenterY << 7 );
	if (Home >= NAreas)
	{
		return;
	}
	const byte Res = byte( Wood ? TreeID : StoneID );
	int MaxX = msx >> 2;
	int MaxY = msy >> 2;
	int Tests = 0;
	for (int r = 4; r < 60 && Tests < 12; r++)
	{
		for (int j = 0; j < Rarr[r].N && Tests < 12; j++)
		{
			int cx = CT->CenterX + Rarr[r].xi[j];
			int cy = CT->CenterY + Rarr[r].yi[j];
			if (( cx & 1 ) || ( cy & 1 ) || cx < 3 || cy < 3 || cx >= MaxX - 3 || cy >= MaxY - 3)
			{
				continue;
			}
			word Top = TopRef[cx + cx + ( cy << ( TopSH + 1 ) )];
			if (Top >= NAreas || ( Top != Home && LinksDist[Home * NAreas + Top] > 160 )
				|| GNFO.EINF[NI]->GetSafeVal( cx, cy ) || ResAround( cx, cy, Res ) < ( Wood ? 12 : 6 ))
			{
				continue;
			}
			Tests++;
			int IDX = SmartCreationUnit( byte( NI ), U, ( cx << 11 ) + 1024, ( cy << 11 ) + 1024 );
			if (IDX >= 0)
			{
				CT->AddConstruction( Group[IDX] );
				CT->UnitAmount[U]++;
				WoodGone[NI] = 0;
				StoneGone[NI] = 0;
				return;
			}
		}
	}
	StoreSearch[NI] = tmtmt + 1500;
}

//-------------------------------------------------------------------------//
//                             Towers and fleet                            //
//-------------------------------------------------------------------------//

//A place for a building near a cell of 128 pixels, also where the enemy is
//in sight. Leaves no "unusable" marks behind like the original search.
//From: ground area it must be reachable from, -1 = the town
static bool FindSpot( City* CT, word NIndex, int cx, int cy, int r0, int r1, int* Tests, int* x, int* y, int From = -1 )
{
	int NI = CT->NI;
	NewMonster* NM = CT->Nat->Mon[NIndex]->newMons;
	int Home = From >= 0 ? From : GetTopology( CT->CenterX << 7, CT->CenterY << 7 );
	int MaxX = msx >> 2;
	int MaxY = msy >> 2;
	for (int r = r0; r <= r1 && r < RRad; r++)
	{
		for (int j = 0; j < Rarr[r].N && *Tests > 0; j++)
		{
			int xx = cx + Rarr[r].xi[j];
			int yy = cy + Rarr[r].yi[j];
			if (xx < 3 || yy < 3 || xx >= MaxX - 3 || yy >= MaxY - 3)
			{
				continue;
			}
			word Top = TopRef[xx + xx + ( yy << ( TopSH + 1 ) )];
			if (Top >= NAreas || ( Home < NAreas && Top != Home && LinksDist[Home * NAreas + Top] >= 0xFFFE ))
			{
				continue;
			}
			if (NM->Usage == TowerID)
			{//Towers shoot over their neighbours only at some distance
				bool Near = false;
				for (int p = 0; p < NPORTS && !Near; p++)
				{
					Near = Norma( PORTSX[p] - xx, PORTSY[p] - yy ) < 5;
				}
				if (Near)
				{
					continue;
				}
			}
			int px = ( xx << 11 ) + 1024;
			int py = ( yy << 11 ) + 1024;
			( *Tests )--;
			if (CheckCreationAbility( byte( NI ), NM, &px, &py, NULL, 0 ) != -1)
			{
				*x = px;
				*y = py;
				return true;
			}
		}
	}
	return false;
}

static int FindTowerType( City* CT )
{
	Nation* NT = CT->Nat;
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		GeneralObject* GO = NT->Mon[u];
		if (GO->newMons->Building && GO->newMons->Usage == TowerID && GO->Enabled && BuiltByPeasants( CT, word( u ) ))
		{
			return u;
		}
	}
	return -1;
}

static int CountTowers( City* CT )
{
	int N = 0;
	for (int u = 0; u < CT->Nat->NMon && u < 2048; u++)
	{
		if (CT->UnitAmount[u] && CT->Nat->Mon[u]->newMons->Usage == TowerID)
		{
			N += CT->UnitAmount[u];
		}
	}
	//Those of the forward base are counted there
	N -= AIO_Towers( byte( CT->NI ) );
	return N < 0 ? 0 : N;
}

static int MaxTowers( City* CT )
{
	int Max = CT->Difficulty ? 2 + NPeasants[CT->NI] / 40 : 3;
	const bool Danger = AID_NavalThreat( byte( CT->NI ) ) || AID_UnderAttack( byte( CT->NI ) );
	//Every tower makes the next one dearer: leave some for the forward base
	const int Cap = Danger ? ( CT->Difficulty ? 13 : 18 ) : 9;
	if (Danger)
	{
		Max += 6;
	}
	Max = Max > Cap ? Cap : Max;
	//Every tower costs gold all the time
	return XRESRC( CT->NI, GoldID ) < 5000 && Max > 4 ? 4 : Max;
}

//Positions of all own towers, for FindSpot
static void CollectTowers( int NI )
{
	NPORTS = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU && NPORTS < 32; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (OB && OB->NNUM == NI && !OB->Sdoxlo && OB->newMons->Usage == TowerID)
		{
			PORTSX[NPORTS] = OB->RealX >> 11;
			PORTSY[NPORTS] = OB->RealY >> 11;
			NPORTS++;
		}
	}
}

//The unit files give artillery depots no USAGE, only the places for guns
static bool IsDepot( NewMonster* NM )
{
	return NM->Building && ( NM->ArtDepo || NM->Usage == ArtDepoID );
}

int AIE_KindOf( City* CT, word NIndex )
{
	Nation* NT = CT->Nat;
	NewMonster* NM = NT->Mon[NIndex]->newMons;
	if (!NM->Building)
	{
		return AIE_OTHER;
	}
	if (NM->Usage == TowerID)
	{
		return AIE_TOWER;
	}
	if (IsDepot( NM ))
	{
		return AIE_GUNS;
	}
	if (!AID_IsArmyProducer( NT, NIndex ))
	{
		return AIE_OTHER;
	}
	int Riders = 0;
	int Foot = 0;
	for (int j = 0; j < NT->PACount[NIndex]; j++)
	{
		int C = AIG_ClassOf( NT->Mon[NT->PAble[NIndex][j]]->newMons );
		if (C == AIG_LIGHTCAV || C == AIG_HEAVYCAV || C == AIG_DRAGOON)
		{
			Riders++;
		}
		else if (C >= 0)
		{
			Foot++;
		}
	}
	return Riders > Foot ? AIE_HORSE : ( Foot ? AIE_FOOT : AIE_OTHER );
}

int AIE_BaseBuilding( City* CT, int Kind )
{
	Nation* NT = CT->Nat;
	int Best = -1;
	int BestScore = 0;
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		GeneralObject* GO = NT->Mon[u];
		if (!GO->newMons->Building || !GO->Enabled || GO->ManualDisable || AIE_KindOf( CT, word( u ) ) != Kind
			|| !BuiltByPeasants( CT, word( u ) ))
		{
			continue;
		}
		const int Cost = CostPercent( byte( CT->NI ), word( u ) );
		if (Cost > ( Kind == AIE_GUNS ? 75 : 90 ))
		{
			continue;
		}
		//More kinds of soldiers that can be trained at once, then the price
		int Score = 101 - Cost;
		for (int j = 0; j < NT->PACount[u]; j++)
		{
			GeneralObject* S = NT->Mon[NT->PAble[u][j]];
			Score += Kind != AIE_TOWER && S->Enabled && AID_IsArmyUnit( S ) ? 40 : 0;
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = u;
		}
	}
	return Best;
}

int AIE_PlaceAt( City* CT, word NIndex, int cx, int cy, int r0, int r1 )
{
	int From = -1;
	int bx, by;
	if (AIO_Place( byte( CT->NI ), &bx, &by ))
	{
		From = AIG_TopAt( bx, by );
	}
	if (From < 0)
	{
		return -1;
	}
	CollectTowers( CT->NI );
	int x, y;
	int Tests = 100;
	if (!FindSpot( CT, NIndex, cx, cy, r0, r1, &Tests, &x, &y, From ))
	{
		return -1;
	}
	int IDX = SmartCreationUnit( byte( CT->NI ), NIndex, x, y );
	if (IDX >= 0)
	{
		CT->UnitAmount[NIndex]++;
	}
	return IDX;
}

//Which building needs a tower most? The original looked only for places
//without an enemy near, so a town under siege never got one.
bool AIE_FindTowerPlace( City* CT, word NIndex, int* x, int* y )
{
	int NI = CT->NI;
	EnemyInfo* EIN = GNFO.EINF[NI];
	CollectTowers( NI );
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	static const int kAnchors = 4;
	int AX[kAnchors], AY[kAnchors], AS[kAnchors];
	for (int k = 0; k < kAnchors; k++)
	{
		AS[k] = 0;
		AX[k] = 0;
		AY[k] = 0;
	}
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->NewBuilding || !OB->Ready || OB->newMons->Wall
			|| AIO_Near( byte( NI ), OB->RealX >> 12, OB->RealY >> 12 ))
		{
			continue;
		}
		int Score;
		switch (OB->newMons->Usage)
		{
		case TowerID:
		case FieldID:
			continue;
		case PortID:
			Score = 90;
			break;
		case MineID:
			Score = 45;
			break;
		case CenterID:
			Score = 60;
			break;
		case FarmID:
			Score = 12;
			break;
		default:
			Score = 30;
		}
		int bx = OB->RealX >> 11;
		int by = OB->RealY >> 11;
		//Enemy ships that can shoot at it: the nearest one gives the direction
		int Near = 26;
		int sx = 0;
		int sy = 0;
		for (int s = 0; EIN && s < EIN->NHSHIPS; s++)
		{
			int dx = ( EIN->SHIPS[s].x >> 11 ) - bx;
			int dy = ( EIN->SHIPS[s].y >> 11 ) - by;
			int D = Norma( dx, dy );
			if (D < Near)
			{
				Near = D;
				sx = dx;
				sy = dy;
			}
		}
		if (Near < 26)
		{
			Score += 80;
		}
		int Covered = 0;
		for (int p = 0; p < NPORTS; p++)
		{
			if (Norma( PORTSX[p] - bx, PORTSY[p] - by ) < 9)
			{
				Covered++;
			}
		}
		Score /= 1 + 2 * Covered;
		//Nobody can build while soldiers stand at the site
		if (Score < 10 || AIG_EnemyPowerNear( byte( NI ), bx >> 1, by >> 1, 4 ) > 100)
		{
			continue;
		}
		if (Near < 26 && Near > 0)
		{
			int Step = Near > 8 ? 4 : Near / 2;
			bx += sx * Step / Near;
			by += sy * Step / Near;
		}
		//The best ones, not all in the same corner
		int Slot = -1;
		for (int k = 0; k < kAnchors && Slot < 0; k++)
		{
			if (AS[k] && Norma( AX[k] - bx, AY[k] - by ) < 6)
			{
				Slot = k;
			}
		}
		if (Slot < 0)
		{
			Slot = 0;
			for (int k = 1; k < kAnchors; k++)
			{
				Slot = AS[k] < AS[Slot] ? k : Slot;
			}
		}
		if (Score > AS[Slot])
		{
			AS[Slot] = Score;
			AX[Slot] = bx;
			AY[Slot] = by;
		}
	}
	for (int n = 0; n < kAnchors; n++)
	{
		int Best = 0;
		for (int k = 1; k < kAnchors; k++)
		{
			Best = AS[k] > AS[Best] ? k : Best;
		}
		if (!AS[Best])
		{
			break;
		}
		AS[Best] = 0;
		int Tests = 60;
		if (FindSpot( CT, NIndex, AX[Best], AY[Best], 0, 9, &Tests, x, y ))
		{
			return true;
		}
	}
	return false;
}

static void Towers( City* CT )
{
	int NI = CT->NI;
	if (CannonState == 1 || CT->Difficulty == 0)
	{
		return;
	}
	const bool Danger = AID_NavalThreat( byte( NI ) ) || AID_UnderAttack( byte( NI ) );
	if (NPeasants[NI] >= ( Danger ? 20 : 60 ) && !( ( ( tmtmt >> 3 ) + NI ) & 7 ))
	{
		int U = FindTowerType( CT );
		if (U >= 0 && CostPercent( byte( NI ), word( U ) ) <= ( Danger ? 60 : 20 ))
		{
			CT->BuildNow( word( U ) );
		}
	}
	//A new tower fires once in a while, a fully upgraded one all the time.
	//Every tower has to be upgraded by itself.
	int Orders = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	//Those of the forward base first, and as soon as possible. A tower does not
	//fire while it is being upgraded: under attack only one at a time, and only
	//if another one fires meanwhile.
	int Firing = 0;
	int Silent = 0;
	bool Fight = false;
	for (int pass = 0; pass < 2; pass++)
	{
		for (int i = 0; i < NU; i++)
		{
			OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
			if (!OB || OB->NNUM != NI || OB->Sdoxlo || OB->newMons->Usage != TowerID
				|| OB->Stage < OB->Ref.General->MoreCharacter->ProduceStages
				|| !AIO_Near( byte( NI ), OB->RealX >> 12, OB->RealY >> 12 ))
			{
				continue;
			}
			if (!pass)
			{
				Firing += OB->Ready;
				Silent += !OB->Ready;
				Fight = Fight || OB->EnemyID != 0xFFFF;
				continue;
			}
			if (!OB->Ready || ( Fight && ( Silent || Firing < 2 ) ))
			{
				continue;
			}
			GeneralObject* GO = OB->Ref.General;
			for (int k = 0; k < GO->NUpgrades; k++)
			{
				word up = GO->Upg[k];
				NewUpgrade* U = CT->Nat->UPGRADE[up];
				if (U->Individual && U->Enabled && U->Level == OB->SingleUpgLevel && UpgradePercent( NI, U ) <= 85)
				{
					OB->PerformUpgrade( up, OB->Index );
					if (!OB->Ready)
					{
						Firing--;
						Silent++;
					}
					break;
				}
			}
		}
	}
	for (int i = 0; i < NU && Orders < 2; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->Ready || OB->LocalOrder || OB->EnemyID != 0xFFFF
			|| OB->newMons->Usage != TowerID)
		{
			continue;
		}
		GeneralObject* GO = OB->Ref.General;
		for (int k = 0; k < GO->NUpgrades; k++)
		{
			word up = GO->Upg[k];
			NewUpgrade* U = CT->Nat->UPGRADE[up];
			if (U->Individual && U->Enabled && U->Level == OB->SingleUpgLevel
				&& UpgradePercent( NI, U ) <= ( Danger ? 40 : 10 ))
			{
				OB->PerformUpgrade( up, OB->Index );
				Orders++;
				break;
			}
		}
	}
}

static bool Warship( NewMonster* NM )
{
	return NM->LockType && !NM->Transport && NM->Usage != FisherID && GetShipForce( NM->Usage ) > 0;
}

//What an upgrade does for the fleet: new ships 100, faster building 90
static int NavalValue( Nation* NT, NewUpgrade* U )
{
	if (( U->CtgUpgrade != 11 && U->CtgUpgrade != 5 ) || ( U->CtgUpgrade == 5 && U->UnitType == 1 ))
	{
		return 0;
	}
	int N = U->UnitGroup ? U->NUnits : 1;
	for (int i = 0; i < N; i++)
	{
		int u = U->UnitGroup ? U->UnitGroup[i] : U->UnitValue;
		if (u >= 0 && u < NT->NMon && Warship( NT->Mon[u]->newMons ))
		{
			return U->CtgUpgrade == 11 ? 100 : 90;
		}
	}
	return 0;
}

//Frigates and ships of the line have to be invented first (academy, port).
//The scripts leave that to chance.
static void NavalResearch( City* CT )
{
	int NI = CT->NI;
	Nation* NT = CT->Nat;
	for (int b = 0; b < NT->NMon && b < 2048; b++)
	{
		GeneralObject* GO = NT->Mon[b];
		if (!GO->newMons->Building || !GO->NUpgrades)
		{
			continue;
		}
		int Best = -1;
		int BestValue = 0;
		bool Wanted = false;
		for (int k = 0; k < GO->NUpgrades; k++)
		{
			NewUpgrade* U = NT->UPGRADE[GO->Upg[k]];
			if (U->Done || U->IsDoing || U->Individual || U->StageUp || U->ManualDisable)
			{
				continue;
			}
			int V = NavalValue( NT, U );
			Wanted = Wanted || V;
			int P = V && U->Enabled ? UpgradePercent( NI, U ) : 1000;
			if (P <= 80 && V * 2 - P > BestValue)
			{
				BestValue = V * 2 - P;
				Best = GO->Upg[k];
			}
		}
		if (Wanted && !CT->UnitAmount[b] && GO->newMons->Usage != PortID && GO->newMons->Usage != TowerID)
		{//An academy first
			Require( CT, word( b ), 1 );
			continue;
		}
		if (Best < 0 || !CT->UnBusyAmount[b])
		{
			continue;
		}
		OneObject* OB = CT->Producer[b] != 0xFFFF ? Group[CT->Producer[b]] : NULL;
		if (OB && OB->NNUM == NI && OB->NIndex == b && !OB->Sdoxlo && OB->Ready && !OB->LocalOrder)
		{
			OB->PerformUpgrade( word( Best ), OB->Index );
			if (OB->LocalOrder)
			{
				char t[160];
				_snprintf( t, sizeof( t ) - 1, "naval research: %s", NT->UPGRADE[Best]->Name ? NT->UPGRADE[Best]->Name : "?" );
				t[sizeof( t ) - 1] = 0;
				AIG_Note( byte( NI ), t );
			}
		}
	}
}

int AIE_FleetForce( City* CT )
{
	int F = 0;
	for (int u = 0; u < CT->Nat->NMon && u < 2048; u++)
	{
		if (CT->UnitAmount[u] && Warship( CT->Nat->Mon[u]->newMons ))
		{
			F += CT->UnitAmount[u] * GetShipForce( CT->Nat->Mon[u]->newMons->Usage );
		}
	}
	return F;
}

static int EnemyFleet( int NI )
{
	return GNFO.EINF[NI] ? GNFO.EINF[NI]->ShipsForce : 0;
}

bool AIE_SeaTooDangerous( City* CT )
{
	return EnemyFleet( CT->NI ) > 2 * AIE_FleetForce( CT ) + 10;
}

//The warship this port shall build now, or -1
static int ChooseWarship( City* CT, word Port )
{
	Nation* NT = CT->Nat;
	int NI = CT->NI;
	int Galleys = 0;
	int Others = 0;
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		if (Warship( NT->Mon[u]->newMons ))
		{
			( NT->Mon[u]->newMons->Usage == GaleraID ? Galleys : Others ) += CT->UnitAmount[u];
		}
	}
	int Best = -1;
	int BestScore = 0;
	for (int k = 0; k < NT->PACount[Port]; k++)
	{
		word u = NT->PAble[Port][k];
		GeneralObject* GO = NT->Mon[u];
		if (!GO->Enabled || !Warship( GO->newMons ) || CostPercent( byte( NI ), u ) > ( AID_NavalThreat( byte( NI ) ) ? 70 : 40 ))
		{
			continue;
		}
		if (GO->newMons->Usage == LinkorID && ( CT->UnitAmount[u] >= 4 || XRESRC( NI, GoldID ) < 60000 ))
		{//Her crew wants a lot of gold, all the time
			continue;
		}
		//Force for the time in the dock. Galleys only shell the coast, they do
		//not sail with the fleet: a few are enough.
		int Score = GetShipForce( GO->newMons->Usage ) * 100000 / ( GO->MoreCharacter->ProduceStages + 2500 );
		if (GO->newMons->Usage == GaleraID && Galleys >= 3 && Galleys > Others / 2)
		{
			Score = 1;
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = u;
		}
	}
	return Best;
}

//Orders for all idle ports: warships and, if the army has to cross the sea,
//ferries. Before, ferries always came first: one port was busy with them for
//good while enemy ships sank one after the other.
static void Shipyards( City* CT, int Ferry, int WantFerries )
{
	int NI = CT->NI;
	CT->AI_WATER_BATTLE = 1;
	const int Enemy = EnemyFleet( NI );
	int Own = AIE_FleetForce( CT );
	int Have = Ferry >= 0 ? CT->UnitAmount[Ferry] : 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{//What is in the docks already
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || OB->newMons->Usage != PortID || !OB->LocalOrder)
		{
			continue;
		}
		if (Ferry >= 0 && OB->CheckAbility( word( Ferry ), true ) > 0)
		{
			Have++;
		}
		else
		{
			Own += 5;
		}
	}
	const bool Fleet = AID_Focus( byte( NI ) ) == 4;
	int WantForce = 15 + Enemy * ( Fleet ? 2 : 3 ) / ( Fleet ? 1 : 2 ) + ( Fleet ? 20 : 0 );
	const int Limit = ( CT->Difficulty ? 60 + 30 * CT->Difficulty : 0 ) * ( Fleet ? 4 : 3 ) / 3;
	WantForce = WantForce > Limit ? Limit : WantForce;
	if (WantForce < 40 && XRESRC( NI, TreeID ) > 40000 && XRESRC( NI, GoldID ) > 40000)
	{
		WantForce = Limit < 40 ? Limit : 40;
	}
	const bool Blockade = AID_NavalThreat( byte( NI ) ) && Own < Enemy;
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || OB->newMons->Usage != PortID || !OB->Ready || OB->LocalOrder)
		{
			continue;
		}
		int Ship = Own < WantForce ? ChooseWarship( CT, OB->NIndex ) : -1;
		//Two ferries, then escorts, then the other ferries
		bool Ferries = Ferry >= 0 && CT->Nat->Mon[Ferry]->Enabled && Have < WantFerries;
		if (Ferries && Ship >= 0 && ( Blockade || ( Have >= 2 && Own < 15 ) ))
		{
			Ferries = false;
		}
		if (Ferries)
		{
			OB->Produce( word( Ferry ) );
			Have += OB->LocalOrder ? 1 : 0;
		}
		else if (Ship >= 0)
		{
			OB->Produce( word( Ship ) );
			Own += OB->LocalOrder ? GetShipForce( CT->Nat->Mon[Ship]->newMons->Usage ) : 0;
		}
	}
}

//--- For the flight from a lost town (AiRefuge.cpp) ---

//A town hall that peasants of this type can build, the cheapest first.
//Percent: of the stock, 1000 = not affordable.
int AIE_TownType( City* CT, word Peasant, int* Percent )
{
	Nation* NT = CT->Nat;
	int Town = -1;
	for (int j = 0; j < NT->PACount[Peasant]; j++)
	{
		word u = NT->PAble[Peasant][j];
		GeneralObject* GO = NT->Mon[u];
		if (u < 2048 && GO->newMons->Building && GO->newMons->Usage == CenterID && GO->Enabled && !GO->ManualDisable)
		{
			int P = CostPercent( byte( CT->NI ), u );
			if (Town < 0 || P < *Percent)
			{
				Town = u;
				*Percent = P;
			}
		}
	}
	return Town;
}

int AIE_PlaceTown( City* CT, word NIndex, int cx, int cy, int From )
{
	int x, y;
	int Tests = 80;
	if (From < 0 || !FindSpot( CT, NIndex, cx, cy, 0, 16, &Tests, &x, &y, From ))
	{
		return -1;
	}
	int IDX = SmartCreationUnit( byte( CT->NI ), NIndex, x, y );
	if (IDX >= 0)
	{
		CT->UnitAmount[NIndex]++;
	}
	return IDX;
}

int AIE_ResAround( int cx, int cy, byte Res )
{
	return ResAround( cx, cy, Res );
}

void AIE_Moved( byte NI )
{
	if (NI > 7)
	{
		return;
	}
	//Searches start at the centre of the town: begin anew
	memset( NextTry[NI], 0, sizeof( NextTry[NI] ) );
	StoreTick[NI] = -1;
	StoreSearch[NI] = 0;
	WoodGone[NI] = 0;
	StoneGone[NI] = 0;
	PortRing[NI] = 0;
	PortPos[NI] = 0;
	PortPass[NI] = 0;
	PortWait[NI] = 0;
}

//-------------------------------------------------------------------------//
//                                Artillery                                //
//-------------------------------------------------------------------------//
//The scripts want a few guns, if any, and only after a lot of research. But
//without guns every attack breaks at the towers: mortars outrange them.

static int Soldiers( City* CT )
{
	Nation* NT = CT->Nat;
	int N = 0;
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		if (CT->UnitAmount[u])
		{
			int C = AIG_ClassOf( NT->Mon[u]->newMons );
			N += C >= 0 && C != AIG_ART ? CT->UnitAmount[u] : 0;
		}
	}
	return N;
}

//How many guns of this kind belong to so many soldiers?
static int GunsWanted( City* CT, byte Usage, int Men )
{
	int N = 0;
	if (Usage == SupMortID)
	{//Mortars: cheap, reach farther than any tower
		N = Men / 18;
		N = N > 30 ? 30 : N;
	}
	else if (Usage == MortiraID)
	{//Howitzers
		N = Men / 60;
		N = N > 10 ? 10 : N;
	}
	else if (Usage == PushkaID)
	{//Cannons cost gold all the time
		N = XRESRC( CT->NI, GoldID ) > 10000 ? Men / 60 : 0;
		N = N > 10 ? 10 : N;
	}
	else
	{
		return 0;
	}
	if (AID_Focus( byte( CT->NI ) ) == 3)
	{
		N = N * 3 / 2;
	}
	return Men >= 40 && N < 2 ? 2 : N;
}

//The gun this depot shall cast now, or -1
static int ChooseGun( City* CT, word Depot, int Men, const word* InWork )
{
	Nation* NT = CT->Nat;
	int Best = -1;
	int BestLack = 0;
	for (int j = 0; j < NT->PACount[Depot]; j++)
	{
		word u = NT->PAble[Depot][j];
		if (u >= 2048 || !NT->Mon[u]->Enabled)
		{
			continue;
		}
		NewMonster* NM = NT->Mon[u]->newMons;
		if (!NM->Artilery || !NM->ArtSet || NM->ArtSet > 4 || CostPercent( byte( CT->NI ), u ) > 25)
		{
			continue;
		}
		const int Want = GunsWanted( CT, NM->Usage, Men );
		int Have = 0;
		int Slots = 0;
		for (int k = 0; k < NT->NMon && k < 2048; k++)
		{//Types of all nations share the places in the depots
			NewMonster* N2 = NT->Mon[k]->newMons;
			if (N2->ArtSet == NM->ArtSet && !N2->Building)
			{
				Slots += InWork[k];
				Have += CT->UnitAmount[k] + InWork[k];
			}
		}
		if (Want <= Have || NT->NArtUnits[NM->ArtSet - 1] + Slots >= NT->NArtdep * NM->NInArtDepot)
		{
			continue;
		}
		const int Lack = ( Want - Have ) * 100 / Want;
		if (Lack > BestLack)
		{
			BestLack = Lack;
			Best = u;
		}
	}
	return Best;
}

void AIE_ReportGuns( City* CT, char* Text )
{
	Nation* NT = CT->Nat;
	const int Men = Soldiers( CT );
	int Depots = 0;
	int Ready = 0;
	int Have[3] = { 0, 0, 0 };
	int Open[3] = { 0, 0, 0 };
	static const byte Kind[3] = { SupMortID, MortiraID, PushkaID };
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		NewMonster* NM = NT->Mon[u]->newMons;
		if (IsDepot( NM ))
		{
			Depots += CT->UnitAmount[u];
			Ready += CT->ReadyAmount[u];
			for (int j = 0; j < NT->PACount[u] && CT->UnitAmount[u]; j++)
			{
				GeneralObject* GO = NT->Mon[NT->PAble[u][j]];
				for (int k = 0; k < 3; k++)
				{
					Open[k] |= GO->newMons->Usage == Kind[k] && GO->Enabled;
				}
			}
		}
		for (int k = 0; k < 3 && !NM->Building; k++)
		{
			Have[k] += NM->Usage == Kind[k] ? CT->UnitAmount[u] : 0;
		}
	}
	sprintf( Text, "guns: %d depots, %d ready; mortars %d of %d, howitzers %d of %d, cannons %d of %d; available %d%d%d; %d soldiers",
		Depots, Ready, Have[0], GunsWanted( CT, SupMortID, Men ), Have[1], GunsWanted( CT, MortiraID, Men ),
		Have[2], GunsWanted( CT, PushkaID, Men ), Open[0], Open[1], Open[2], Men );
}

//Research kept the depots busy for half an hour, and there was no mortar.
//While most of the guns are missing, they cast and research by turns.
bool AIE_GunsFirst( City* CT, OneObject* Depot )
{
	if (!AIG_Active( byte( CT->NI ) ) || CannonState == 1 || CT->Difficulty == 0 || !IsDepot( Depot->newMons )
		|| CT->Nat->NFarms <= CT->Nat->NGidot + 1 || !( ( tmtmt / 3000 ) & 1 ))
	{
		return false;
	}
	const int Men = Soldiers( CT );
	const int Want = GunsWanted( CT, SupMortID, Men );
	int Have = 0;
	for (int u = 0; u < CT->Nat->NMon && u < 2048; u++)
	{
		NewMonster* NM = CT->Nat->Mon[u]->newMons;
		Have += !NM->Building && NM->Usage == SupMortID ? CT->UnitAmount[u] : 0;
	}
	static word Nothing[2048];
	return Men >= 40 && Have * 2 < Want && ChooseGun( CT, Depot->NIndex, Men, Nothing ) >= 0;
}

//Work for the depots, those of the forward base first
static void Artillery( City* CT )
{
	int NI = CT->NI;
	Nation* NT = CT->Nat;
	const int Men = Soldiers( CT );
	if (CannonState == 1 || Men < 40 || NT->NFarms <= NT->NGidot + 1)
	{
		return;
	}
	static word InWork[2048];
	memset( InWork, 0, sizeof( InWork ) );
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int Pass = 0; Pass < 3; Pass++)
	{//0: what is in work already, 1: the forward base, 2: the others
		for (int i = 0; i < NU; i++)
		{
			OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
			if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->NewBuilding || !OB->Ready || !IsDepot( OB->newMons ))
			{
				continue;
			}
			if (Pass == 0)
			{
				for (Order1* O = OB->LocalOrder; O; O = O->NextOrder)
				{
					if (O->DoLink == &ProduceObjLink && O->info.Produce.ObjIndex < 2048)
					{
						InWork[O->info.Produce.ObjIndex]++;
					}
				}
				continue;
			}
			const bool Front = AIO_Held( byte( NI ) ) && AIO_Near( byte( NI ), OB->RealX >> 12, OB->RealY >> 12 );
			if (OB->LocalOrder || Front != ( Pass == 1 ))
			{
				continue;
			}
			int G = ChooseGun( CT, OB->NIndex, Men, InWork );
			if (G >= 0)
			{
				OB->Produce( word( G ) );
				InWork[G] += OB->LocalOrder ? 1 : 0;
			}
		}
	}
}

//The first depot as soon as there is an army, a second one for a large one
static void Depots( City* CT )
{
	if (CannonState == 1 || NPeasants[CT->NI] < 60 || Soldiers( CT ) < 40)
	{
		return;
	}
	Nation* NT = CT->Nat;
	int Depot = -1;
	int Have = 0;
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		if (NT->Mon[u]->newMons->Building && IsDepot( NT->Mon[u]->newMons ))
		{
			Have += CT->UnitAmount[u];
			Depot = BuiltByPeasants( CT, word( u ) ) && !NT->Mon[u]->ManualDisable ? u : Depot;
		}
	}
	if (Depot < 0)
	{
		return;
	}
	if (!Have)
	{
		Require( CT, word( Depot ), 0 );
	}
	else if (Have < 2 && NPeasants[CT->NI] >= 150 && NT->Mon[Depot]->Enabled && CostPercent( byte( CT->NI ), word( Depot ) ) <= 20)
	{
		CT->BuildNow( word( Depot ) );
	}
}

void AIE_Urgent( City* CT )
{
	int NI = CT->NI;
	NewStore( CT );
	Towers( CT );
	if (CT->Difficulty)
	{
		Depots( CT );
	}
	if (NPeasants[NI] >= 60 || ( NPeasants[NI] >= 12 && XRESRC( NI, GoldID ) > 50000 ))
	{//Without a market one empty stock stops everything. A new town with the
		//treasure of the old one needs it first of all.
		Nation* NT = CT->Nat;
		int Market = -1;
		bool Have = false;
		for (int u = 0; u < NT->NMon && u < 2048; u++)
		{
			if (NT->Mon[u]->newMons->Building && NT->Mon[u]->newMons->Rinok)
			{
				Have = Have || CT->UnitAmount[u];
				Market = BuiltByPeasants( CT, word( u ) ) ? u : Market;
			}
		}
		if (!Have && Market >= 0)
		{
			Require( CT, word( Market ), 0 );
		}
	}
	const bool Overseas = AIG_Overseas( byte( NI ) );
	if (!Overseas && !AID_NavalMode( byte( NI ) ))
	{
		return;
	}
	if (NPeasants[NI] < 15)
	{
		return;
	}
	int Port = FindUnit( CT, true, false );
	if (Port < 0)
	{
		return;
	}
	if (!Require( CT, word( Port ), 0 ))
	{
		return;
	}
	//Ferries need the same buildings as warships: blacksmith, artillery depot
	int Ferry = FindUnit( CT, false, true );
	if (Ferry >= 0 && !CT->Nat->Mon[Ferry]->Enabled && CT->UnitAmount[Ferry] == 0)
	{
		Require( CT, word( Ferry ), 0 );
	}
	if (CT->Difficulty && NPeasants[NI] >= 40)
	{
		NavalResearch( CT );
	}
	Shipyards( CT, Ferry, Overseas ? AIG_FerriesWanted( CT ) : 0 );
	const int Ports = NPeasants[NI] > 150 && CT->Difficulty ? 3 : ( NPeasants[NI] > 50 ? 2 : 1 );
	if (CT->UnitAmount[Port] < Ports && CostPercent( byte( NI ), word( Port ) ) <= 40)
	{
		CT->BuildNow( word( Port ) );
	}
}

//-------------------------------------------------------------------------//
//                              Everything busy                            //
//-------------------------------------------------------------------------//

//Best soldier this building can train for at most Budget percent of a stock
static int ChooseSoldier( City* CT, word Building, int Budget, int MinMix = 50 )
{
	Nation* NT = CT->Nat;
	int Best = -1;
	int BestScore = 0;
	for (int j = 0; j < NT->PACount[Building]; j++)
	{
		word u = NT->PAble[Building][j];
		GeneralObject* GO = NT->Mon[u];
		if (!GO->Enabled || !AID_IsArmyUnit( GO ))
		{
			continue;
		}
		int C = AIG_ClassOf( GO->newMons );
		if (C < 0 || GO->newMons->Officer || GO->newMons->Baraban)
		{
			continue;
		}
		if (CostPercent( CT->NI, u ) > Budget)
		{
			continue;
		}
		int Mix = AIG_Mix( CT, C );
		if (Mix < MinMix)
		{
			continue;
		}
		//Of one kind the tougher one, otherwise what is missing most
		int Score = Mix * 8 + AIG_UnitPower( C, GO->MoreCharacter->Life );
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = u;
		}
	}
	return Best;
}

void AIE_Expand( City* CT )
{
	int NI = CT->NI;
	Nation* NT = CT->Nat;
	const bool Threat = AID_UnderAttack( byte( NI ) );
	const int Hands = NPeasants[NI];
	NProducers[NI] = 0;
	NIdleProducers[NI] = 0;
	if (CT->Difficulty == 0 || NT->GoldBunt)
	{//Easy: only what the script wants
		return;
	}

	//How much may a single soldier cost? Little when the army is strong
	//enough, so that the stocks can grow for research and the 18th century.
	const int Ratio = AIG_StrengthPercent( CT );
	int Budget = Ratio > 200 ? 3 : ( Ratio > 130 ? 5 : ( Ratio > 70 ? 9 : 14 ) );
	Budget = Budget * ( 1 + AID_MilitaryFactor( byte( NI ) ) ) / 2;
	if (Threat)
	{
		Budget = Budget < 20 ? 20 : Budget;
	}
	else if (( Ratio > 130 && ( XRESRC( NI, FoodID ) < 10000 || XRESRC( NI, GoldID ) < 3000 || XRESRC( NI, IronID ) < 2000 ) )
		|| ( Ratio > 100 && tmtmt % 4000 < 1500 ))
	{//Strong enough for now: save for research and the 18th century
		Budget = 0;
	}
	if (!( ( tmtmt >> 3 ) & 15 ))
	{//One cycle for upgrades: a busy building does not offer them
		Budget = 0;
	}
	const bool Rich = XRESRC( NI, GoldID ) > 100000 && XRESRC( NI, FoodID ) > 20000;
	if (Hands < ( Rich ? 10 : 40 ) && !Threat)
	{//First the economy, unless the treasury is full
		Budget = 0;
	}
	if (XRESRC( NI, FoodID ) < 1500 && !Threat)
	{//An army that starves is worth nothing
		Budget = 0;
	}
	const bool Full = AIB_ArmyFull( CT );
	if (Full)
	{//Holds back (AiBalance.cpp)
		Budget = 0;
	}
	static const int MaxHands[4] = { 100, 180, 240, 300 };
	int Limit = MaxHands[CT->Difficulty > 3 ? 3 : CT->Difficulty] * AIB_Level( byte( NI ) ) / 100;
	Limit = Limit < 60 ? 60 : ( Limit > 400 ? 400 : Limit );
	const bool Room = NT->NFarms > NT->NGidot + 1;
	//Barracks at the forward base come first: they get the last places in the
	//houses, and money also while the others have to save
	const bool Front = AIO_Trains( byte( NI ) );
	const bool HomeRoom = !Front || NT->NFarms > NT->NGidot + 40;
	const int FrontBudget = Full || XRESRC( NI, FoodID ) < 1500 || !( ( tmtmt >> 3 ) & 15 ) ? 0 : ( Budget > 25 ? Budget : 25 );

	static short Chosen[2048];      //soldier per kind of building; -2 = not decided
	static word Busy[2048];
	static word Total[2048];
	int NKinds = NT->NMon < 2048 ? NT->NMon : 2048;
	for (int u = 0; u < NKinds; u++)
	{
		Chosen[u] = -2;
		Busy[u] = 0;
		Total[u] = 0;
	}

	int Coming = 0;                 //peasants in training
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->NewBuilding || !OB->Ready || OB->NIndex >= NKinds)
		{
			continue;
		}
		word B = OB->NIndex;
		if (!NT->PACount[B])
		{
			continue;
		}
		const bool Town = OB->newMons->Usage == CenterID;
		if (!Town && !AID_IsArmyProducer( NT, B ))
		{
			continue;
		}
		NProducers[NI]++;
		Total[B]++;
		if (!OB->LocalOrder && Room)
		{
			if (Town)
			{
				word P = NT->UID_PEASANT;
				//Not more hands than work
				if (Hands + Coming < Limit && Unemployed[NI] < 8 && NT->Mon[P]->Enabled
					&& CostPercent( byte( NI ), P ) <= ( Hands < 60 ? 60 : 20 ))
				{
					OB->Produce( P );
				}
			}
			else if (Front && AIO_Near( byte( NI ), OB->RealX >> 12, OB->RealY >> 12 ))
			{
				int S = FrontBudget ? ChooseSoldier( CT, B, FrontBudget, 0 ) : -1;
				if (S >= 0)
				{
					OB->Produce( word( S ) );
				}
			}
			else if (Budget && HomeRoom)
			{
				if (Chosen[B] == -2 || ( Chosen[B] >= 0 && CostPercent( byte( NI ), word( Chosen[B] ) ) > Budget ))
				{
					Chosen[B] = short( ChooseSoldier( CT, B, Budget ) );
				}
				if (Chosen[B] >= 0)
				{
					OB->Produce( word( Chosen[B] ) );
				}
			}
		}
		if (OB->LocalOrder)
		{
			Busy[B]++;
			Coming += Town ? 1 : 0;
		}
		else
		{
			NIdleProducers[NI]++;
		}
	}

	//Guns are few and depend on the number of soldiers: also while no more
	//soldiers are trained
	if (( Hands >= 40 || Threat ) && XRESRC( NI, FoodID ) >= 1500 && ( ( tmtmt >> 3 ) & 3 ) == 1)
	{
		Artillery( CT );
	}

	//All of a kind are busy and there is plenty left: one more of them
	if (Hands < 40 || ( ( tmtmt >> 3 ) & 7 ))
	{
		return;
	}
	for (int u = 0; u < NKinds; u++)
	{
		if (!Total[u] || Busy[u] < Total[u] || CT->UnitAmount[u] > Total[u])
		{//none, one is idle, or one is being built
			continue;
		}
		const bool Town = NT->Mon[u]->newMons->Usage == CenterID;
		int Max = Town ? 1 + Hands / 40 : 2 + Hands / 40;
		if (Town ? Hands >= Limit : Ratio > 200)
		{
			continue;
		}
		Max = Max > 7 ? 7 : Max;
		if (Total[u] < Max && NT->Mon[u]->Enabled && BuiltByPeasants( CT, word( u ) )
			&& CostPercent( byte( NI ), word( u ) ) <= ( Town ? 45 : 35 ))
		{
			CT->BuildNow( word( u ) );
		}
	}
}

void AIE_Report( City* CT, char* Text )
{
	int NI = CT->NI;
	sprintf( Text, "economy: %d peasants, %d without work; building sites %d; producers %d, idle %d; room %d of %d; food %d wood %d stone %d gold %d iron %d coal %d",
		NPeasants[NI], Unemployed[NI], int( CT->NConstructions ), NProducers[NI], NIdleProducers[NI],
		int( CT->Nat->NGidot ), int( CT->Nat->NFarms ),
		XRESRC( NI, FoodID ), XRESRC( NI, TreeID ), XRESRC( NI, StoneID ), XRESRC( NI, GoldID ), XRESRC( NI, IronID ), XRESRC( NI, CoalID ) );
}

void AIE_ReportNavy( City* CT, char* Text )
{
	int NI = CT->NI;
	Nation* NT = CT->Nat;
	int Ports = 0;
	int Ferries = 0;
	int Ships[5] = { 0, 0, 0, 0, 0 }; //frigates, of the line, galleys, yachts, xebecs
	for (int u = 0; u < NT->NMon && u < 2048; u++)
	{
		NewMonster* NM = NT->Mon[u]->newMons;
		int N = CT->UnitAmount[u];
		if (NM->Building)
		{
			Ports += NM->Usage == PortID ? N : 0;
		}
		else if (NM->LockType)
		{
			Ferries += NM->Transport ? N : 0;
			switch (NM->Usage)
			{
			case FregatID: Ships[0] += N; break;
			case LinkorID: Ships[1] += N; break;
			case GaleraID: Ships[2] += N; break;
			case IaxtaID: Ships[3] += N; break;
			case ShebekaID: Ships[4] += N; break;
			}
		}
	}
	sprintf( Text, "navy: %d ports, %d frigates, %d ships of the line, %d galleys, %d yachts, %d xebecs, %d ferries; force %d, enemy %d; coast threatened %d; towers %d of %d",
		Ports, Ships[0], Ships[1], Ships[2], Ships[3], Ships[4], Ferries, AIE_FleetForce( CT ), EnemyFleet( NI ),
		AID_NavalThreat( byte( NI ) ) ? 1 : 0, CountTowers( CT ), MaxTowers( CT ) );
}
