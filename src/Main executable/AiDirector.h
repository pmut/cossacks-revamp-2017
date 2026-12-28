//AI director: per-nation directives for computer players and the optional
//bridge to an external adviser. See AiDirector.cpp and docs/.

#ifndef AI_DIRECTOR_H
#define AI_DIRECTOR_H

//Directive indices. The numbers are part of the llm_orders.txt format and of
//game command 97, do not reorder.
#define AID_MILITARY 0 //0=automatic, 1=as scripted, 2..4=pushed x2..x4
#define AID_STANCE   1 //0=as scripted, 1=defend the town, 2=attack
#define AID_TARGET   2 //0=nearest enemy, 1..7=prefer nation (value-1)
#define AID_ARMYSIZE 3 //0,1=normal, 2..4=armies gather x2..x4 units before marching
//The campaign plan of the LLM adviser, see AID_Plan
#define AID_PLACE    4 //0=no plan, 1 + x + y * 1024: cell of 256 pixels to strike next
#define AID_ROLE     5 //0=main attack, 1=diversion
#define AID_FOCUS    6 //0=balanced, 1=infantry, 2=cavalry, 3=siege, 4=fleet
#define AID_ALLY     7 //nation+1: propose an alliance now; goes back to 0 at once
#define AID_COUNT    8

extern int AI_Directive[8][AID_COUNT];

void AID_Reset( byte NI );
void AID_ResetAll();
void DoCmdAiDirective( byte NI, byte Param, int Value );

int AID_MilitaryFactor( byte NI );
class GeneralObject;
bool AID_IsArmyUnit( GeneralObject* GO );
bool AID_IsArmyProducer( Nation* NT, word NIndex );
void AID_AdjustUnitWish( Nation* NT, word NIndex, int* Max, int* CostPercent, int* Probability );
void AID_AdjustUpgradeWish( Nation* NT, int* CostPercent, int* Probability );
bool AID_DefenceStage( byte NI, bool ScriptValue );
int AID_ArmySizeFactor( byte NI );
int AID_PreferredEnemy( byte NI );
//The plan in effect: tick when it was made (0 = none), place and role
int AID_Plan( byte NI, int* x, int* y, bool* Diversion );
//What to train more of (AID_FOCUS), 0 when the plan is old
int AID_Focus( byte NI );
//For the logs of this machine: "with adviser", "without adviser" or ""
const char* AID_AdviceText( byte NI );
bool AID_GetTownCenter( byte NI, int* x, int* y );
int AID_EnemyNearTown( byte NI );
bool AID_UnderAttack( byte NI );
int AID_BuildingsLostRecently( byte NI );
bool AID_NavalMode( byte NI );
//Enemy warships at the coast, or a sizeable enemy fleet
bool AID_NavalThreat( byte NI );
//The stance directive. "Defend" counts only while there are enemy soldiers
//near the town: against ships it does not help to stay at home.
int AID_Stance( byte NI );
class City;
int AID_NavalProgramme( City* CT, int NPR );

void AiBridge_Process();
bool AiBridge_HudText( char* Buf, int Len );

#endif
