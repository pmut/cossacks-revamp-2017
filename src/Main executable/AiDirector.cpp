//=========================================================================//
//                           AI director                                   //
//=========================================================================//
//The nation scripts (AI\*.dll) are fixed build lists. They never look at the
//enemy and they keep the same production limits whether the nation is poor or
//swimming in resources. The AI director puts a small set of "directives" per
//computer player between the scripts and the engine:
//
//  MILITARY  how hard the engine pushes the military wishes of the script
//  STANCE    normal / defend the town / attack
//  TARGET    preferred enemy nation
//  ARMYSIZE  how many units an army gathers before it marches
//
//Without any outside help the directives stay on their defaults, where only
//MILITARY acts by a fixed rule (see AID_MilitaryFactor).
//
//The second half of this file links the directives to the optional built-in
//LLM adviser (LlmSettings.cpp), which lets a language model choose them.
//
//SYNCHRONIZATION. The directives are part of the simulated game state. They
//are changed ONLY by game command 97 (CmdAiDirective), which travels through
//the normal command buffer like every player order, so it is recorded in
//replays and sent to all players in a network game. The adviser itself only
//reads game state and emits such commands; it never writes to the
//simulation directly.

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
#include <time.h>
#include "Nucl.h"

#include "Megapolis.h"
#include <assert.h>
#include <math.h>
#include "NewMon.h"
#include "StrategyResearch.h"
#include "Safety.h"
#include "ActiveScenary.h"
#include "EinfoClass.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiAlliance.h"
#include "AiBalance.h"
#include "AiOutpost.h"
#include "LlmSettings.h"

extern City CITY[8];
extern int tmtmt;
extern int PeaceTimeLeft;
extern byte PlayGameMode;
extern bool NOPAUSE;

//-------------------------------------------------------------------------//
//                    Synchronized part: the directives                    //
//-------------------------------------------------------------------------//

//Beware: synchronization critical! Written only by AID_Reset* and
//DoCmdAiDirective.
int AI_Directive[8][AID_COUNT];

//Highest allowed value of every directive
static const int AID_MaxValue[AID_COUNT] = { 4, 2, 7, 4, 1023 * 1025 + 1, 1, 4, 7 };

//A plan is forgotten after this time if no new one comes (about 25 minutes)
static const int kAID_PlanTicks = 87500;
static int AID_PlanTick[8];
static int AID_FocusTick[8];

static void AID_ResetThreat( byte NI );

//New game or loaded game: every machine starts from the same state
void AID_Reset( byte NI )
{
	if (NI < 8)
	{
		for (int i = 0; i < AID_COUNT; i++)
		{
			AI_Directive[NI][i] = 0;
		}
		AID_PlanTick[NI] = 0;
		AID_FocusTick[NI] = 0;
		AID_ResetThreat( NI );
		AIG_Reset( NI );
		AIA_Reset( NI );
		AIB_Reset();
	}
}

void AID_ResetAll()
{
	for (int i = 0; i < 8; i++)
	{
		AID_Reset( i );
	}
}

//Executes game command 97. Called only from ExecuteBuffer().
void DoCmdAiDirective( byte NI, byte Param, int Value )
{
	if (Param == AID_STRENGTH)
	{//For all computer players together
		AIB_Command( Value );
		return;
	}
	if (NI > 6 || Param >= AID_COUNT)
	{
		return;
	}
	if (!NATIONS[NI].AI_Enabled)
	{//Human players are never steered
		return;
	}
	if (Value < 0)
	{
		Value = 0;
	}
	if (Value > AID_MaxValue[Param])
	{
		Value = AID_MaxValue[Param];
	}
	if (Param == AID_ALLY)
	{//Not a state, but something to do now
		if (Value)
		{
			AIA_Propose( NI, byte( Value - 1 ) );
		}
		return;
	}
	AI_Directive[NI][Param] = Value;
	if (Param == AID_PLACE)
	{
		AID_PlanTick[NI] = Value ? ( tmtmt ? tmtmt : 1 ) : 0;
	}
	if (Param == AID_FOCUS)
	{
		AID_FocusTick[NI] = tmtmt ? tmtmt : 1;
	}
}

