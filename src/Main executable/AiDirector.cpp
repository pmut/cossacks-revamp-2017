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
//The second half of this file is an optional bridge to an external program
//(tools/llm_bridge) that lets a large language model choose the directives.
//
//SYNCHRONIZATION. The directives are part of the simulated game state. They
//are changed ONLY by game command 97 (CmdAiDirective), which travels through
//the normal command buffer like every player order, so it is recorded in
//replays and sent to all players in a network game. The bridge itself only
//reads game state and files and emits such commands; it never writes to the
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
static const int AID_MaxValue[AID_COUNT] = { 4, 2, 7, 4 };

void AID_Reset( byte NI )
{
	if (NI < 8)
	{
		for (int i = 0; i < AID_COUNT; i++)
		{
			AI_Directive[NI][i] = 0;
		}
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
	AI_Directive[NI][Param] = Value;
}

//Are the directives in effect for this nation? Missions and campaigns keep
//their original behaviour, and so does the 'Easy' computer player.
static bool AID_Active( byte NI )
{
	if (NI > 6 || SCENINF.hLib)
	{
		return false;
	}
	return NATIONS[NI].AI_Enabled && CITY[NI].Difficulty > 0;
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
bool AID_DefenceStage( byte NI, bool ScriptValue )
{
	if (!AID_Active( NI ))
	{
		return ScriptValue;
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
//           Local part: bridge to an external adviser program             //
//-------------------------------------------------------------------------//
//Not synchronized. Runs only on a machine where the file llm_bridge.on
//exists in the game folder, and never while a replay is played.
//
//  llm_state.json   written by the game every few seconds
//  llm_orders.txt   written by the adviser:
//                       session <number from llm_state.json>
//                       <seq> <nation> <directive> <value>
//                       ...
//Every order line is applied once, in ascending <seq> order.

void CmdAiDirective( byte NI, byte Param, int Value );

static const char* kBridgeSwitchFile = "llm_bridge.on";
static const char* kBridgeStateFile = "llm_state.json";
static const char* kBridgeStateTmpFile = "llm_state.tmp";
static const char* kBridgeOrdersFile = "llm_orders.txt";

//Real time between two exchanges, in ms
static const DWORD kBridgePeriod = 3000;
//Not more orders than this are taken from the file at once
static const int kBridgeMaxOrders = 16;

static DWORD BridgeLastTime = 0;
static int BridgeLastTmtmt = -1;
static DWORD BridgeSession = 0;
static int BridgeLastSeq = 0;

static const char* AID_Names[AID_COUNT] = { "military", "stance", "target", "armysize" };

static void AiBridge_WriteNation( FILE* F, byte NI, bool First )
{
	int Peasants = 0;
	int Infantry = 0;
	int Cavalry = 0;
	int Artillery = 0;
	int Ships = 0;
	int Buildings = 0;
	int Towers = 0;
	int ArmyProducers = 0;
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

	//What this nation's side knows about enemy armies near it
	int EnemyArmies = 0;
	int EnemyArmyUnits = 0;
	int EnemyNearTown = 0;
	EnemyInfo* EIN = GNFO.EINF[NI];
	if (EIN)
	{
		ArmyInfo* AINF = EIN->GAINF.AINF;
		EnemyArmies = EIN->GAINF.NArmy;
		for (int i = 0; i < EnemyArmies; i++)
		{
			EnemyArmyUnits += AINF[i].N;
			if (cx >= 0)
			{
				int ax = ( int( AINF[i].MinX ) + int( AINF[i].MaxX ) ) >> 1;
				int ay = ( int( AINF[i].MinY ) + int( AINF[i].MaxY ) ) >> 1;
				if (Norma( ax - cx, ay - cy ) < 12)
				{
					EnemyNearTown += AINF[i].N;
				}
			}
		}
	}

	fprintf( F, "%s\n    {\"nation\": %d, \"computer\": %s, \"team_mask\": %d, \"difficulty\": %d,\n",
		First ? "" : ",", int( NI ), NT->AI_Enabled ? "true" : "false", int( NT->NMask ), int( CITY[NI].Difficulty ) );
	fprintf( F, "     \"resources\": {\"wood\": %d, \"gold\": %d, \"stone\": %d, \"food\": %d, \"iron\": %d, \"coal\": %d},\n",
		XRESRC( NI, TreeID ), XRESRC( NI, GoldID ), XRESRC( NI, StoneID ),
		XRESRC( NI, FoodID ), XRESRC( NI, IronID ), XRESRC( NI, CoalID ) );
	fprintf( F, "     \"units\": {\"peasants\": %d, \"infantry\": %d, \"cavalry\": %d, \"artillery\": %d, \"ships\": %d},\n",
		Peasants, Infantry, Cavalry, Artillery, Ships );
	fprintf( F, "     \"buildings\": {\"total\": %d, \"towers\": %d, \"barracks_and_stables\": %d, \"market\": %s},\n",
		Buildings, Towers, ArmyProducers, Market ? "true" : "false" );
	fprintf( F, "     \"town\": {\"x\": %d, \"y\": %d},\n", cx, cy );
	fprintf( F, "     \"enemy_armies\": {\"count\": %d, \"units\": %d, \"units_near_town\": %d},\n",
		EnemyArmies, EnemyArmyUnits, EnemyNearTown );
	fprintf( F, "     \"directives\": {" );
	for (int i = 0; i < AID_COUNT; i++)
	{
		fprintf( F, "%s\"%s\": %d", i ? ", " : "", AID_Names[i], AI_Directive[NI][i] );
	}
	fprintf( F, "}}" );
}

static void AiBridge_WriteState()
{
	FILE* F = fopen( kBridgeStateTmpFile, "w" );
	if (!F)
	{
		return;
	}

	fprintf( F, "{\n  \"format\": 1,\n  \"session\": %u,\n  \"tick\": %d,\n  \"paused\": %s,\n  \"peace_time_left\": %d,\n  \"mission\": %s,\n  \"last_seq\": %d,\n  \"nations\": [",
		(unsigned int) BridgeSession, tmtmt, NOPAUSE ? "false" : "true", PeaceTimeLeft,
		SCENINF.hLib ? "true" : "false", BridgeLastSeq );

	bool First = true;
	for (int i = 0; i < 7; i++)
	{
		if (NtNUnits[i] > 0)
		{
			AiBridge_WriteNation( F, i, First );
			First = false;
		}
	}
	fprintf( F, "\n  ]\n}\n" );
	fclose( F );

	//Replace the old state in one step, so the adviser never reads half a file
	MoveFileEx( kBridgeStateTmpFile, kBridgeStateFile, MOVEFILE_REPLACE_EXISTING );
}

static void AiBridge_ReadOrders()
{
	FILE* F = fopen( kBridgeOrdersFile, "r" );
	if (!F)
	{
		return;
	}

	char Line[128];
	bool SessionOk = false;
	int Taken = 0;
	while (Taken < kBridgeMaxOrders && fgets( Line, sizeof( Line ), F ))
	{
		unsigned int Session;
		int Seq, NI, Param, Value;
		if (1 == sscanf( Line, "session %u", &Session ))
		{
			SessionOk = ( Session == (unsigned int) BridgeSession );
			continue;
		}
		if (!SessionOk)
		{//Orders for another game
			continue;
		}
		if (4 == sscanf( Line, "%d %d %d %d", &Seq, &NI, &Param, &Value ))
		{
			if (Seq > BridgeLastSeq && NI >= 0 && NI < 7 && Param >= 0 && Param < AID_COUNT
				&& Value >= 0 && Value <= AID_MaxValue[Param] && NATIONS[NI].AI_Enabled)
			{
				CmdAiDirective( byte( NI ), byte( Param ), Value );
				BridgeLastSeq = Seq;
				Taken++;
			}
		}
	}
	fclose( F );
}

//Called once per frame from PostDrawGameProcess(), outside the simulation
void AiBridge_Process()
{
	if (PlayGameMode)
	{//Replays already contain the recorded directive commands
		return;
	}

	DWORD Now = GetTickCount();
	if (Now - BridgeLastTime < kBridgePeriod)
	{
		return;
	}
	BridgeLastTime = Now;

	if (INVALID_FILE_ATTRIBUTES == GetFileAttributes( kBridgeSwitchFile ))
	{//Bridge is switched off
		BridgeLastTmtmt = -1;
		return;
	}

	if (BridgeLastTmtmt < 0 || tmtmt < BridgeLastTmtmt)
	{//First call, or the game clock went back: a new game was started or loaded
		BridgeSession = Now ? Now : 1;
		BridgeLastSeq = 0;
	}
	BridgeLastTmtmt = tmtmt;

	AiBridge_ReadOrders();
	AiBridge_WriteState();
}
