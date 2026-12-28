//Flight and a new beginning: what a computer player does when his town
//cannot be saved. See AiRefuge.cpp.

#ifndef AI_REFUGE_H
#define AI_REFUGE_H

class City;
class OneObject;

//New game or loaded game
void AIR_Reset( byte NI );
//Every AI cycle of the city
void AIR_Step( City* CT );

bool AIR_Active( byte NI );     //settlers are on their way or build
//The place of the new town, in cells of 256 pixels
bool AIR_Place( byte NI, int* x, int* y );

//--- The flight goes over the sea ---
bool AIR_Sea( byte NI );
bool AIR_Beach( byte NI, int* x, int* y );
//The next settler to go on board, or null
OneObject* AIR_NextPassenger( City* CT );

//Settlers have no brigade, nobody else gives them orders
bool AIR_IsSettler( OneObject* OB );

//One line for ai_general.log, empty if there is nothing to say
void AIR_Report( City* CT, char* Text );

#endif
