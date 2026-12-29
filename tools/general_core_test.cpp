//Tests of the general's decisions (GeneralCore.cpp) with small simulated
//battles. Needs no game and no Windows.
//
//  g++ -std=c++11 -Wall -I "src/Main executable" tools/general_core_test.cpp "src/Main executable/GeneralCore.cpp" -o general_core_test && ./general_core_test

#include "GeneralCore.h"

#include <stdio.h>
#include <string.h>

static int Failed = 0;
static bool Verbose = false;

static void Check( const char* Name, bool Ok )
{
	printf( "%s  %s\n", Ok ? "ok  " : "FAIL", Name );
	if (!Ok)
	{
		Failed++;
	}
}

//--- A tiny world: enemy places, own armies, linear attrition -------------

struct World
{
	AigSpot Spot[64];
	int NSpot;
	AigArmy Army[AIG_MAXARMIES];
	int NArmy;
	int OwnX[8], OwnY[8];
	int NOwn;
	int Tick;
	int Island;     //x beyond which nothing can be reached; 0 = none
	int Growth;     //units the player trains per think
	int NextId;
	int Lost;       //own power lost
	int Killed;
	int Taken;      //value taken
	int AttacksOn[64];
	AigBrain B;
	AigInput In;
};

static int WorldDist( int x1, int y1, int x2, int y2, void* U )
{
	World* W = (World*) U;
	if (W->Island && ( ( x1 > W->Island ) != ( x2 > W->Island ) ))
	{
		return -1;
	}
	return AIG_Dist( x1 - x2, y1 - y2 );
}

static void WorldLog( const char* T, void* U )
{
	if (Verbose)
	{
		printf( "      %6d %s\n", ( (World*) U )->Tick, T );
	}
}

static void Init( World* W )
{
	memset( W, 0, sizeof( *W ) );
	AIG_ResetBrain( &W->B );
	W->NOwn = 1;
	W->OwnX[0] = 10;
	W->OwnY[0] = 10;
	W->In.RallyX = 16;
	W->In.RallyY = 10;
	W->In.HomeX = 10;
	W->In.HomeY = 10;
	W->In.Difficulty = 2;
	W->In.TargetNation = -1;
	W->In.WallX = -1;
	W->Growth = 2;
	W->NextId = 0;
}

static int AddSpot( World* W, int x, int y, int Power, int Towers, int Value )
{
	AigSpot* S = &W->Spot[W->NSpot];
	S->X = x;
	S->Y = y;
	S->Power = Power;
	S->Towers = Towers;
	S->Value = Value;
	S->Nation = 0;
	S->Human = 1;
	return W->NSpot++;
}

static void AddArmy( World* W, int x, int y, int Units, int Power )
{
	AigArmy* A = &W->Army[W->NArmy++];
	memset( A, 0, sizeof( *A ) );
	A->Id = W->NextId++ % AIG_MAXARMIES;
	A->X = x;
	A->Y = y;
	A->Units = Units;
	A->Power = Power;
	AIG_NewArmy( &W->B, A->Id, W->Tick );
}

static int Step( int From, int To, int Max )
{
	int d = To - From;
	return From + ( d > Max ? Max : ( d < -Max ? -Max : d ) );
}