int AID_Plan( byte NI, int* x, int* y, bool* Diversion )
{
	if (NI > 6 || !AI_Directive[NI][AID_PLACE] || !AID_PlanTick[NI]
		|| tmtmt < AID_PlanTick[NI] || tmtmt - AID_PlanTick[NI] > kAID_PlanTicks)
	{
		return 0;
	}
	const int P = AI_Directive[NI][AID_PLACE] - 1;
	*x = P & 1023;
	*y = P >> 10;
	*Diversion = AI_Directive[NI][AID_ROLE] == 1;
	return AID_PlanTick[NI];
}

int AID_Focus( byte NI )
{
	return NI <= 6 && AID_FocusTick[NI] && tmtmt >= AID_FocusTick[NI] && tmtmt - AID_FocusTick[NI] <= kAID_PlanTicks
		? AI_Directive[NI][AID_FOCUS] : 0;
}

//Are the directives in effect for this nation? Missions and campaigns keep
//their original behaviour. On 'Easy' only what the LLM adviser sets
//explicitly has an effect; the automatic rule stays off there.
static bool AID_Active( byte NI )
{
	if (NI > 6 || SCENINF.hLib)
	{
		return false;
	}
	return NATIONS[NI].AI_Enabled != 0;
}

//-------------------- Threat to the town (synchronized) --------------------
//A computer player is "under attack" while enemy units stand near its town,
//or for a while after it lost a building (a mine shot down from a ship, a
//house burnt by raiders, ...). Only game state is used, so every machine in
//a network game comes to the same result. The counters are not saved: after
//loading, every machine starts from zero alike.

static const int kAID_LossTicks = 3000;  //"recently" = this many game ticks
static const int kAID_NearUnits = 8;     //enemy units near the town that count
static const int kAID_NavalTicks = 6000; //naval mode lasts this long after the last sighting
static const int kAID_ShipRange = 12;    //"near a building", in 256-pixel cells
static const int kAID_EnemyFleet = 10;   //enemy ship force that starts naval mode anyway

int GetShipForce( byte Usage );
extern byte CannonState;

//Is an enemy warship within range of one of the nation's buildings?
static bool AID_EnemyShipsAtCoast( byte NI )
{
	Nation* NT = NATIONS + NI;
	int NB = NtNUnits[NI];
	word* Own = NatList[NI];
	for (int e = 0; e < 7; e++)
	{
		if (e == NI || ( NATIONS[e].NMask & NT->NMask ))
		{
			continue;
		}
		int NE = NtNUnits[e];
		word* EU = NatList[e];
		for (int i = 0; i < NE; i++)
		{
			word SID = EU[i];
			if (SID == 0xFFFF)
			{
				continue;
			}
			OneObject* SH = Group[SID];
			if (!SH || SH->NNUM != e || SH->Sdoxlo || !SH->newMons->LockType
				|| GetShipForce( SH->newMons->Usage ) <= 0)
			{
				continue;
			}
			int sx = SH->RealX >> 12;
			int sy = SH->RealY >> 12;
			for (int j = 0; j < NB; j++)
			{
				word BID = Own[j];
				if (BID == 0xFFFF)
				{
					continue;
				}
				OneObject* OB = Group[BID];
				if (OB && OB->NNUM == NI && OB->NewBuilding && !OB->Sdoxlo
					&& Norma( ( OB->RealX >> 12 ) - sx, ( OB->RealY >> 12 ) - sy ) < kAID_ShipRange)
				{
					return true;
				}
			}
		}
	}
	return false;
}

static int AID_LastBuildings[8];
static int AID_LossTick[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static int AID_LostRecently[8];
static bool AID_Threat[8];               //result of the last AID_UpdateThreat
static int AID_LastUpdate[8];
static int AID_NavalTick[8] = { -1, -1, -1, -1, -1, -1, -1, -1 }; //last enemy warship near a building

static void AID_ResetThreat( byte NI )
{
	AID_LastBuildings[NI] = 0;
	AID_LossTick[NI] = -1;
	AID_LostRecently[NI] = 0;
	AID_Threat[NI] = false;
	AID_LastUpdate[NI] = 0;
	AID_NavalTick[NI] = -1;
}

static int AID_CountBuildings( byte NI )
{
	int Count = 0;
	int N = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < N; i++)
	{
		word MID = Units[i];
		if (MID == 0xFFFF)
		{
			continue;
		}
		OneObject* OB = Group[MID];
		//Not OB->Ready: that is false during research, and every upgrade
		//counted as a lost building ("under attack")
		if (OB && OB->NNUM == NI && OB->NewBuilding && !OB->Sdoxlo
			&& OB->Stage >= OB->Ref.General->MoreCharacter->ProduceStages)
		{
			Count++;
		}
	}
	return Count;
}

