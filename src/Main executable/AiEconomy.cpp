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
//                              depends on (market -> port -> ferries)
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
#include "AiEconomy.h"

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
static int WoodGone[8];                 //workers that found no wood / stone
static int StoneGone[8];
static int StoreSearch[8];              //next search for a storehouse place
static int PortRing[8], PortPos[8], PortPass[8], PortWait[8];
static int NPeasants[8], NIdleProducers[8], NProducers[8];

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
		if (OB->Sdoxlo || OB->Hidden || OB->LocalOrder || OB->UnlimitedMotion || OB->InArmy)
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
	//The more hands, the more sites; houses do not count
	int Sites = 0;
	for (int i = 0; i < CT->NConstructions; i++)
	{
		OneObject* OB = CT->Construction[i] != 0xFFFF ? Group[CT->Construction[i]] : NULL;
		if (OB && OB->Serial == CT->ConstructionSN[i] && OB->newMons->Usage != FarmID)
		{
			Sites++;
		}
	}
	int Max = 1 + CT->UnitAmount[CT->Nat->UID_PEASANT] / 15;
	Max = Max > 8 ? 8 : Max;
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

void AIE_Urgent( City* CT )
{
	int NI = CT->NI;
	NewStore( CT );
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
	if (!Overseas)
	{
		return;
	}
	//Nobody can be reached on foot: ferries for the army, and a second port
	int Ferry = FindUnit( CT, false, true );
	if (Ferry < 0)
	{
		return;
	}
	if (!CT->Nat->Mon[Ferry]->Enabled)
	{
		Require( CT, word( Ferry ), 0 );
		return;
	}
	int Want = AIG_FerriesWanted( CT );
	int Have = CT->UnitAmount[Ferry];
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{//Ferries in production
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (OB && OB->NNUM == NI && !OB->Sdoxlo && OB->newMons->Usage == PortID && OB->LocalOrder
			&& OB->CheckAbility( word( Ferry ), true ) > 0)
		{
			Have++;
		}
	}
	for (int i = 0; i < NU && Have < Want; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (OB && OB->NNUM == NI && !OB->Sdoxlo && OB->newMons->Usage == PortID && OB->Ready && !OB->LocalOrder)
		{
			OB->Produce( word( Ferry ) );
			if (OB->LocalOrder)
			{
				Have++;
			}
		}
	}
	if (CT->UnitAmount[Port] < 2 && NPeasants[NI] > 50 && CostPercent( byte( NI ), word( Port ) ) <= 40)
	{
		CT->BuildNow( word( Port ) );
	}
}

//-------------------------------------------------------------------------//
//                              Everything busy                            //
//-------------------------------------------------------------------------//

//Best soldier this building can train for at most Budget percent of a stock
static int ChooseSoldier( City* CT, word Building, int Budget )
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
		if (Mix < 50)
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
	if (Hands < 40 && !Threat)
	{//First the economy
		Budget = 0;
	}
	if (XRESRC( NI, FoodID ) < 1500 && !Threat)
	{//An army that starves is worth nothing
		Budget = 0;
	}
	static const int MaxHands[4] = { 100, 180, 240, 300 };
	const int Limit = MaxHands[CT->Difficulty > 3 ? 3 : CT->Difficulty];
	const bool Room = NT->NFarms > NT->NGidot + 1;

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
			else if (Budget)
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
