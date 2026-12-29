//How strong the computer players are: a slider for the players, and an
//adjustment to how well the human players are doing. See AiBalance.cpp.

#ifndef AI_BALANCE_H
#define AI_BALANCE_H

#include "GeneralCore.h"

class City;

//Not one of the directives of a nation: game command 97 with this number
//sets the strength of all computer players
#define AID_STRENGTH 64

void AIB_Reset();
//Executes game command 97, AID_STRENGTH
void AIB_Command( int Value );
//Every AI cycle of a computer player
void AIB_Step( byte NI );

//--- Synchronized: what the simulation uses ---
//Strength in effect in percent, 100 = normal
int AIB_Level( byte NI );
//Stages a unit needs in training
int AIB_Stages( byte NI, int Stages );
//The army is as large as it shall be for now
bool AIB_ArmyFull( City* CT );
//Pause between two waves in percent of the usual one
int AIB_PausePercent();
void AIB_Report( City* CT, char* Text );

//--- Local: the wish of the player at this machine ---
int AIB_WishLevel();
bool AIB_WishAdapt();
//False in a network game for everybody but the host
bool AIB_MaySet();
void AIB_SetWish( int Level, bool Adapt );
//Writes the wish into ai_general.cfg
void AIB_SaveWish();
//Once per frame, outside the simulation: sends the wish as a game command
void AIB_Bridge();

#endif