//Enemy units in armies near the town, as far as this side knows them
int AID_EnemyNearTown( byte NI )
{
	int cx, cy;
	if (NI > 6 || !AID_GetTownCenter( NI, &cx, &cy ))
	{
		return 0;
	}
	int Near = 0;
	EnemyInfo* EIN = GNFO.EINF[NI];
	if (EIN)
	{
		ArmyInfo* AINF = EIN->GAINF.AINF;
		for (int i = 0; i < EIN->GAINF.NArmy; i++)
		{
			int ax = ( int( AINF[i].MinX ) + int( AINF[i].MaxX ) ) >> 1;
			int ay = ( int( AINF[i].MinY ) + int( AINF[i].MaxY ) ) >> 1;
			if (Norma( ax - cx, ay - cy ) < 12)
			{
				//Units, not AINF[i].N: that is a sum of FORCE values
				Near += AINF[i].NSword + AINF[i].NStrel + AINF[i].NCaval + AINF[i].NPush + AINF[i].NMort;
			}
		}
	}
	return Near;
}

//Updates the loss counters; called once per AI cycle of the nation
static void AID_UpdateThreat( byte NI )
{
	if (NI > 6)
	{
		return;
	}
	if (AID_LossTick[NI] > tmtmt || tmtmt < AID_LastUpdate[NI])
	{//The game clock went back: a new or loaded game
		AID_LossTick[NI] = -1;
		AID_LastBuildings[NI] = 0;
		AID_LostRecently[NI] = 0;
	}
	AID_LastUpdate[NI] = tmtmt;
	int Now = AID_CountBuildings( NI );
	if (Now < AID_LastBuildings[NI])
	{
		AID_LostRecently[NI] += AID_LastBuildings[NI] - Now;
		AID_LossTick[NI] = tmtmt;
	}
	AID_LastBuildings[NI] = Now;
	if (AID_LossTick[NI] >= 0 && tmtmt - AID_LossTick[NI] > kAID_LossTicks)
	{
		AID_LossTick[NI] = -1;
		AID_LostRecently[NI] = 0;
	}
	AID_Threat[NI] = AID_LossTick[NI] >= 0 || AID_EnemyNearTown( NI ) >= kAID_NearUnits;

	//Naval mode: enemy warships at the coast, or a sizeable enemy fleet
	if (AID_EnemyShipsAtCoast( NI ))
	{
		AID_NavalTick[NI] = tmtmt;
	}
	if (AID_NavalTick[NI] >= 0 && tmtmt - AID_NavalTick[NI] > kAID_NavalTicks)
	{
		AID_NavalTick[NI] = -1;
	}
}

bool AID_NavalThreat( byte NI )
{
	if (NI > 6)
	{
		return false;
	}
	EnemyInfo* EIN = GNFO.EINF[NI];
	return AID_NavalTick[NI] >= 0 || ( EIN && EIN->ShipsForce >= kAID_EnemyFleet );
}

bool AID_NavalMode( byte NI )
{//Also when every way to the enemy goes over water
	return NI <= 6 && ( AID_NavalThreat( NI ) || AIG_Overseas( NI ) );
}

int AID_Stance( byte NI )
{
	if (NI > 6)
	{
		return 0;
	}
	int S = AI_Directive[NI][AID_STANCE];
	return S == 1 && AID_EnemyNearTown( NI ) < kAID_NearUnits ? 0 : S;
}

//Adds a project to the city's wish list unless it is there already
static int AID_PushProject( City* CT, int NPR, word Prid, bool First )
{
	if (Prid == 0xFFFF || NPR >= 127)
	{
		return NPR;
	}
	for (int k = 0; k < NPR; k++)
	{
		if (CT->BestProj[k] == Prid)
		{
			return NPR;
		}
	}
	if (First)
	{
		memmove( CT->BestProj + 1, CT->BestProj, NPR * sizeof( CT->BestProj[0] ) );
		CT->BestProj[0] = Prid;
	}
	else
	{
		CT->BestProj[NPR] = Prid;
	}
	return NPR + 1;
}

