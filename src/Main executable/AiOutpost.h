//Forward base of a computer player: towers and barracks next to the enemy.
//See AiOutpost.cpp.

#ifndef AI_OUTPOST_H
#define AI_OUTPOST_H

class City;
class OneObject;

//New game or loaded game
void AIO_Reset( byte NI );

//Sets up a base at this place (cells of 256 pixels). Sea: the troops come by
//ferry, bx,by is the beach.
void AIO_Plan( City* CT, int x, int y, bool Sea, int bx, int by );
//No base for this long
void AIO_Pause( byte NI, int Ticks );
bool AIO_MayPlan( byte NI );

bool AIO_Active( byte NI );     //there is one, or troops are on the way
bool AIO_Sea( byte NI );
bool AIO_Held( byte NI );       //our soldiers are there
//A stable or barracks stands there
bool AIO_Trains( byte NI );
bool AIO_Ready( byte NI );      //has a tower and trains soldiers
int AIO_Age( byte NI );         //ticks since the soldiers came, 0 = not yet
bool AIO_Place( byte NI, int* x, int* y );
bool AIO_Beach( byte NI, int* x, int* y );
//Does this place (cells of 256 pixels) belong to the base?
bool AIO_Near( byte NI, int x, int y );
int AIO_Towers( byte NI );

//Once after loading: is there a base already?
void AIO_Find( City* CT );
//Every think of the general. Own: strength of the own soldiers at the base.
void AIO_Step( City* CT, int Own );
//The plan makes no sense now; the men choose another place
void AIO_Cancel( City* CT, const char* Why );
//After a change of alliances; true: the planned landing place was dropped
bool AIO_NewSides( City* CT );

//Peasants who build the base. They have no brigade, so nobody else gives
//them orders.
bool AIO_IsPioneer( OneObject* OB );
//The next peasant to go on board, or null
OneObject* AIO_NextPioneer( City* CT );
void AIO_Release( City* CT, OneObject* OB );

//One line for ai_general.log
void AIO_Report( City* CT, char* Text );

#endif