static void Run( World* W, int Thinks )
{
	for (int t = 0; t < Thinks; t++)
	{
		W->Tick += 64;
		if (W->Growth && t % 10 == 0 && W->NArmy < 100)
		{
			AddArmy( W, 10, 10, W->Growth * 10, W->Growth * 10 * 12 );
		}
		W->In.Tick = W->Tick;
		W->In.Spots = W->Spot;
		W->In.NSpots = W->NSpot;
		W->In.Armies = W->Army;
		W->In.NArmies = W->NArmy;
		W->In.OwnX = W->OwnX;
		W->In.OwnY = W->OwnY;
		W->In.NOwn = W->NOwn;
		W->In.Distance = &WorldDist;
		W->In.User = W;
		W->In.Log = &WorldLog;
		int Before = W->B.Launches;
		AigOrder O[AIG_MAXARMIES];
		AIG_Think( &W->B, W->In, O );
		if (W->B.Launches > Before)
		{
			for (int i = 0; i < W->NArmy; i++)
			{
				if (O[i].State == AIG_ATTACK && W->B.Army[W->Army[i].Id].Since == W->Tick)
				{
					for (int k = 0; k < W->NSpot; k++)
					{
						if (W->Spot[k].X == O[i].X && W->Spot[k].Y == O[i].Y)
						{
							W->AttacksOn[k]++;
						}
					}
				}
			}
		}
		//merge
		for (int i = 0; i < W->NArmy; i++)
		{
			if (O[i].MergeInto >= 0)
			{
				for (int k = 0; k < W->NArmy; k++)
				{
					if (W->Army[k].Id == O[i].MergeInto)
					{
						W->Army[k].Units += W->Army[i].Units;
						W->Army[k].Power += W->Army[i].Power;
						W->Army[i].Units = W->Army[i].Power = 0;
					}
				}
			}
		}
		//move and fight: a side loses a part of the other side's strength
		for (int i = 0; i < W->NArmy; i++)
		{
			AigArmy* A = &W->Army[i];
			if (A->Units <= 0)
			{
				continue;
			}
			A->X = Step( A->X, O[i].X, 1 );
			A->Y = Step( A->Y, O[i].Y, 1 );
			int Enemy = 0;
			for (int k = 0; k < W->NSpot; k++)
			{
				if (AIG_Dist( W->Spot[k].X - A->X, W->Spot[k].Y - A->Y ) <= 3)
				{
					Enemy += W->Spot[k].Power + W->Spot[k].Towers;
				}
			}
			if (Enemy)
			{
				int Hit = A->Power / 25 + 1;
				for (int k = 0; k < W->NSpot && Hit > 0; k++)
				{
					AigSpot* S = &W->Spot[k];
					if (AIG_Dist( S->X - A->X, S->Y - A->Y ) <= 3)
					{
						int h = Hit < S->Power ? Hit : S->Power;
						S->Power -= h;
						Hit -= h;
						W->Killed += h;
						h = Hit < S->Towers ? Hit : S->Towers;
						S->Towers -= h;
						Hit -= h;
					}
				}
				int Loss = Enemy / 25 + 1;
				Loss = Loss < A->Power ? Loss : A->Power;
				A->Units -= A->Units * Loss / A->Power;
				A->Power -= Loss;
				W->Lost += Loss;
				if (A->Power <= 0)
				{
					A->Units = 0;
				}
			}
			else
			{
				for (int k = 0; k < W->NSpot; k++)
				{
					if (AIG_Dist( W->Spot[k].X - A->X, W->Spot[k].Y - A->Y ) <= 2)
					{
						W->Taken += W->Spot[k].Value;
						W->Spot[k].Value = 0;
					}
				}
			}
		}
		int n = 0;
		for (int i = 0; i < W->NArmy; i++)
		{
			if (W->Army[i].Units > 0)
			{
				W->Army[n++] = W->Army[i];
			}
		}
		W->NArmy = n;
	}
}

static void SetAttack( World* W, int i, int x, int y )
{
	AigArmyState* St = &W->B.Army[W->Army[i].Id];
	St->State = AIG_ATTACK;
	St->X = x;
	St->Y = y;
	St->Since = W->Tick;
	St->StartPower = W->Army[i].Power;
}

static int CountState( World* W, int State )
{
	int n = 0;
	for (int i = 0; i < W->NArmy; i++)
	{
		n += W->B.Army[W->Army[i].Id].State == State;
	}
	return n;
}

static World W;

