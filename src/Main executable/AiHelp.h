//A player calls for help and his allied computer players send soldiers.
//See AiHelp.cpp.

#ifndef AI_HELP_H
#define AI_HELP_H

class City;

enum AihAnswer
{
	AIH_READY = 0,
	AIH_NO_ALLY,        //no computer player is his friend
	AIH_PEACE,          //nobody can attack yet
	AIH_WAIT            //has just called
};

//New game or loaded game
void AIH_Reset( byte NI );

//--- For the dialog, without effect on the game ---
int AIH_MayCall( byte By );
//What does this computer player do for him? 0 nothing, 1 gathers troops,
//2 soldiers are there or on the way (Units)
int AIH_Status( byte NI, byte For, int* Units );

//Executes the call (game command 98, kind 2)
void AIH_Call( byte By );

//Every think of the general. HomePower: strength of the armies that wait at home;
//There: units that belong to the help; Arrived: those who are at the place
void AIH_Step( City* CT, int HomePower, int There, int Arrived );
bool AIH_Active( byte NI );
//The place to protect, in cells of 256 pixels
bool AIH_Place( byte NI, int* x, int* y );
bool AIH_Sea( byte NI );            //over the sea
//More soldiers wanted there?
bool AIH_Wanted( byte NI );
//The ferries sail to this beach now
bool AIH_Beach( byte NI, int* x, int* y );
//Buildings of the friend, in cells. Returns their number.
int AIH_Buildings( byte NI, int* OX, int* OY, int Max );
//So many soldiers set out
void AIH_Sent( byte NI, int Units );

//One line for ai_general.log, empty if there is nothing to say
void AIH_Report( City* CT, char* Text );

#endif