//Naval programme of a computer player under attack from the sea (or facing
//a sizeable enemy fleet). Called after the nation script made its wishes,
//before the projects are started (City::ProcessCreation). Adds: a port with
//priority over all other buildings, warships, port research, coast towers
//and artillery. Only projects that are possible and affordable right now
//are on offer (Prop[]); the cost limits keep the economy alive.
int AID_NavalProgramme( City* CT, int NPR )
{
	byte NI = CT->NI;
	if (!AID_Active( NI ) || !AID_NavalMode( NI ))
	{
		return NPR;
	}
	Nation* NT = CT->Nat;
	CT->AI_WATER_BATTLE = 1;

	int PortUID = -1;
	int TowerUID = -1;
	for (int u = 0; u < NT->NMon; u++)
	{
		NewMonster* NM = NT->Mon[u]->newMons;
		if (NM->Building && NM->Usage == PortID && ( PortUID < 0 || CT->PRPIndex[u] != 0xFFFF ))
		{
			PortUID = u;
		}
		if (NM->Building && NM->Usage == TowerID && ( TowerUID < 0 || CT->PRPIndex[u] != 0xFFFF ))
		{
			TowerUID = u;
		}
	}

	//Only because the enemy lives on another island, or is the coast attacked?
	const bool AtSea = AID_NavalThreat( NI );
	//Ports, ships and towers of the general's nations: AIE_Urgent
	const bool Economy = AIG_Active( NI ) && CT->Difficulty;

	//1. A port, first of all, and a second one later
	//(for the general's nations AIE_Urgent does it)
	if (!AIG_Active( NI ) && PortUID >= 0 && CT->UnitAmount[PortUID] < 2 && !CT->PresentProject)
	{
		word prid = CT->PRPIndex[PortUID];
		if (prid != 0xFFFF && ( CT->UnitAmount[PortUID] == 0 || CT->Prop[prid].Percent <= 50 ))
		{
			NPR = AID_PushProject( CT, NPR, prid, true );
		}
	}

	if (PortUID >= 0 && CT->UnitAmount[PortUID] > 0)
	{
		//2. Warships from the port
		for (int k = 0; k < NT->PACount[PortUID] && !Economy; k++)
		{
			word u = NT->PAble[PortUID][k];
			NewMonster* NM = NT->Mon[u]->newMons;
			if (!NM->LockType || NM->Transport || NM->Usage == FisherID || GetShipForce( NM->Usage ) <= 0)
			{
				continue;
			}
			word prid = CT->PRPIndex[u];
			if (prid != 0xFFFF && CT->UnitAmount[u] < ( AtSea ? 10 : 6 ) && CT->Prop[prid].Percent <= ( AtSea ? 60 : 30 ))
			{
				NPR = AID_PushProject( CT, NPR, prid, false );
			}
		}
		//3. Research offered by the port (not fishing)
		GeneralObject* GO = NT->Mon[PortUID];
		for (int i = 0; i < GO->NUpgrades; i++)
		{
			word up = GO->Upg[i];
			if (NT->UPGRADE[up]->CtgUpgrade == 16)
			{
				continue;
			}
			word prid = CT->UPGIndex[up];
			if (prid != 0xFFFF && CT->Prop[prid].Percent <= 50)
			{
				NPR = AID_PushProject( CT, NPR, prid, false );
			}
		}
	}

	//4. Towers and artillery against landings and ships
	if (CannonState != 1 && AtSea)
	{
		if (TowerUID >= 0 && !Economy && CT->UnitAmount[TowerUID] < 10 && !CT->PresentProject)
		{
			word prid = CT->PRPIndex[TowerUID];
			if (prid != 0xFFFF && CT->Prop[prid].Percent <= 60)
			{
				NPR = AID_PushProject( CT, NPR, prid, false );
			}
		}
		for (int u = 0; u < NT->NMon; u++)
		{
			NewMonster* NM = NT->Mon[u]->newMons;
			if (NM->Building || NM->LockType || !( NM->Usage == PushkaID || NM->Usage == MortiraID ))
			{
				continue;
			}
			word prid = CT->PRPIndex[u];
			if (prid != 0xFFFF && CT->UnitAmount[u] < 6 && CT->Prop[prid].Percent <= 60)
			{
				NPR = AID_PushProject( CT, NPR, prid, false );
			}
		}
	}
	return NPR;
}

