//The "general": military leadership of a computer player, engine side.
//See AiGeneral.cpp.

#ifndef AI_GENERAL_H
#define AI_GENERAL_H

#include "GeneralCore.h"

class City;
class AI_Army;
class NewMonster;

//Does the general lead the armies of this nation? (random map, computer player)
bool AIG_Active( byte NI );
//New game or loaded game
void AIG_Reset( byte NI );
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

//Implemented in Megapolis.cpp, next to the army code they belong to
void AIG_MergeArmies( City* CT, int Dst, int Src );
void AIG_FormationSendTo( AI_Army* ARM, int x, int y, int dirx, int diry );
void AIG_Fight( AI_Army* ARM );
bool AIG_InBattle( AI_Army* ARM );
//Does the army follow the ordinary battle order (not a raid or a landing)?
bool AIG_HasBattleOrder( AI_Army* ARM );

#endif
