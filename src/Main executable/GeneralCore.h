//The "general": military leadership of a computer player, decision part.
//
//Platform independent: no Windows, no engine headers, integers only (the game
//is a lockstep simulation, every machine must come to the same result). The
//engine side is AiGeneral.cpp; tools/general_core_test.cpp fights small
//simulated battles against this code.
//
//Positions are in army map cells (256 pixels). "Power" is a common scale for
//the fighting strength of units, see AIG_UnitPower().

#ifndef GENERAL_CORE_H
#define GENERAL_CORE_H

//Some game headers leave #pragma pack(1) on; see the note in LlmCore.h
#pragma pack(push, 8)

#define AIG_MAXARMIES 128
#define AIG_MAXSPOTS  1024
#define AIG_MAXMEMORY 24
#define AIG_MAXOPS    8

enum AigClass
{
	AIG_MELEE = 0,  //pikemen, swordsmen
	AIG_SHOOT,      //musketeers, archers
	AIG_GREN,       //grenadiers: infantry that destroys buildings
	AIG_LIGHTCAV,
	AIG_HEAVYCAV,
	AIG_DRAGOON,    //mounted shooters
	AIG_ART,        //cannons, mortars
	AIG_NCLASSES,
	AIG_NOFIGHT = -1
};

enum AigState
{
	AIG_GATHER = 0, //go to the rally point, merge, wait
	AIG_ATTACK,
	AIG_DEFEND,
	AIG_RETREAT
};

//Everything of the enemy in one map square of 2x2 cells
struct AigSpot
{
	int X, Y;       //cells: position of the most valuable object
	int Power;      //units that can fight, without towers
	int Towers;     //power of towers
	int Value;      //what it is worth to take this place
	int Nation;     //owner of the most valuable object
	int Human;      //owner is a human player
	int Building;   //there is a building (not only units)
};

struct AigArmy
{
	int Id;         //slot, 0..AIG_MAXARMIES-1
	int X, Y;       //cells
	int Units;
	int Power;
	int Class[AIG_NCLASSES];
};

//What an army shall do now
struct AigOrder
{
	int State;
	int X, Y;       //cells
	int MergeInto;  //army id to join, or -1
};

struct AigMemory
{
	int X, Y;
	int Power;      //enemy strength that beat us there
	int Tick;
};

//How an operation ended
enum AigResult
{
	AIG_TAKEN = 1,  //nothing left there
	AIG_BEATEN,
	AIG_GAVEUP,     //took too long, or nothing could be done there
	AIG_TURNED,     //turned back, the enemy had become too strong
	AIG_BASELOST    //a forward base was lost
};

struct AigOp
{
	int Tick;       //when it ended
	int X, Y;
	int Sent, Left; //own strength at the beginning and at the end
	int Result;
};

struct AigArmyState
{
	int State;
	int X, Y;
	int StartPower; //when the attack started
	int Since;      //tick of the last change of state
	int Quiet;      //thinks without an enemy at the target
	int Stuck;      //thinks at the target in which nothing changed
	int SeenEnemy;  //strengths at the last think, for Stuck
	int SeenOwn;
};

//Persistent state of one computer player
struct AigBrain
{
	int LastThink;
	int WaitSince;  //the army at the rally point is ready since; -1 = is not
	int WaitFront;  //the same for the army at the forward base
	int SiteWish;   //1 = wants a forward base for an attack on SiteX, SiteY
	int SiteX, SiteY;
	int Launches;
	int Retreats;
	AigArmyState Army[AIG_MAXARMIES];
	AigMemory Memory[AIG_MAXMEMORY];
	AigOp Ops[AIG_MAXOPS]; //the latest operations, a ring
	int NOps;       //all of them
	int Won, Lost;  //places taken, armies beaten
	int PlanTick;   //the campaign plan PlanFails belongs to
	int PlanFails;  //armies beaten at the place of the plan
};

//Travel distance in cells between two places, or -1 if there is no way
typedef int AigDistance( int x1, int y1, int x2, int y2, void* User );

struct AigInput
{
	int Tick;
	int Peace;           //nobody may attack yet
	int Difficulty;      //0 easy .. 3 very hard
	int RallyX, RallyY;
	int HomeX, HomeY;    //centre of the town
	//Optional wishes (LLM adviser); 0 = the general decides alone
	int Stance;          //1 = stay home, 2 = attack early
	int TargetNation;    //preferred enemy, or -1
	int SizeFactor;      //1..4: gather more before marching
	//Campaign plan: the place to strike next. It only makes this place more
	//attractive; whether an attack can succeed is judged as always.
	int PlanTick;        //when it was made, 0 = no plan
	int PlanX, PlanY;
	int Diversion;       //1 = tie the enemy down: early, small, and break off soon

