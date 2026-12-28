//Economy of a computer player: no idle hands, several things at once.
//See AiEconomy.cpp.

#ifndef AI_ECONOMY_H
#define AI_ECONOMY_H

class City;
class OneObject;

//New game or loaded game
void AIE_Reset( byte NI );

//Job of a peasant in one of the brigades for food, wood or stone. Returns
//the brigade he has to move to, or -1.
int AIE_Worker( OneObject* OB, City* CT, byte ResID );
//Finds peasants without work, wherever they got stuck, and gives them some
void AIE_Peasants( City* CT );

//May this building be started now? (sites at the same time, failed attempts)
bool AIE_MayBuild( City* CT, word NIndex );
void AIE_BuildFailed( City* CT, word NIndex );
//A place for a port: exact position. Searches on with every call.
bool AIE_FindPortPlace( City* CT, word NIndex, int* x, int* y );
//More houses are needed soon
bool AIE_NeedFarm( City* CT );

//Before the wishes of the nation script: what must not wait
void AIE_Urgent( City* CT );
//After them: work for everything that still stands idle
void AIE_Expand( City* CT );

//One line for ai_general.log
void AIE_Report( City* CT, char* Text );

#endif
