//The "general": military leadership of a computer player, engine side.
//See AiGeneral.cpp.

#ifndef AI_GENERAL_H
#define AI_GENERAL_H

#include "GeneralCore.h"

class City;
class AI_Army;
class NewMonster;
class Brigade;

//Does the general lead the armies of this nation? (random map, computer player)
bool AIG_Active( byte NI );
//Forgets where the ships of the computer players are stuck (Motion.cpp)
void AIG_ResetShips();
//May computer players unite on their own? (ai_general.cfg)
bool AIG_MayUnite();
//New game or loaded game
void AIG_Reset( byte NI );
//This computer player has new friends or has lost some
void AIG_NewSides( byte NI );
//Landings, raids and the fleet rest until the next wave
bool AIG_Rests( byte NI );
//Once per AI cycle of the city, before armies are formed
void AIG_City( City* CT );
//A new army took this slot
void AIG_ArmyCreated( City* CT, int Id );
//May a raid of light cavalry start now?
bool AIG_RaidDue( City* CT );
void AIG_RaidStarted( City* CT );

//One step of an army. Returns false if the general does not lead it
//(settlers on another island): then the old army logic is used.
bool AIG_ArmyStep( AI_Army* ARM );
//Is this army led by the general right now?
bool AIG_Leads( AI_Army* ARM );
//Retreating armies do not stop to fight
bool AIG_NoFight( AI_Army* ARM );
//The general has changed his mind since the army got its marching order
bool AIG_OrderChanged( AI_Army* ARM );

//Class of a unit type for the general, or AIG_NOFIGHT
int AIG_ClassOf( NewMonster* NM );

class Nation;
//Adjusts the script's wish for a unit towards a mixed army that fits the
//enemy. Called from AID_AdjustUnitWish for army units.
void AIG_UnitWish( Nation* NT, word NIndex, int* Max, int* CostPercent, int* Probability );

//How much a class is wanted, see AIG_MixPercent
int AIG_Mix( City* CT, int Class );
//Fighting strength of all own soldiers
int AIG_ArmyPower( City* CT );
//Own fighting strength in percent of the strongest enemy's
int AIG_StrengthPercent( City* CT );
int AIG_CellsBetween( int x1, int y1, int x2, int y2, void* );
//Ground area at a cell of 256 pixels, or -1
int AIG_TopAt( int x, int y );
//Is there a way on foot between two ground areas?
bool AIG_Linked( int Top1, int Top2 );
//The nearest enemy building that can be reached from here: distance in cells
//(at least 1), or -1
int AIG_NearestEnemy( byte NI, int x, int y, int* ex, int* ey );
//A place for a forward base on the way to tx,ty: as near as is safe
bool AIG_FindSite( City* CT, int fx, int fy, int tx, int ty, int* x, int* y );
//We were beaten here
void AIG_Defeat( byte NI, int x, int y, int Power );
//Cells to the nearest enemy building, tower or troop, at most 99
int AIG_Safety( byte NI, int x, int y );
//The town has a new centre (AiRefuge.cpp)
void AIG_Moved( byte NI );
//Strength of enemy soldiers around a cell of 256 pixels
int AIG_EnemyPowerNear( byte NI, int x, int y, int r );

//--- Beyond the sea ---
//No enemy can be reached on foot
bool AIG_Overseas( byte NI );
int AIG_FerriesWanted( City* CT );
//A soldier who shall go on board now, or null
class OneObject;
OneObject* AIG_NextPassenger( City* CT );
//Is the operation still being prepared? Then the ferries wait for passengers.
bool AIG_Embarking( City* CT );
//Landing place (index into COSTPL) for a ferry with these many on board
//and waiting for so many ticks. The longer it waits, the more it dares.
int AIG_LandingPlace( City* CT, OneObject* Ferry, int Waited );
//A ferry could not get to this place: not there again for a while
void AIG_BadBeach( City* CT, int Place, OneObject* Ferry, int Phase );
bool AIG_IsBadBeach( City* CT, int Place );
//Can a ship sail from one place to the other? Both in cells of 64 pixels.
bool AIG_SeaWay( int x1, int y1, int x2, int y2 );
void AIG_ResetFerries( byte NI );
//Brigade.cpp: soldiers on the way over the sea, squadrons without an order
//get one, and a line for the log
int AIG_MenAtSea( City* CT );
int AIG_MenOnBoard( City* CT );  //and those who wait in the port
void AIG_TurnFerries( City* CT ); //the landing place has changed
void AIG_FleetCare( City* CT );
void AIG_FleetReport( City* CT, char* Text );
void AIG_FerryReport( City* CT, char* Text );
//Water area at or next to a place (units of 64 pixels), or -1
int AIG_WaterAreaAt( int x, int y );
//Shall the loaded ferries put to sea now? Loaded, All: ferries at the own
//coast; Men: on board; Waited: ticks since this one is full
bool AIG_WaveSails( City* CT, int Loaded, int All, int Men, int Waited );
//--- For the LLM adviser ---
struct LlmNation;
//Places this computer player could attack, and how the last attacks ended.
//Does not change anything in the game.
void AIG_PlanOptions( byte NI, LlmNation* Out );
//0 attacks are possible, 1 a wave is running, 2 pause (minutes left)
int AIG_Phase( int* Minutes );

//Pause between two waves against the human players. The home water of the
//fleet while it lasts, otherwise -1.
int AIG_FleetHome( City* CT );
//Is this group still on the way home? Then it does not stop to fight.
bool AIG_FleetReturns( City* CT, int Area );
//Water area this group of warships shall go to, or -1
int AIG_FleetGoal( City* CT, Brigade* BR );
//Soldiers who are not where the army at home gathers: to the settlers
void AIG_SortUnits( City* CT );
//Have the troops on the beach waited long enough for each other?
bool AIG_LandedReady( City* CT );
void AIG_Note( byte NI, const char* Text );

//Implemented in Megapolis.cpp, next to the army code they belong to
void AIG_MergeArmies( City* CT, int Dst, int Src );
void AIG_FormationSendTo( AI_Army* ARM, int x, int y, int dirx, int diry );
void AIG_Fight( AI_Army* ARM );
bool AIG_InBattle( AI_Army* ARM );
//Does the army follow the ordinary battle order (not a raid or a landing)?
bool AIG_HasBattleOrder( AI_Army* ARM );

#endif