int AID_BuildingsLostRecently( byte NI )
{
	return NI <= 6 ? AID_LostRecently[NI] : 0;
}

//Cheap: the value of the last AI cycle of the nation
bool AID_UnderAttack( byte NI )
{
	return NI <= 6 && AID_Threat[NI];
}

//Multiplier (1..4) for the military wishes of the nation script.
//Directive 0 = automatic: the richer the nation, the harder it is pushed.
int AID_MilitaryFactor( byte NI )
{
	if (!AID_Active( NI ))
	{
		return 1;
	}

	int Value = AI_Directive[NI][AID_MILITARY];
	if (Value > 0)
	{
		return Value;
	}
	if (CITY[NI].Difficulty == 0)
	{//Easy: no automatic push
		return 1;
	}
	if (AID_UnderAttack( NI ))
	{//Automatic: rebuild the army while the town is attacked
		return 3;
	}

	//Automatic: the smallest of the six stocks decides
	int MinStock = XRESRC( NI, TreeID );
	int Res[5] = { GoldID, StoneID, FoodID, IronID, CoalID };
	for (int i = 0; i < 5; i++)
	{
		int Stock = XRESRC( NI, Res[i] );
		if (Stock < MinStock)
		{
			MinStock = Stock;
		}
	}
	if (MinStock >= 100000)
	{
		return 4;
	}
	if (MinStock >= 40000)
	{
		return 3;
	}
	if (MinStock >= 15000)
	{
		return 2;
	}
	return 1;
}

//Mercenaries only cost gold and keep costing it. Pushing them harder can
//empty the treasury and start a mutiny, so they are left to the script.
static bool AID_IsMercenary( GeneralObject* GO )
{
	return GO->MonsterID && strstr( GO->MonsterID, "DIP" );
}

//Is this unit type a land army unit the director may push?
bool AID_IsArmyUnit( GeneralObject* GO )
{
	NewMonster* NM = GO->newMons;
	if (NM->Building || NM->Peasant || NM->LockType || NM->Artilery)
	{
		return false;
	}
	return !AID_IsMercenary( GO );
}

//Is this building type a barracks/stable, i.e. does it produce army units?
bool AID_IsArmyProducer( Nation* NT, word NIndex )
{
	GeneralObject* GO = NT->Mon[NIndex];
	if (!GO->newMons->Building)
	{
		return false;
	}
	int N = NT->PACount[NIndex];
	bool Army = false;
	for (int i = 0; i < N; i++)
	{
		GeneralObject* PGO = NT->Mon[NT->PAble[NIndex][i]];
		if (PGO->newMons->Peasant || AID_IsMercenary( PGO ))
		{//Town centre, diplomatic centre
			return false;
		}
		if (AID_IsArmyUnit( PGO ))
		{
			Army = true;
		}
	}
	return Army;
}

//Adjusts the arguments of the script call TryUnit(). Called from TryUnit().
void AID_AdjustUnitWish( Nation* NT, word NIndex, int* Max, int* CostPercent, int* Probability )
{
	//The general wants a mixed army that fits the enemy
	AIG_UnitWish( NT, NIndex, Max, CostPercent, Probability );

	int Factor = AID_MilitaryFactor( NT->NNUM );
	if (Factor <= 1)
	{
		return;
	}

	GeneralObject* GO = NT->Mon[NIndex];
	if (AID_IsArmyUnit( GO ))
	{
		//Spend a bigger share of the stock and try more often
		if (*CostPercent < 100)
		{
			*CostPercent *= Factor;
			if (*CostPercent > 100)
			{
				*CostPercent = 100;
			}
		}
		*Probability *= Factor;
		if (*Probability > 100)
		{
			*Probability = 100;
		}
	}
	else
	{
		if (AID_IsArmyProducer( NT, NIndex ))
		{
			//The scripts stop at one or two barracks and stables, which
			//caps the army output however rich the nation is
			*Max += Factor - 1;
		}
	}
}

//Adjusts the arguments of the script call TryUpgrade().
void AID_AdjustUpgradeWish( Nation* NT, int* CostPercent, int* Probability )
{
	int Factor = AID_MilitaryFactor( NT->NNUM );
	if (Factor <= 1)
	{
		return;
	}
	if (*CostPercent < 100)
	{
		*CostPercent *= Factor;
		if (*CostPercent > 100)
		{
			*CostPercent = 100;
		}
	}
	*Probability *= Factor;
	if (*Probability > 100)
	{
		*Probability = 100;
	}
}

