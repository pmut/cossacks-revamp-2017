//Alliances during the game: a human player buys the friendship of a computer
//player, weak computer players unite against a strong enemy. See AiAlliance.cpp.

#ifndef AI_ALLIANCE_H
#define AI_ALLIANCE_H

enum AiaAnswer
{
	AIA_OK = 0,
	AIA_NOT_POSSIBLE,   //nation is dead, a mission, no computer player, ...
	AIA_ALLIED,         //friends already
	AIA_NO_ENEMY,       //nobody would be left to fight
	AIA_TOO_STRONG,     //the alliance would outweigh everybody else
	AIA_TOO_SOON,       //one of them has just changed sides
	AIA_BROKEN,         //he remembers that we left him
	AIA_TOO_POOR
};

struct AiaOffer
{
	int Answer;
	int Price;          //in the chosen resource
	int We, They;       //strength of both sides now
	int Rest;           //strength of the strongest enemy of the alliance
	int Ending;         //minutes until the alliance ends, 0 = no notice given
};

void AIA_Reset( byte NI );
//Without effect on the game, for the dialog
void AIA_Ask( byte NI, byte With, byte Res, AiaOffer* Out );
bool AIA_Friends( byte A, byte B );
bool AIA_Alive( byte NI );
//Strength of all 8 nations: soldiers, ships, towers, peasants, buildings, gold
void AIA_Strengths( int* S );
//Can there be alliances in this game?
bool AIA_Possible();

//Minutes until he leaves his allies, 0 = no notice given
int AIA_Ending( byte NI );
//"computer 3" or "player 1"
void AIA_Name( int NI, char* Out );
//A message for this nation and its friends only, and for the log
void AIA_Tell( int NI, const char* Text );

//Executes game command 98. Kind 0: offer, 1: give notice, 2: call for help
void DoCmdAlliance( byte NI, byte Kind, byte With, byte Res );
//A computer player proposes an alliance (LLM adviser). Computers accept or
//refuse at once, a human player gets an offer at half price for some minutes.
void AIA_Propose( byte NI, byte With );
//Who would it make sense to propose one to? Bit mask, for the adviser.
int AIA_PossibleAllies( byte NI );
//Every AI cycle of a computer player. Auto: they may unite on their own.
void AIA_Step( byte NI );

#endif
