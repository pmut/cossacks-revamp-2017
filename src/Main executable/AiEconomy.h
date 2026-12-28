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
//A place for a tower: at the building that needs one most
bool AIE_FindTowerPlace( City* CT, word NIndex, int* x, int* y );
//Fighting force of the own warships, as GetShipForce counts it
int AIE_FleetForce( City* CT );
//Too many enemy warships about for a crossing?
bool AIE_SeaTooDangerous( City* CT );
//More houses are needed soon
bool AIE_NeedFarm( City* CT );

//Before the wishes of the nation script: what must not wait
void AIE_Urgent( City* CT );
//After them: work for everything that still stands idle
void AIE_Expand( City* CT );

//--- For the forward base (AiOutpost.cpp) ---
enum { AIE_OTHER = -1, AIE_TOWER = 0, AIE_FOOT, AIE_HORSE, AIE_GUNS };
//What this building is good for in a base
int AIE_KindOf( City* CT, word NIndex );
//Best building of this kind that can be paid now, or -1
int AIE_BaseBuilding( City* CT, int Kind );
//Starts it near a cell of 128 pixels, between r0 and r1 cells from there.
//Returns the index of the site, or -1. Nobody is sent to build it.
int AIE_PlaceAt( City* CT, word NIndex, int cx, int cy, int r0, int r1 );

//Building sites where nothing happens although peasants stand there
bool AIE_SiteStalled( OneObject* OB, int Ticks );
int AIE_RestartSite( OneObject* Site );

//One line for ai_general.log
void AIE_Report( City* CT, char* Text );
void AIE_ReportNavy( City* CT, char* Text );

#endif