//Stance override. Returns the value DefenceStage should have.
//Called once per AI cycle of the nation (Megapolis.cpp).
bool AID_DefenceStage( byte NI, bool ScriptValue )
{
	if (!AID_Active( NI ))
	{
		return ScriptValue;
	}
	AID_UpdateThreat( NI );
	if (AID_UnderAttack( NI ))
	{//Safety net: a town under attack defends itself, whatever the stance.
		//Before, stance 2 (attack) switched defence off even then.
		return true;
	}
	switch (AI_Directive[NI][AID_STANCE])
	{
	case 1:
		return true;
	case 2:
		return false;
	}
	return ScriptValue;
}

//Multiplier for the minimal size of a new army
int AID_ArmySizeFactor( byte NI )
{
	if (!AID_Active( NI ))
	{
		return 1;
	}
	int Value = AI_Directive[NI][AID_ARMYSIZE];
	if (Value < 1)
	{
		Value = 1;
	}
	return Value;
}

//Preferred enemy nation, or -1. Only a living enemy counts.
int AID_PreferredEnemy( byte NI )
{
	if (!AID_Active( NI ))
	{
		return -1;
	}
	int Target = AI_Directive[NI][AID_TARGET] - 1;
	if (Target < 0 || Target > 6 || Target == NI)
	{
		return -1;
	}
	if (NATIONS[Target].NMask & NATIONS[NI].NMask)
	{//An ally
		return -1;
	}
	if (NtNUnits[Target] <= 0)
	{
		return -1;
	}
	return Target;
}

//Centre of the buildings of a nation in army map cells (pixel>>8).
//Works for human players too, who have no City centre.
bool AID_GetTownCenter( byte NI, int* x, int* y )
{
	int N = NtNUnits[NI];
	word* Units = NatList[NI];
	int sx = 0;
	int sy = 0;
	int nb = 0;
	for (int i = 0; i < N; i++)
	{
		word MID = Units[i];
		if (MID != 0xFFFF)
		{
			OneObject* OB = Group[MID];
			if (OB && OB->NNUM == NI && OB->NewBuilding && !OB->Sdoxlo)
			{
				sx += OB->RealX >> 12;
				sy += OB->RealY >> 12;
				nb++;
			}
		}
	}
	if (!nb)
	{
		return false;
	}
	*x = sx / nb;
	*y = sy / nb;
	return true;
}

//-------------------------------------------------------------------------//
//              Local part: link to the built-in LLM adviser               //
//-------------------------------------------------------------------------//
//Not synchronized. Runs only on a machine where the adviser is switched on
//(Options -> AI Adviser), and never while a replay is played. Every few
//seconds the state of all nations is handed to the adviser's background
//thread (LlmSettings.cpp), and its latest decisions are turned into game
//commands. The thread itself never touches the game.

void CmdAiDirective( byte NI, byte Param, int Value );

//Comparison: only every second computer player gets the adviser
static bool AiBridge_Advised( int NI )
{
	const int Mode = LLMSET.Enabled;
	if (!Mode || !NATIONS[NI].AI_Enabled)
	{
		return false;
	}
	if (Mode == 1)
	{
		return true;
	}
	int K = 0;
	for (int i = 0; i < NI; i++)
	{//Also those who are dead by now, so that nobody changes sides
		K += NATIONS[i].AI_Enabled && NATIONS[i].ThereWasUnit;
	}
	return ( K & 1 ) == ( Mode == 3 ? 1 : 0 );
}

const char* AID_AdviceText( byte NI )
{
	return !LLMSET.Enabled || PlayGameMode ? "" : ( AiBridge_Advised( NI ) ? "with adviser" : "without adviser" );
}

//Real time between two exchanges, in ms
static const DWORD kBridgePeriod = 3000;

static DWORD BridgeLastTime = 0;
static int BridgeLastTmtmt = -1;
static unsigned int BridgeSession = 0;
static int BridgeChanges = 0; //directives changed by the model in this game