	//Everything of the enemy is behind closed walls: the wall to breach,
	//at a place that can be reached. Used if WallX >= 0.
	int WallX, WallY;

	//Forward base: the armies there are led by a call of their own, with
	//the base as RallyX/Y and HomeX/Y and Front = 1
	int Front;
	int Hold;            //gather, merge and defend, but start no attack
	int MayBase;         //a base can be set up: distant targets get one first

	const AigSpot* Spots;
	int NSpots;
	const AigArmy* Armies;
	int NArmies;
	const int* OwnX;     //places of the own buildings
	const int* OwnY;
	int NOwn;

	AigDistance* Distance;
	void* User;
	void ( *Log )( const char* Text, void* User ); //may be null
};

#pragma pack(pop)

void AIG_ResetBrain( AigBrain* B );
//A slot is used for a new army: forget what the old one did
void AIG_NewArmy( AigBrain* B, int Id, int Tick );
//Strength of one unit
int AIG_UnitPower( int Class, int Life );
int AIG_TowerPower();
//Decides for all armies; Out[i] belongs to In.Armies[i]
void AIG_Think( AigBrain* B, const AigInput& In, AigOrder* Out );

//Troops that landed on a foreign coast. There is no way back and no rally
//point: they collect for a moment, then take one place after the other.
//Out[i].State is GATHER (stay) or ATTACK, MergeInto as in AIG_Think.
void AIG_ThinkAway( AigBrain* B, const AigInput& In, AigOrder* Out );

//A place on the coast where troops can land
struct AigCoast
{
	int X, Y;       //cells
	int Free;       //can be used now
};
//Best place to land for an army of this strength, or -1. NearX/NearY >= 0:
//others of the same operation land there, stay within Reach cells of them.
//B (may be null): places where we were beaten count as defended.
int AIG_ChooseCoast( const AigInput& In, const AigBrain* B, const AigCoast* C, int N, int Power, int NearX, int NearY, int Reach );
//Notes the end of an operation
void AIG_AddOp( AigBrain* B, int x, int y, int Sent, int Left, int Result, int Tick );
//We were beaten here by this strength
void AIG_RememberPlace( AigBrain* B, int x, int y, int Power, int Tick );

//Waves against human players: after a large attack all computer players
//together leave them alone for a while, then the next one comes.
enum { AIG_CALM = 0, AIG_WAVE, AIG_PAUSE };
struct AigTruce
{
	int State;
	int Since;      //tick when the state began
	int Quiet;      //nobody has attacked since, or -1
	int Last;       //attackers at the last step
	int Total;      //attackers of this wave, all together
	int Length;     //of the running pause in ticks
};
//Attackers: soldiers of all computer players on the attack against humans.
//Pause: ticks between two waves, 0 = no pauses. True: the state has changed.
bool AIG_TruceStep( AigTruce* T, int Tick, int Attackers, int Pause );
//Ticks until the next wave may start, 0 = no pause
int AIG_TruceLeft( const AigTruce* T, int Tick );

//Strength of the computer players (AiBalance.cpp), all in percent
#define AIG_LEVEL_MIN 50    //of the slider
#define AIG_LEVEL_MAX 150
#define AIG_ARMY_FREE 2000  //an army of this strength (about 150 men) is always allowed
//Strength of the human side compared to the computer's side
int AIG_ComparePercent( int Human, int Own );
//Adjustment that fits this comparison: 40 .. 130, 100 if they are about equal
int AIG_AdaptGoal( int Percent );
//One step towards it. Now: 0 = not known yet
int AIG_AdaptStep( int Now, int Goal );
//Level in effect: 30 .. 160
int AIG_Level( int Slider, int Adjustment );
//Own army in percent of the strongest enemy's from which on nobody is
//trained any more; for levels below 100
int AIG_ArmyLimit( int Level );
//Length of the pauses between the waves
int AIG_PausePercent( int Level );

int AIG_Dist( int dx, int dy );
//Enemy strength around a place
int AIG_PowerNear( const AigInput& In, int x, int y, int r, bool WithTowers );
int AIG_MemoryAt( const AigBrain* B, int x, int y, int Tick );

//How much a unit of class Me prefers to attack an enemy of class Him:
//distances are multiplied by this / 8, so less than 8 = preferred
int AIG_TargetWeight( int Me, int Him );

//Composition of the own army: how much this class is wanted, given what we
//have and what the enemies have. 100 = as it should be, more = too few of
//them, less = too many. Own/Enemy: units per class.
int AIG_MixPercent( int Class, const int* Own, const int* Enemy );

#endif