int main( int argc, char** )
{
	Verbose = argc > 1;

	//--- small groups gather, then take a weakly defended place
	Init( &W );
	AddSpot( &W, 60, 10, 200, 0, 80 );
	Run( &W, 9 ); //20 units
	Check( "does not march with a handful of units", W.B.Launches == 0 );
	Run( &W, 40 );
	Check( "small groups merge and attack, one column only", W.B.Launches == 1 );
	Run( &W, 200 );
	Check( "weak target is taken", W.Taken == 80 );

	//--- never throws armies at a fortress it cannot beat
	Init( &W );
	int Fort = AddSpot( &W, 60, 10, 20000, 1600, 80 );
	W.Growth = 2;
	Run( &W, 150 );
	Check( "no attack on a hopeless fortress", W.B.Launches == 0 && W.Lost == 0 );

	//--- prefers the open flank to the strong point
	Init( &W );
	Fort = AddSpot( &W, 50, 10, 3000, 800, 100 );
	int Mine = AddSpot( &W, 50, 60, 100, 0, 60 );
	Run( &W, 120 );
	Check( "goes for the weakly held mine", W.AttacksOn[Mine] == 1 && W.Spot[Mine].Value == 0 );
	Check( "not into the strong point while weaker", W.AttacksOn[Fort] == 0 );
	Run( &W, 300 );
	Check( "takes the strong point once superior", W.AttacksOn[Fort] == 1 && W.Spot[Fort].Value == 0 );

	//--- ambush: the defence is much stronger than it looked -> break off, remember
	Init( &W );
	int A = AddSpot( &W, 50, 10, 300, 0, 100 );
	W.Growth = 0;
	AddArmy( &W, 16, 10, 100, 1200 );
	Run( &W, 5 );
	Check( "attack starts", CountState( &W, AIG_ATTACK ) == 1 );
	Run( &W, 26 );
	W.Spot[A].Power = 4000; //reinforcements arrive while the army is close
	Run( &W, 6 );
	Check( "breaks off against superior numbers", W.B.Retreats >= 1 && W.NArmy == 1 && W.Army[0].Power > 300 );
	Check( "remembers the defeat", AIG_MemoryAt( &W.B, 50, 10, W.Tick ) > 1000 );
	W.Spot[A].Power = 300;  //looks weak again
	Run( &W, 60 );
	Check( "does not run into the same trap at once", W.AttacksOn[A] == 1 );
	Check( "memory fades", AIG_MemoryAt( &W.B, 50, 10, W.Tick + 40000 ) < 50 );

	//--- defence
	Init( &W );
	AddSpot( &W, 80, 10, 100, 0, 50 );
	AddArmy( &W, 16, 10, 60, 800 );
	W.Growth = 0;
	int Raid = AddSpot( &W, 12, 14, 200, 0, 0 );
	Run( &W, 1 );
	Check( "defends the town first", CountState( &W, AIG_DEFEND ) == 1 && W.B.Launches == 0 );
	Run( &W, 60 );
	Check( "raiders are beaten", W.Spot[Raid].Power == 0 );
	Run( &W, 150 );
	Check( "attacks again afterwards", W.B.Launches >= 1 );

	//--- small map: the enemy town next door is not an attack on us
	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 16, 10, 80, 1000 );
	AddSpot( &W, 18, 10, 300, 0, 80 );
	W.Spot[0].Building = 1;
	Run( &W, 1 );
	Check( "garrison in its own town is no alarm", CountState( &W, AIG_DEFEND ) == 0 );

	//--- a couple of scouts do not stop the war effort
	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 16, 10, 80, 1000 );
	AddSpot( &W, 60, 10, 100, 0, 80 );
	AddSpot( &W, 12, 12, 20, 0, 0 );
	Run( &W, 3 );
	Check( "two scouts are no alarm", W.B.Launches == 1 );

	//--- attack far away is called back only if home is too weak
	Init( &W );
	W.Growth = 0;
	AddSpot( &W, 60, 10, 100, 0, 80 );
	AddArmy( &W, 16, 10, 80, 1000 );
	Run( &W, 20 );
	AddArmy( &W, 10, 10, 60, 700 );
	Raid = AddSpot( &W, 12, 14, 300, 0, 0 );
	Run( &W, 1 );
	Check( "attackers go on while home can defend itself", CountState( &W, AIG_ATTACK ) == 1 && CountState( &W, AIG_DEFEND ) == 1 );
	W.Spot[Raid].Power = 2000;
	Run( &W, 1 );
	Check( "attackers come back when home is in danger", CountState( &W, AIG_ATTACK ) == 0 );

	//--- islands and peace
	Init( &W );
	AddSpot( &W, 60, 10, 0, 0, 100 );
	W.Island = 40;
	Run( &W, 200 );
	Check( "no attack on what cannot be reached", W.B.Launches == 0 );
	Init( &W );
	AddSpot( &W, 60, 10, 0, 0, 100 );
	W.In.Peace = 1;
	Run( &W, 100 );
	Check( "no attack in peace time", W.B.Launches == 0 );
	W.In.Peace = 0;
	Run( &W, 100 );
	Check( "attack after peace time", W.B.Launches >= 1 );

	//--- wishes of the adviser are optional and limited
	Init( &W );
	AddSpot( &W, 60, 10, 100, 0, 100 );
	W.In.Stance = 1;
	Run( &W, 150 );
	Check( "adviser: stay home", W.B.Launches == 0 );
	Init( &W );
	AddSpot( &W, 60, 10, 20000, 0, 100 );
	W.In.Stance = 2;
	Run( &W, 100 );
	Check( "adviser cannot force a suicide attack", W.B.Launches == 0 );

	//--- a building it cannot destroy does not hold the army forever
	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 40, 10, 0, 0, 50 );
	AddSpot( &W, 40, 40, 0, 0, 50 );
	for (int t = 0; t < 120; t++)
	{
		W.Spot[0].Value = 50;
		Run( &W, 1 );
	}
	Check( "moves on from an indestructible building", W.Spot[1].Value == 0 );

	//--- long war against a defender of the same size: must make progress,
	//and must not lose much more than it kills
	Init( &W );
	W.Growth = 3;
	AddSpot( &W, 60, 30, 1500, 320, 200 );
	AddSpot( &W, 50, 5, 300, 160, 60 );
	AddSpot( &W, 30, 60, 200, 0, 60 );
	AddSpot( &W, 70, 60, 900, 160, 80 );
	Run( &W, 1500 );
	printf( "      long war: taken %d of 400, lost %d, killed %d, launches %d, retreats %d\n",
		W.Taken, W.Lost, W.Killed, W.B.Launches, W.B.Retreats );
	Check( "long war: takes everything", W.Taken == 400 );
	Check( "long war: losses in proportion", W.Lost < W.Killed * 2 );

	//--- found in review: situations that froze the armies
	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 40, 10, 0, 0, 60 );
	AddSpot( &W, 46, 10, 0, 160, 0 );  //a tower in sight, out of reach
	AddSpot( &W, 40, 40, 0, 0, 60 );
	Run( &W, 150 );
	Check( "a tower in the distance does not hold the army", W.Spot[2].Value == 0 );

	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 35, 10, 50, 0, 60 );
	W.OwnX[1] = 41;
	W.OwnY[1] = 10;
	W.NOwn = 2;
	W.Island = 40;
	AddSpot( &W, 44, 10, 60, 0, 0 );   //riders on the other bank, near our mine
	Run( &W, 60 );
	Check( "enemies that cannot be reached do not stop the war", W.B.Launches >= 1 && W.Spot[0].Value == 0 );

	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 60, 10, 200, 0, 100 );
	W.Island = 40;
	W.In.WallX = 38;
	W.In.WallY = 10;
	Run( &W, 3 );
	Check( "walled-in enemy: goes for the wall", W.B.Launches == 1 && CountState( &W, AIG_ATTACK ) == 1 );

	Init( &W );
	W.Growth = 0;
	W.In.Difficulty = 0;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 60, 10, 1500, 0, 100 );
	Run( &W, 130 );
	Check( "easy: attacks with less and does not turn back at once", W.B.Launches == 1 && W.Lost > 0 );

	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 11, 10, 30, 400 );
	AddArmy( &W, 21, 10, 30, 400 );
	AddSpot( &W, 60, 10, 50, 0, 100 );
	Run( &W, 3 );
	Check( "armies on both sides of the rally point merge", W.NArmy == 1 );

	//--- composition of the army
	int NoEnemy[AIG_NCLASSES] = { 0 };
	int Pikes[AIG_NCLASSES] = { 200, 20, 0, 0, 0, 0, 0 };
	int Riders[AIG_NCLASSES] = { 0, 0, 0, 40, 60, 20, 0 };
	int Muskets[AIG_NCLASSES] = { 10, 150, 0, 0, 0, 0, 6 };
	int Mixed[AIG_NCLASSES] = { 25, 35, 8, 7, 12, 8, 5 };
	Check( "only pikemen: enough of them, others are missing", AIG_MixPercent( AIG_MELEE, Pikes, NoEnemy ) <= 70
		&& AIG_MixPercent( AIG_SHOOT, Pikes, NoEnemy ) >= 130 && AIG_MixPercent( AIG_HEAVYCAV, Pikes, NoEnemy ) >= 130 );
	Check( "a mixed army is left alone", AIG_MixPercent( AIG_MELEE, Mixed, NoEnemy ) > 70 && AIG_MixPercent( AIG_MELEE, Mixed, NoEnemy ) < 130 );
	Check( "against riders: more shooters", AIG_MixPercent( AIG_SHOOT, Mixed, Riders ) > AIG_MixPercent( AIG_SHOOT, Mixed, NoEnemy ) );
	Check( "against musketeers: more heavy cavalry", AIG_MixPercent( AIG_HEAVYCAV, Mixed, Muskets ) >= 130 );

	//--- many random wars: nobody may freeze, nobody may bleed out
	unsigned int Seed = 12345;
	int Idle = 0, Bled = 0, Won = 0;
	const int Wars = 300;
	for (int w = 0; w < Wars; w++)
	{
		Init( &W );
		int All = 0;
		int Places = 2 + ( Seed >> 8 ) % 7;
		W.Growth = 2 + w % 3;
		W.In.Difficulty = 1 + w % 3;
		for (int i = 0; i < Places; i++)
		{
			int r[5];
			for (int k = 0; k < 5; k++)
			{
				Seed = Seed * 1103515245u + 12345u;
				r[k] = ( Seed >> 16 ) & 0x7FFF;
			}
			int Value = 20 + r[4] % 100;
			AddSpot( &W, 30 + r[0] % 70, 5 + r[1] % 90, r[2] % 1500, ( r[3] % 4 ) * 160, Value );
			All += Value;
		}
		Run( &W, 1500 );
		Won += W.Taken == All;
		Idle += W.B.Launches == 0;
		Bled += W.Lost > W.Killed * 2 + 500;
	}
	printf( "      %d random wars: %d won completely, %d without any attack, %d with heavy losses\n", Wars, Won, Idle, Bled );
	Check( "random wars: never idle", Idle == 0 );
	Check( "random wars: never bleeds out", Bled == 0 );
	Check( "random wars: nearly all won", Won >= Wars * 95 / 100 );

	//--- landed troops: no way home, no rally point
	Init( &W );
	W.Tick = 5000;
	AddSpot( &W, 60, 20, 300, 0, 100 );
	W.Spot[0].Building = 1;
	AddSpot( &W, 80, 60, 9000, 0, 100 );
	W.Spot[1].Building = 1;
	AddArmy( &W, 50, 20, 40, 600 );
	AddArmy( &W, 52, 21, 30, 400 );
	W.In.Tick = W.Tick;
	W.In.Spots = W.Spot;
	W.In.NSpots = W.NSpot;
	W.In.Armies = W.Army;
	W.In.NArmies = 2;
	W.In.Distance = &WorldDist;
	W.In.User = &W;
	W.In.Log = &WorldLog;
	AigOrder O[4];
	AIG_ThinkAway( &W.B, W.In, O );
	Check( "landed: the smaller army joins the bigger one", O[1].MergeInto == W.Army[0].Id && O[0].MergeInto < 0 );
	Check( "landed: waits a moment for the others", O[0].State == AIG_GATHER && O[0].X == 50 && O[0].Y == 20 );
	W.In.NArmies = 1;
	W.Army[0].Power = 1000;
	W.In.Tick += 500;
	AIG_ThinkAway( &W.B, W.In, O );
	Check( "landed: then takes the weak place", O[0].State == AIG_ATTACK && O[0].X == 60 );
	W.NSpot = W.In.NSpots = 2;
	W.Spot[0].Value = W.Spot[0].Power = 0;
	W.In.Tick += 64;
	AIG_ThinkAway( &W.B, W.In, O );
	Check( "landed: goes on even against odds", O[0].State == AIG_ATTACK && O[0].X == 80 );
	W.Spot[1].Value = W.Spot[1].Power = 0;
	W.In.Tick += 64;
	AIG_ThinkAway( &W.B, W.In, O );
	Check( "landed: stays when all is done", O[0].State == AIG_GATHER );

	//--- landing places
	W.Spot[0].Value = W.Spot[1].Value = 100;
	W.Spot[0].Power = 300;
	W.Spot[1].Power = 5000;
	AigCoast C[4] = { { 78, 60, 1 }, { 48, 20, 1 }, { 47, 23, 1 }, { 55, 20, 0 } };
	int P1 = AIG_ChooseCoast( W.In, 0, C, 4, 1500, -1, -1, 14 );
	Check( "coast: not into the enemy army, only free places", P1 == 1 || P1 == 2 );
	C[P1].Free = 0;
	int P2 = AIG_ChooseCoast( W.In, 0, C, 4, 1500, C[P1].X, C[P1].Y, 14 );
	Check( "coast: the second ferry lands next to the first", P2 == 3 - P1 );
	W.Island = 55;
	Check( "coast: no place from which nothing can be reached", AIG_ChooseCoast( W.In, 0, C + 2, 1, 100000, -1, -1, 14 ) < 0 );

	W.Island = 0;
	W.Spot[0].Power = 0;
	W.NSpot = W.In.NSpots = 1;
	AigCoast Bay[2] = { { 58, 20, 1 }, { 48, 20, 1 } };
	Check( "coast: lands where there is room for a base", AIG_ChooseCoast( W.In, 0, Bay, 2, 1500, -1, -1, 14 ) == 1 );
	AIG_RememberPlace( &W.B, 48, 20, 5000, W.In.Tick );
	Check( "coast: not again where the last landing died", AIG_ChooseCoast( W.In, &W.B, Bay, 2, 1500, -1, -1, 14 ) == 0 );

	//--- forward base
	Init( &W );
	W.Growth = 0;
	W.In.MayBase = 1;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 70, 10, 200, 0, 100 );
	Run( &W, 3 );
	Check( "base: a distant target gets a base first", W.B.SiteWish == 1 && W.B.SiteX == 70 && W.B.Launches == 0 );
	Init( &W );
	W.Growth = 0;
	W.In.MayBase = 1;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 36, 10, 200, 0, 100 );
	Run( &W, 3 );
	Check( "base: a near target is attacked at once", W.B.SiteWish == 0 && W.B.Launches == 1 );
	Init( &W );
	W.Growth = 0;
	W.In.MayBase = 1;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 70, 10, 1800, 0, 100 );
	Run( &W, 20 );
	Check( "base: stronger enemy, no hurry", W.B.SiteWish == 0 && W.B.Launches == 0 );
	Run( &W, 40 );
	Check( "base: then a siege instead of an attack", W.B.SiteWish == 1 && W.B.Launches == 0 );
	//the armies at the base: called with the base as their home
	Init( &W );
	W.Growth = 0;
	W.In.Front = 1;
	W.In.Hold = 1;
	AddArmy( &W, 16, 10, 100, 1200 );
	AddSpot( &W, 30, 10, 200, 0, 100 );
	Run( &W, 100 );
	Check( "base: holds until it is built", W.B.Launches == 0 && W.Army[0].X == 16 );
	Raid = AddSpot( &W, 12, 14, 200, 0, 0 );
	Run( &W, 40 );
	Check( "base: is defended meanwhile", W.Spot[Raid].Power == 0 );
	W.In.Hold = 0;
	Run( &W, 100 );
	Check( "base: then attacks from there", W.B.Launches >= 1 && W.Spot[0].Value == 0 );

	//--- campaign plan of the adviser
	Init( &W );
	W.Growth = 0;
	AddArmy( &W, 10, 10, 200, 3000 );
	AddSpot( &W, 25, 10, 200, 0, 100 );
	AddSpot( &W, 10, 45, 200, 0, 60 );
	Run( &W, 4 );
	Check( "plan: without one the better place", W.B.Launches >= 1 && W.B.Army[0].X == 25 );
	Init( &W );
	W.Growth = 0;
	W.In.PlanTick = 1;
	W.In.PlanX = 12;
	W.In.PlanY = 44;
	AddArmy( &W, 10, 10, 200, 3000 );
	AddSpot( &W, 25, 10, 200, 0, 100 );
	AddSpot( &W, 10, 45, 200, 0, 60 );
	Run( &W, 4 );
	Check( "plan: the place of the plan", W.B.Launches >= 1 && W.B.Army[0].Y == 45 );
	Run( &W, 150 );
	Check( "plan: the results are noted", W.B.NOps >= 1 && W.B.Won >= 1 && W.B.Ops[0].Result == AIG_TAKEN && W.B.Ops[0].Y == 45 && W.B.Ops[0].Sent == 3000 );
	Init( &W );
	W.Growth = 0;
	W.In.PlanTick = 1;
	W.In.PlanX = 60;
	W.In.PlanY = 60;
	AddArmy( &W, 10, 10, 200, 3000 );
	AddSpot( &W, 60, 60, 9000, 0, 500 );
	Run( &W, 200 );
	Check( "plan: a hopeless one is refused", W.B.Launches == 0 );
	W.B.PlanTick = 1;
	W.B.PlanFails = 2;
	AddSpot( &W, 58, 58, 0, 0, 40 );
	AddSpot( &W, 10, 40, 100, 0, 100 );
	Run( &W, 4 );
	Check( "plan: dropped after two defeats", W.B.Launches == 1 && W.B.Army[0].Y == 40 );

	//--- a few riders do not stop a large attack, a real threat does
	for (int Riders = 170; Riders <= 3000; Riders += 2830)
	{
		Init( &W );
		W.Growth = 0;
		AddSpot( &W, 60, 10, 2000, 0, 300 );
		AddArmy( &W, 35, 10, 400, 6800 );
		SetAttack( &W, 0, 60, 10 );
		AddSpot( &W, 12, 10, Riders, 0, 0 );
		Run( &W, 1 );
		const int State = W.B.Army[W.Army[0].Id].State;
		Check( Riders < 1000 ? "attack goes on despite a few riders" : "attack is called back when the town is in danger",
			State == ( Riders < 1000 ? AIG_ATTACK : AIG_DEFEND ) );
	}
	//--- defenders who stand together become one army
	{
		Init( &W );
		W.Growth = 0;
		AddSpot( &W, 17, 10, 900, 0, 0 );
		for (int i = 0; i < 12; i++) AddArmy( &W, 10 + i % 3, 10, 4, 60 );
		Run( &W, 3 );
		Check( "defenders become one army", W.NArmy <= 2 );
	}

	//--- waves against human players
	{
		AigTruce T;
		memset( &T, 0, sizeof( T ) );
		T.Quiet = -1;
		int t = 0;
		for (; t < 1000; t += 64) AIG_TruceStep( &T, t, 0, 52500 );
		Check( "waves: no pause without an attack", T.State == AIG_CALM );
		for (; t < 5000; t += 64) AIG_TruceStep( &T, t, 200, 52500 );
		Check( "waves: a large attack", T.State == AIG_WAVE && T.Total == 200 );
		for (; t < 7000; t += 64) AIG_TruceStep( &T, t, 0, 52500 );
		Check( "waves: not over after half a minute", T.State == AIG_WAVE );
		for (; t < 9000; t += 64) AIG_TruceStep( &T, t, 0, 52500 );
		Check( "waves: then the pause", T.State == AIG_PAUSE );
		const int Begin = T.Since;
		for (; T.State == AIG_PAUSE; t += 64) AIG_TruceStep( &T, t, 0, 52500 );
		Check( "waves: as long as wanted", T.Since - Begin >= 52500 && T.Since - Begin < 52600 );
		const int Calm = t;
		for (; T.State != AIG_PAUSE && t < Calm + 60000; t += 64) AIG_TruceStep( &T, t, ( t / 6400 ) & 1 ? 20 : 0, 52500 );
		Check( "waves: small attacks end after a while, too", T.State == AIG_PAUSE && t - Calm < 35000 );
		for (; t < Calm + 200000; t += 64) AIG_TruceStep( &T, t, 300, 0 );
		Check( "waves: can be switched off", T.State == AIG_CALM && !AIG_TruceLeft( &T, t ) );
	}

	//--- strength of the computer players
	{
		Check( "strength: equal sides are not adjusted", AIG_AdaptGoal( AIG_ComparePercent( 5000, 5000 ) ) == 100 );
		Check( "strength: the first minutes say little", AIG_AdaptGoal( AIG_ComparePercent( 100, 160 ) ) == 100 );
		const int Weak = AIG_AdaptGoal( AIG_ComparePercent( 5000, 10000 ) );
		Check( "strength: holds back against a weaker player", Weak >= 65 && Weak <= 80 );
		Check( "strength: but never gives up", AIG_AdaptGoal( AIG_ComparePercent( 0, 1000000 ) ) == 40 );
		Check( "strength: more against a stronger player", AIG_AdaptGoal( AIG_ComparePercent( 20000, 10000 ) ) > 115 );
		Check( "strength: within limits", AIG_AdaptGoal( AIG_ComparePercent( 20000000, 0 ) ) == 130 );
		bool Rising = true;
		for (int p = 1; p <= 1000; p++) Rising = Rising && AIG_AdaptGoal( p ) >= AIG_AdaptGoal( p - 1 );
		for (int l = 31; l <= 160; l++) Rising = Rising && AIG_ArmyLimit( l ) >= AIG_ArmyLimit( l - 1 ) && AIG_PausePercent( l ) <= AIG_PausePercent( l - 1 );
		Check( "strength: no jumps back", Rising );
		int F = AIG_AdaptStep( 0, 70 );
		Check( "strength: known at once after loading", F == 70 );
		for (int i = 0; i < 10; i++) F = AIG_AdaptStep( F, 100 );
		Check( "strength: then slowly", F == 80 && AIG_AdaptStep( 100, 100 ) == 100 );
		Check( "strength: slider and adjustment together", AIG_Level( 100, 100 ) == 100 && AIG_Level( 150, 60 ) == 90
			&& AIG_Level( AIG_LEVEL_MIN, 40 ) == 30 && AIG_Level( AIG_LEVEL_MAX, 130 ) == 160 );
		Check( "strength: at half strength a smaller army than the enemy", AIG_ArmyLimit( 50 ) < 100 && AIG_ArmyLimit( 90 ) > 200 && AIG_ArmyLimit( 100 ) == 1000 );
		Check( "strength: normal pauses at 100", AIG_PausePercent( 100 ) == 100 && AIG_PausePercent( 50 ) == 200 && AIG_PausePercent( 160 ) == 65 );
	}

	//--- unit ratings
	Check( "a mortar cannot defend itself: less than a cannon", AIG_UnitPower( AIG_ART, 100 ) < AIG_UnitPower( AIG_ART, 25000 ) );
	Check( "a cannon counts, a pikeman counts less", AIG_UnitPower( AIG_ART, 25000 ) > 4 * AIG_UnitPower( AIG_MELEE, 95 ) );
	Check( "cavalry goes for guns, not for pikes", AIG_TargetWeight( AIG_LIGHTCAV, AIG_ART ) < AIG_TargetWeight( AIG_LIGHTCAV, AIG_MELEE ) );

	printf( "%s\n", Failed ? "SOME TESTS FAILED" : "all tests passed" );
	return Failed ? 1 : 0;
}