static void AiBridge_CollectNation( byte NI, LlmNation* Out )
{
	int Peasants = 0;
	int Infantry = 0;
	int Cavalry = 0;
	int Artillery = 0;
	int Ships = 0;
	int Buildings = 0;
	int Towers = 0;
	int ArmyProducers = 0;
	int Power = 0;
	int Fleet = 0;
	int Ferries = 0;
	bool Market = false;

	Nation* NT = NATIONS + NI;
	int N = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < N; i++)
	{
		word MID = Units[i];
		if (MID == 0xFFFF)
		{
			continue;
		}
		OneObject* OB = Group[MID];
		if (!OB || OB->NNUM != NI || OB->Sdoxlo)
		{
			continue;
		}
		NewMonster* NM = OB->newMons;
		Power += NM->Building ? 0 : AIG_UnitPower( AIG_ClassOf( NM ), OB->MaxLife );
		if (NM->Building)
		{
			if (NM->Usage == TowerID)
			{
				Towers++;
			}
			else
			{
				Buildings++;
			}
			if (OB->Ready)
			{
				if (NM->Rinok)
				{
					Market = true;
				}
				if (AID_IsArmyProducer( NT, OB->NIndex ))
				{
					ArmyProducers++;
				}
			}
		}
		else if (NM->Peasant)
		{
			Peasants++;
		}
		else if (NM->LockType)
		{
			Ships++;
			Ferries += NM->Transport ? 1 : 0;
			Fleet += NM->Transport ? 0 : GetShipForce( NM->Usage ) * 10;
		}
		else if (NM->Artilery)
		{
			Artillery++;
		}
		else if (NM->Usage == FastHorseID || NM->Usage == HardHorceID || NM->Usage == HorseStrelokID)
		{
			Cavalry++;
		}
		else
		{
			Infantry++;
		}
	}

	int cx = -1;
	int cy = -1;
	AID_GetTownCenter( NI, &cx, &cy );

	//What this nation's side knows about enemy armies near its town
	int EnemyNearTown = AID_EnemyNearTown( NI );

	//Enemy ships near the town (they shoot mines and buildings on the coast)
	int EnemyShips = 0;
	if (cx >= 0)
	{
		for (int e = 0; e < 7; e++)
		{
			if (e == NI || ( NATIONS[e].NMask & NT->NMask ))
			{
				continue;
			}
			int NE = NtNUnits[e];
			word* EU = NatList[e];
			for (int i = 0; i < NE; i++)
			{
				word MID = EU[i];
				if (MID == 0xFFFF)
				{
					continue;
				}
				OneObject* OB = Group[MID];
				if (OB && OB->NNUM == e && !OB->Sdoxlo && OB->newMons->LockType
					&& Norma( ( OB->RealX >> 12 ) - cx, ( OB->RealY >> 12 ) - cy ) < 24)
				{
					EnemyShips++;
				}
			}
		}
	}

	memset( Out, 0, sizeof( *Out ) );
	Out->Nation = NI;
	Out->Computer = NT->AI_Enabled != 0;
	Out->TeamMask = NT->NMask;
	Out->Difficulty = CITY[NI].Difficulty;
	Out->Res[0] = XRESRC( NI, TreeID );
	Out->Res[1] = XRESRC( NI, GoldID );
	Out->Res[2] = XRESRC( NI, StoneID );
	Out->Res[3] = XRESRC( NI, FoodID );
	Out->Res[4] = XRESRC( NI, IronID );
	Out->Res[5] = XRESRC( NI, CoalID );
	Out->Units[0] = Peasants;
	Out->Units[1] = Infantry;
	Out->Units[2] = Cavalry;
	Out->Units[3] = Artillery;
	Out->Units[4] = Ships;
	Out->Buildings = Buildings;
	Out->Towers = Towers;
	Out->ArmyProducers = ArmyProducers;
	Out->Market = Market;
	Out->EnemyNearTown = EnemyNearTown;
	Out->EnemyShipsNearTown = EnemyShips;
	Out->BuildingsLost = AID_BuildingsLostRecently( NI );
	Out->UnderAttack = Out->Computer && AID_UnderAttack( NI );
	for (int i = 0; i < AID_COUNT; i++)
	{
		Out->Directive[i] = AI_Directive[NI][i];
	}
	Out->Power = Power;
	Out->Fleet = Fleet;
	Out->Ferries = Ferries;
	Out->Advised = AiBridge_Advised( NI ) ? 1 : 0;
	if (Out->Advised)
	{
		Out->BaseReady = AIO_Ready( NI ) ? 2 : ( AIO_Active( NI ) ? 1 : 0 );
		Out->AllyMask = AIA_PossibleAllies( NI );
		AIG_PlanOptions( NI, Out );
	}
}

//Called once per frame from PostDrawGameProcess(), outside the simulation
void AiBridge_Process()
{
	if (PlayGameMode)
	{//Replays already contain the recorded directive commands
		return;
	}
	AIB_Bridge();

	DWORD Now = GetTickCount();
	if (Now - BridgeLastTime < kBridgePeriod)
	{
		return;
	}
	BridgeLastTime = Now;

	if (!LlmAdvisor_Enabled())
	{
		BridgeLastTmtmt = -1;
		return;
	}

	if (BridgeLastTmtmt < 0 || tmtmt < BridgeLastTmtmt)
	{//First call, or the game clock went back: a new game was started or loaded
		BridgeSession++;
		BridgeChanges = 0;
	}
	BridgeLastTmtmt = tmtmt;

	//Decisions of the model: only what differs from the directives in effect
	LlmDecision D[LLM_MAX_NATIONS];
	int ND = LlmAdvisor_TakeDecisions( BridgeSession, D, LLM_MAX_NATIONS );
	for (int k = 0; k < ND; k++)
	{
		int NI = D[k].Nation;
		if (NI < 0 || NI >= 7 || !NATIONS[NI].AI_Enabled)
		{
			continue;
		}
		for (int p = 0; p < AID_COUNT; p++)
		{
			int Value = D[k].Value[p];
			int Current = AI_Directive[NI][p];
			//The same plan again: it stays in effect for longer
			const bool Again = Value && ( p == AID_PLACE || p == AID_FOCUS );
			if (( Value != Current || Again ) && Value >= 0 && Value <= AID_MaxValue[p])
			{
				CmdAiDirective( byte( NI ), byte( p ), Value );
				BridgeChanges += Value != Current;
			}
		}
	}

	//Who plays without the adviser in a comparison plays without his old plans
	for (int i = 0; i < 7; i++)
	{
		for (int p = 0; p < AID_COUNT && NATIONS[i].AI_Enabled && !AiBridge_Advised( i ); p++)
		{
			if (AI_Directive[i][p])
			{
				CmdAiDirective( byte( i ), byte( p ), 0 );
			}
		}
	}

	//Fresh state for the next question
	LlmState S;
	memset( &S, 0, sizeof( S ) );
	S.PeaceTimeLeft = PeaceTimeLeft;
	S.Tick = tmtmt;
	S.Phase = AIG_Phase( &S.PauseMinutes );
	S.MapSize = msx >> 3;
	for (int i = 0; i < 7 && S.N < LLM_MAX_NATIONS; i++)
	{
		if (NtNUnits[i] > 0)
		{
			AiBridge_CollectNation( i, &S.Nations[S.N++] );
		}
	}
	LlmAdvisor_PostState( S, BridgeSession, SCENINF.hLib != NULL, !NOPAUSE );
}

//Text for the line under the resource bar (Nature.cpp, ShowRMap). Returns
//false when nothing is to be shown: adviser off, replay, or a mission.
bool AiBridge_HudText( char* Buf, int Len )
{
	if (PlayGameMode || !LlmAdvisor_Enabled() || SCENINF.hLib || BridgeLastTmtmt < 0)
	{
		return false;
	}
	LlmStats St;
	LlmAdvisor_GetStats( BridgeSession, &St );

	char Tok[32];
	if (!St.TokensKnown)
	{
		strcpy( Tok, St.Answers || St.Failures ? "tokens: n/a" : "0 tokens" );
	}
	else if (St.Tokens < 1000)
	{
		sprintf( Tok, "%d tokens", int( St.Tokens ) );
	}
	else if (St.Tokens < 1000000)
	{
		sprintf( Tok, "%.1fk tokens", St.Tokens / 1000.0 );
	}
	else
	{
		sprintf( Tok, "%.2fM tokens", St.Tokens / 1000000.0 );
	}
	_snprintf( Buf, Len - 1, "LLM: %d answer%s | %d change%s | %s%s%s",
		St.Answers, St.Answers == 1 ? "" : "s",
		BridgeChanges, BridgeChanges == 1 ? "" : "s",
		Tok,
		St.Busy ? " | asking..." : "",
		!St.Busy && St.LastFailed ? " | error" : "" );
	Buf[Len - 1] = 0;
	return true;
}
