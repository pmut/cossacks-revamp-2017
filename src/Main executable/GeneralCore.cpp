//Military leadership of a computer player, decision part. See GeneralCore.h.

#include "GeneralCore.h"

#include <stdio.h>
#include <string.h>

//Distances in cells (256 pixels)
static const int kLocal = 7;        //"here": strength counted around an army
static const int kThreat = 9;       //enemies this near to a building threaten it
static const int kTargetArea = 7;   //defenders of a target
static const int kMemoryArea = 9;
static const int kArrived = 4;
static const int kMergeDist = 6;

static const int kMinArmy = 40;     //units before an attack is considered
static const int kPatience = 5000;  //ticks after which less superiority is accepted
static const int kMemoryHalf = 4000;//ticks after which a defeat counts half
static const int kMarchMax = 14000; //an attack that takes longer is given up
static const int kBaseDist = 28;    //targets farther away get a forward base first
static const int kNoRecall = 4;      //an attack so many times as strong as a threat goes on
static const int kWaveBig = 150;    //so many attackers make a large attack
static const int kWaveMax = 21000;  //about 6 minutes: then it is enough in any case
static const int kWaveQuiet = 3500; //about a minute without an attack: it is over
static const int kPlanArea = 12;    //targets this near to the place of the plan belong to it
static const int kPlanFails = 2;    //so many defeats there, and the plan is dropped
static const int kShore = 9;        //a landing nearer to a building is under fire

int AIG_Dist( int dx, int dy )
{
	if (dx < 0) dx = -dx;
	if (dy < 0) dy = -dy;
	return dx > dy ? dx + ( dy >> 1 ) : dy + ( dx >> 1 );
}

bool AIG_TruceStep( AigTruce* T, int Tick, int Attackers, int Pause )
{
	const int Old = T->State;
	if (Attackers > T->Last && T->State != AIG_PAUSE)
	{
		T->Total += Attackers - T->Last;
	}
	T->Last = Attackers;
	if (Pause <= 0)
	{
		T->State = AIG_CALM;
		T->Total = 0;
		return Old != T->State;
	}
	switch (T->State)
	{
	case AIG_CALM:
		if (Attackers > 0)
		{
			T->State = AIG_WAVE;
			T->Quiet = -1;
		}
		break;
	case AIG_WAVE:
		if (Attackers > 0)
		{
			T->Quiet = -1;
		}
		else if (T->Quiet < 0)
		{
			T->Quiet = Tick;
		}
		if (Tick - T->Since >= kWaveMax || ( T->Quiet >= 0 && Tick - T->Quiet >= kWaveQuiet && T->Total >= kWaveBig ))
		{
			T->State = AIG_PAUSE;
			T->Length = Pause;
		}
		break;
	default:
		if (Tick - T->Since >= T->Length || Tick < T->Since)
		{
			T->State = AIG_CALM;
			T->Total = 0;
			T->Last = 0;
		}
	}
	if (T->State != Old)
	{
		T->Since = Tick;
		return true;
	}
	return false;
}

int AIG_TruceLeft( const AigTruce* T, int Tick )
{
	const int Left = T->State == AIG_PAUSE ? T->Since + T->Length - Tick : 0;
	return Left > 0 ? Left : 0;
}

int AIG_ComparePercent( int Human, int Own )
{
	//Everybody has something: the first minutes say little
	const int H = ( Human < 0 ? 0 : Human ) / 4 + 100;
	const int O = ( Own < 0 ? 0 : Own ) / 4 + 100;
	const int P = int( (long long) H * 100 / O );
	return P > 1000 ? 1000 : P;
}

int AIG_AdaptGoal( int Percent )
{
	int G = 100;
	if (Percent < 80)
	{
		G = 100 - ( 80 - Percent );
	}
	else if (Percent > 120)
	{
		G = 100 + ( Percent - 120 ) / 3;
	}
	return G < 40 ? 40 : ( G > 130 ? 130 : G );
}

int AIG_AdaptStep( int Now, int Goal )
{
	return Now <= 0 ? Goal : ( Now < Goal ? Now + 1 : ( Now > Goal ? Now - 1 : Now ) );
}

int AIG_Level( int Slider, int Adjustment )
{
	const int L = Slider * Adjustment / 100;
	return L < 30 ? 30 : ( L > 160 ? 160 : L );
}

int AIG_ArmyLimit( int Level )
{
	return Level >= 100 ? 1000 : 100 * Level / ( 120 - Level );
}

int AIG_PausePercent( int Level )
{
	const int P = 10000 / ( Level < 1 ? 1 : Level );
	return P < 65 ? 65 : ( P > 200 ? 200 : P );
}

int AIG_UnitPower( int Class, int Life )
{
	//Own scale: the FORCE values of the unit files rate a cannon like a
	//peasant (1) and a musketeer (3) far below a pikeman (10)
	static const int Base[AIG_NCLASSES] = { 10, 14, 15, 18, 26, 24, 70 };
	if (Class < 0 || Class >= AIG_NCLASSES)
	{
		return 0;
	}
	if (Class == AIG_ART)
	{//Mortars and howitzers do nothing against soldiers who come near
		return Life < 1000 ? 30 : Base[Class];
	}
	//Toughness matters, but not in proportion: a hit by a bullet may kill
	//any unit at once
	int Ref = Class >= AIG_LIGHTCAV ? 300 : 90;
	int L = Life > 2 * Ref ? 2 * Ref : Life;
	int P = Base[Class] * ( Ref + L ) / ( 2 * Ref );
	return P < 1 ? 1 : P;
}

int AIG_TowerPower()
{
	return 160;
}

int AIG_TargetWeight( int Me, int Him )
{
	static const signed char W[AIG_NCLASSES][AIG_NCLASSES] = {
		//MEL SHO GRE LCA HCA DRA ART     attacked
		{  8,  7,  7,  7,  7,  8,  5 }, //melee: take the guns
		{  9,  8,  7,  6,  5,  6,  8 }, //shooters: cavalry first
		{  8,  7,  8,  8,  8,  8,  5 }, //grenadiers
		{ 13,  6,  6,  9, 11,  7,  3 }, //light cavalry: guns and shooters, no pikes
		{ 11,  5,  6,  7,  8,  6,  3 }, //heavy cavalry
		{  7,  8,  8,  8,  7,  8,  7 }, //dragoons
		{  8,  8,  8,  8,  8,  8,  8 }
	};
	if (Me < 0 || Me >= AIG_NCLASSES || Him < 0 || Him >= AIG_NCLASSES)
	{
		return 8;
	}
	return W[Me][Him];
}

void AIG_NewArmy( AigBrain* B, int Id, int Tick )
{
	if (Id < 0 || Id >= AIG_MAXARMIES)
	{
		return;
	}
	AigArmyState* A = &B->Army[Id];
	memset( A, 0, sizeof( *A ) );
	A->State = AIG_GATHER;
	A->Since = Tick;
}

void AIG_ResetBrain( AigBrain* B )
{
	memset( B, 0, sizeof( *B ) );
	B->WaitSince = -1;
	B->WaitFront = -1;
	B->LastThink = -1;
}

int AIG_PowerNear( const AigInput& In, int x, int y, int r, bool WithTowers )
{
	int P = 0;
	for (int i = 0; i < In.NSpots; i++)
	{
		const AigSpot& S = In.Spots[i];
		if (( S.Power || S.Towers ) && AIG_Dist( S.X - x, S.Y - y ) <= r)
		{
			P += S.Power + ( WithTowers ? S.Towers : 0 );
		}
	}
	return P;
}

static int MemoryNow( const AigMemory& M, int Tick )
{
	int P = M.Power;
	for (int Age = Tick - M.Tick; P > 0 && Age >= kMemoryHalf; Age -= kMemoryHalf)
	{
		P >>= 1;
	}
	return P;
}

int AIG_MemoryAt( const AigBrain* B, int x, int y, int Tick )
{
	int Sum = 0;
	for (int i = 0; i < AIG_MAXMEMORY; i++)
	{
		if (B->Memory[i].Power && AIG_Dist( B->Memory[i].X - x, B->Memory[i].Y - y ) <= kMemoryArea)
		{
			Sum += MemoryNow( B->Memory[i], Tick );
		}
	}
	return Sum;
}

static void Remember( AigBrain* B, int x, int y, int Power, int Tick )
{
	//Replace the entry that matters least by now
	int Slot = 0;
	int Least = 0x7FFFFFFF;
	for (int i = 0; i < AIG_MAXMEMORY; i++)
	{
		int P = MemoryNow( B->Memory[i], Tick );
		if (P < Least)
		{
			Least = P;
			Slot = i;
		}
	}
	B->Memory[Slot].X = x;
	B->Memory[Slot].Y = y;
	B->Memory[Slot].Power = Power;
	B->Memory[Slot].Tick = Tick;
}

void AIG_RememberPlace( AigBrain* B, int x, int y, int Power, int Tick )
{
	Remember( B, x, y, Power, Tick );
}

static void SetState( AigBrain* B, int Id, int State, int x, int y, int Tick )
{
	AigArmyState* A = &B->Army[Id];
	if (A->State != State)
	{
		A->Since = Tick;
	}
	A->State = State;
	A->X = x;
	A->Y = y;
	A->Quiet = 0;
	A->Stuck = 0;
}

void AIG_AddOp( AigBrain* B, int x, int y, int Sent, int Left, int Result, int Tick )
{
	AigOp* O = &B->Ops[B->NOps % AIG_MAXOPS];
	O->Tick = Tick;
	O->X = x;
	O->Y = y;
	O->Sent = Sent;
	O->Left = Left;
	O->Result = Result;
	B->NOps++;
	B->Won += Result == AIG_TAKEN;
	B->Lost += Result == AIG_BEATEN || Result == AIG_BASELOST;
}

//Does the place belong to the campaign plan, and is the plan still good?
static bool Planned( const AigBrain* B, const AigInput& In, int x, int y )
{
	return In.PlanTick && !( B && B->PlanTick == In.PlanTick && B->PlanFails >= kPlanFails )
		&& AIG_Dist( x - In.PlanX, y - In.PlanY ) <= kPlanArea;
}

//An army was beaten here
static void Failed( AigBrain* B, const AigInput& In, int x, int y )
{
	if (B->PlanTick != In.PlanTick)
	{
		B->PlanTick = In.PlanTick;
		B->PlanFails = 0;
	}
	if (In.PlanTick && AIG_Dist( x - In.PlanX, y - In.PlanY ) <= kPlanArea)
	{
		B->PlanFails++;
	}
}

//Strength an attack on this place needs, in the general's opinion
static int NeedFor( const AigBrain* B, const AigInput& In, int x, int y, int Percent )
{
	int P = AIG_PowerNear( In, x, y, kTargetArea, true );
	if (In.Difficulty > 0)
	{//An easy opponent does not learn from defeats
		P += AIG_MemoryAt( B, x, y, In.Tick );
	}
	return P * Percent / 100;
}

//Is another army on its way to this place already?
static bool Taken( const AigBrain* B, const AigInput& In, int x, int y, int ExceptId )
{
	for (int i = 0; i < In.NArmies; i++)
	{
		const AigArmyState& St = B->Army[In.Armies[i].Id];
		if (In.Armies[i].Id != ExceptId && St.State == AIG_ATTACK
			&& AIG_Dist( St.X - x, St.Y - y ) <= kTargetArea)
		{
			return true;
		}
	}
	return false;
}

//Best target for an army of this strength at x,y; index into Spots or -1
static int ChooseTarget( const AigBrain* B, const AigInput& In, int Id, int x, int y, int Power, int Percent )
{
	int Best = -1;
	int BestScore = 0;
	for (int i = 0; i < In.NSpots; i++)
	{
		const AigSpot& S = In.Spots[i];
		if (S.Value <= 0)
		{
			continue;
		}
		int Need = NeedFor( B, In, S.X, S.Y, Percent );
		if (Need > Power || Taken( B, In, S.X, S.Y, Id ))
		{//No second column after the first: go elsewhere or grow stronger
			continue;
		}
		int D = In.Distance( x, y, S.X, S.Y, In.User );
		if (D < 0)
		{
			continue;
		}
		//A place is worth more with more to take around it
		int Value = 0;
		for (int k = 0; k < In.NSpots; k++)
		{
			if (In.Spots[k].Value > 0 && AIG_Dist( In.Spots[k].X - S.X, In.Spots[k].Y - S.Y ) <= 5)
			{
				Value += In.Spots[k].Value;
			}
		}
		Value = Value > 600 ? 600 : Value;
		Value += S.Value;
		if (S.Nation == In.TargetNation)
		{
			Value *= 2;
		}
		if (S.Human)
		{
			Value = Value * 3 / 2;
		}
		if (Planned( B, In, S.X, S.Y ))
		{
			Value *= 4;
		}
		//The easier, the better: up to twice for a hopeless defence
		int Ease = 100 + 100 * ( Power - Need ) / ( Power > 0 ? Power : 1 );
		int Score = Value * Ease / ( 25 + D );
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = i;
		}
	}
	return Best;
}

static void Say( const AigInput& In, const char* Fmt, int a, int b, int c, int d, int e )
{
	if (In.Log)
	{
		char t[200];
		sprintf( t, Fmt, a, b, c, d, e );
		In.Log( t, In.User );
	}
}

void AIG_Think( AigBrain* B, const AigInput& In, AigOrder* Out )
{
	B->LastThink = In.Tick;
	int N = In.NArmies;

	//Strength of all own armies around each army: neighbours fight together
	static int Near[AIG_MAXARMIES];
	int Total = 0;
	for (int i = 0; i < N; i++)
	{
		Near[i] = 0;
		Total += In.Armies[i].Power;
		for (int k = 0; k < N; k++)
		{
			if (AIG_Dist( In.Armies[i].X - In.Armies[k].X, In.Armies[i].Y - In.Armies[k].Y ) <= kLocal)
			{
				Near[i] += In.Armies[k].Power;
			}
		}
	}

	//Easy: marches with less, so it must not turn back for the same reason
	const int KeepGoing = In.Difficulty == 0 ? 45 : 75;

	//1. Is the own land under attack? Take the strongest enemy group near a building
	int TX = 0, TY = 0;
	int Threat = 0;
	for (int i = 0; i < In.NSpots; i++)
	{
		const AigSpot& S = In.Spots[i];
		if (S.Power <= 0)
		{
			continue;
		}
		int ToOwn = kThreat + 1;
		for (int k = 0; k < In.NOwn; k++)
		{
			int D = AIG_Dist( S.X - In.OwnX[k], S.Y - In.OwnY[k] );
			ToOwn = D < ToOwn ? D : ToOwn;
		}
		bool Near1 = ToOwn <= kThreat;
		//On a small map the enemy's garrison stands near our buildings all the
		//time: units closer to a building of their own are not an attack
		for (int k = 0; k < In.NSpots && Near1; k++)
		{
			Near1 = !In.Spots[k].Building || AIG_Dist( S.X - In.Spots[k].X, S.Y - In.Spots[k].Y ) >= ToOwn;
		}
		if (Near1)
		{
			int P = AIG_PowerNear( In, S.X, S.Y, kLocal, false );
			//Riders on the other bank are no reason to stop the war
			if (P > Threat && In.Distance( In.HomeX, In.HomeY, S.X, S.Y, In.User ) >= 0)
			{
				Threat = P;
				TX = S.X;
				TY = S.Y;
			}
		}
	}
	if (Threat < 25 || In.Peace)
	{//Two or three lost riders are not worth an army
		Threat = 0;
	}

	//2. Running attacks: go on, break off, or take the next target
	for (int i = 0; i < N; i++)
	{
		const AigArmy& A = In.Armies[i];
		AigArmyState* St = &B->Army[A.Id];
		if (St->State != AIG_ATTACK)
		{
			continue;
		}
		int Enemy = AIG_PowerNear( In, A.X, A.Y, kLocal, true );
		int AtTarget = AIG_Dist( A.X - St->X, A.Y - St->Y ) <= kArrived;
		//A diversion does not fight to the end
		bool Losing = Enemy > 0 && ( Near[i] * 100 < Enemy * ( In.Diversion ? 80 : 60 )
			|| ( Near[i] * 100 < St->StartPower * ( In.Diversion ? 55 : 35 ) && Near[i] < Enemy ) );
		bool TooStrong = !AtTarget && !Enemy && Near[i] * 100 < NeedFor( B, In, St->X, St->Y, 100 ) * KeepGoing;
		if (Losing)
		{//Remember the place, so that the next army is stronger or goes elsewhere
			Remember( B, St->X, St->Y, Enemy + ( St->StartPower - Near[i] > 0 ? ( St->StartPower - Near[i] ) / 2 : 0 ), In.Tick );
			Say( In, "army %d (%d) breaks off at %d,%d, enemy strength %d", A.Id, Near[i], St->X, St->Y, Enemy );
			AIG_AddOp( B, St->X, St->Y, St->StartPower, Near[i], AIG_BEATEN, In.Tick );
			Failed( B, In, St->X, St->Y );
			B->Retreats++;
			SetState( B, A.Id, AIG_RETREAT, In.RallyX, In.RallyY, In.Tick );
			continue;
		}
		if (In.Tick - St->Since > ( Enemy ? 2 * kMarchMax : kMarchMax ))
		{
			Remember( B, St->X, St->Y, Near[i] / 2, In.Tick );
			Say( In, "army %d (%d) gives up the march to %d,%d", A.Id, Near[i], St->X, St->Y, 0 );
			AIG_AddOp( B, St->X, St->Y, St->StartPower, Near[i], AIG_GAVEUP, In.Tick );
			SetState( B, A.Id, AIG_RETREAT, In.RallyX, In.RallyY, In.Tick );
			continue;
		}
		if (AtTarget && !Enemy)
		{
			St->Quiet++;
		}
		else
		{
			St->Quiet = 0;
		}
		//Enemies in sight, but nobody can reach anybody (a tower some way off,
		//units behind a river): that is no battle, go on after a while
		if (AtTarget && Enemy && Enemy == St->SeenEnemy && Near[i] == St->SeenOwn)
		{
			St->Stuck++;
		}
		else
		{
			St->Stuck = 0;
		}
		St->SeenEnemy = Enemy;
		St->SeenOwn = Near[i];
		if (St->Stuck >= 12)
		{
			Remember( B, St->X, St->Y, Near[i], In.Tick );
			St->Quiet = 6;
		}
		if (St->Quiet >= 6 || TooStrong)
		{//Target taken (or no longer possible): next one from here, or home
			AIG_AddOp( B, St->X, St->Y, St->StartPower, Near[i],
				St->Quiet < 6 ? AIG_TURNED : ( St->Stuck >= 12 ? AIG_GAVEUP : AIG_TAKEN ), In.Tick );
			int T = Near[i] * 100 < St->StartPower * 40 ? -1
				: ChooseTarget( B, In, A.Id, A.X, A.Y, Near[i], 120 );
			if (T >= 0 && AIG_Dist( In.Spots[T].X - St->X, In.Spots[T].Y - St->Y ) <= 2 && St->Quiet >= 6)
			{//Nothing we can do here (e.g. a building only artillery can destroy)
				Remember( B, St->X, St->Y, Near[i], In.Tick );
				T = ChooseTarget( B, In, A.Id, A.X, A.Y, Near[i], 120 );
			}
			if (T >= 0)
			{
				Say( In, "army %d (%d) goes on to %d,%d, value %d", A.Id, Near[i], In.Spots[T].X, In.Spots[T].Y, In.Spots[T].Value );
				SetState( B, A.Id, AIG_ATTACK, In.Spots[T].X, In.Spots[T].Y, In.Tick );
				St->Since = In.Tick;
			}
			else
			{
				Say( In, "army %d (%d) returns home from %d,%d", A.Id, Near[i], St->X, St->Y, 0 );
				SetState( B, A.Id, AIG_RETREAT, In.RallyX, In.RallyY, In.Tick );
			}
		}
	}

	//3. Retreating armies that arrived gather again
	for (int i = 0; i < N; i++)
	{
		const AigArmy& A = In.Armies[i];
		AigArmyState* St = &B->Army[A.Id];
		if (St->State == AIG_RETREAT
			&& ( AIG_Dist( A.X - In.RallyX, A.Y - In.RallyY ) <= kMergeDist || In.Tick - St->Since > kMarchMax ))
		{
			SetState( B, A.Id, AIG_GATHER, In.RallyX, In.RallyY, In.Tick );
		}
	}

	//4. Defence: the nearest armies until they are clearly stronger. Attackers
	//are called back only if the armies at home are not enough.
	if (Threat)
	{
		int Sent = 0;
		static bool Used[AIG_MAXARMIES];
		memset( Used, 0, sizeof( Used ) );
		int AtHome = 0;
		for (int i = 0; i < N; i++)
		{
			int S = B->Army[In.Armies[i].Id].State;
			if (S != AIG_ATTACK)
			{
				AtHome += In.Armies[i].Power;
			}
		}
		for (int Pass = 0; Pass < 2 && Sent < Threat * 3 / 2; Pass++)
		{
			if (Pass == 1 && AtHome >= Threat)
			{
				break;
			}
			while (Sent < Threat * 3 / 2)
			{
				int Best = -1;
				int BestD = 0x7FFFFFFF;
				for (int i = 0; i < N; i++)
				{
					int S = B->Army[In.Armies[i].Id].State;
					if (Used[i] || ( S == AIG_ATTACK ) != ( Pass == 1 ))
					{
						continue;
					}
					int D = In.Distance( In.Armies[i].X, In.Armies[i].Y, TX, TY, In.User );
					if (D < 0 || ( Pass == 1 && ( D > 60 || In.Armies[i].Power > Threat * kNoRecall ) ))
					{//Cannot get there, or would come too late anyway, or the
						//attack is worth more than a dozen riders behind it
						continue;
					}
					if (D < BestD)
					{
						BestD = D;
						Best = i;
					}
				}
				if (Best < 0)
				{
					break;
				}
				Used[Best] = true;
				Sent += In.Armies[Best].Power;
			}
		}
		//Hopeless piecemeal defence only feeds the enemy: then collect in the
		//town first, unless he is already there
		bool Hold = Sent * 100 < Threat * 50 && AIG_Dist( TX - In.HomeX, TY - In.HomeY ) > 8;
		for (int i = 0; i < N; i++)
		{
			if (Used[i])
			{
				AigArmyState* St = &B->Army[In.Armies[i].Id];
				if (St->State != AIG_DEFEND)
				{
					Say( In, Hold ? "army %d (%d) holds the town, enemies at %d,%d are too strong: %d"
						: "army %d (%d) defends at %d,%d against %d", In.Armies[i].Id, In.Armies[i].Power, TX, TY, Threat );
				}
				SetState( B, In.Armies[i].Id, AIG_DEFEND, Hold ? In.HomeX : TX, Hold ? In.HomeY : TY, In.Tick );
			}
			else if (B->Army[In.Armies[i].Id].State == AIG_DEFEND)
			{
				SetState( B, In.Armies[i].Id, AIG_GATHER, In.RallyX, In.RallyY, In.Tick );
			}
		}
	}
	else
	{
		for (int i = 0; i < N; i++)
		{
			if (B->Army[In.Armies[i].Id].State == AIG_DEFEND)
			{
				SetState( B, In.Armies[i].Id, AIG_GATHER, In.RallyX, In.RallyY, In.Tick );
			}
		}
	}

	//5. Armies at the rally point become one
	int Main = -1;
	for (int i = 0; i < N; i++)
	{
		const AigArmy& A = In.Armies[i];
		Out[i].MergeInto = -1;
		if (B->Army[A.Id].State == AIG_GATHER
			&& AIG_Dist( A.X - In.RallyX, A.Y - In.RallyY ) <= kMergeDist
			&& ( Main < 0 || A.Power > In.Armies[Main].Power ))
		{
			Main = i;
		}
	}
	int MainPower = 0;
	int MainUnits = 0;
	for (int i = 0; i < N && Main >= 0; i++)
	{
		const AigArmy& A = In.Armies[i];
		if (B->Army[A.Id].State == AIG_GATHER
			&& AIG_Dist( A.X - In.RallyX, A.Y - In.RallyY ) <= kMergeDist)
		{
			MainPower += A.Power;
			MainUnits += A.Units;
			if (i != Main)
			{
				Out[i].MergeInto = In.Armies[Main].Id;
			}
		}
	}

	//Defenders standing together become one as well: at a landing place they
	//arrive in handfuls and would fight and die in handfuls
	for (int i = 0; i < N; i++)
	{
		const AigArmy& A = In.Armies[i];
		int Best = -1;
		for (int k = 0; k < N && B->Army[A.Id].State == AIG_DEFEND; k++)
		{
			const AigArmy& O = In.Armies[k];
			if (k == i || B->Army[O.Id].State != AIG_DEFEND || AIG_Dist( O.X - A.X, O.Y - A.Y ) > kMergeDist
				|| O.Power < A.Power || ( O.Power == A.Power && k > i )
				|| In.Distance( A.X, A.Y, O.X, O.Y, In.User ) < 0)
			{
				continue;
			}
			Best = Best < 0 || O.Power > In.Armies[Best].Power ? k : Best;
		}
		if (Best >= 0)
		{
			Out[i].MergeInto = In.Armies[Best].Id;
		}
	}
	//Not into an army that is merged away itself in the same moment
	for (int i = 0; i < N; i++)
	{
		for (int k = 0; k < N; k++)
		{
			if (Out[i].MergeInto >= 0 && In.Armies[k].Id == Out[i].MergeInto && Out[k].MergeInto >= 0)
			{
				Out[i].MergeInto = -1;
			}
		}
	}

	//6. Attack with the main army when there is a target it can take
	//The longer the game, the bigger the armies. While one attack is running,
	//a second front needs a force of its own.
	int& Wait = In.Front ? B->WaitFront : B->WaitSince;
	int MinUnits = kMinArmy + ( In.Tick / 500 > 80 ? 80 : In.Tick / 500 );
	if (In.Front && MinUnits > 80)
	{//The base stands next to the target, reinforcements are near
		MinUnits = 80;
	}
	MinUnits *= In.SizeFactor > 1 ? In.SizeFactor : 1;
	if (In.Diversion)
	{
		MinUnits = MinUnits * 2 / 3;
	}
	for (int i = 0; i < N; i++)
	{
		if (B->Army[In.Armies[i].Id].State == AIG_ATTACK)
		{
			MinUnits = MinUnits * 3 / 2;
			break;
		}
	}
	if (Main < 0 || MainUnits < MinUnits || Threat || In.Peace)
	{
		if (Main < 0 || MainUnits < MinUnits)
		{
			Wait = -1;
		}
	}
	else if (In.Stance != 1 && !In.Hold)
	{
		if (Wait < 0 || Wait > In.Tick)
		{
			Wait = In.Tick;
		}
		//First only with clear superiority. Whoever waits forever loses the
		//game too: accept less with time, and never send less than equals
		//against something that is defended.
		int Waited = In.Tick - Wait;
		int Percent = 170 - 60 * ( Waited > kPatience ? kPatience : Waited ) / kPatience;
		if (In.Stance == 2 || In.Diversion)
		{
			Percent -= 20;
		}
		if (In.Difficulty == 0)
		{
			Percent = Percent * 2 / 3;
		}
		if (Percent < 105 && In.Difficulty > 0)
		{
			Percent = 105;
		}
		int T = ChooseTarget( B, In, In.Armies[Main].Id, In.Armies[Main].X, In.Armies[Main].Y, MainPower, Percent );
		int Site = T;
		if (Site < 0 && In.MayBase && Waited > kPatience / 2)
		{//Too strong for an attack from here, but not for a siege: towers and
			//barracks in front of his town make up for the difference
			Site = ChooseTarget( B, In, In.Armies[Main].Id, In.Armies[Main].X, In.Armies[Main].Y, MainPower, 50 );
		}
		if (Site >= 0 && In.MayBase && In.Distance( In.Armies[Main].X, In.Armies[Main].Y,
			In.Spots[Site].X, In.Spots[Site].Y, In.User ) > kBaseDist)
		{
			B->SiteWish = 1;
			B->SiteX = In.Spots[Site].X;
			B->SiteY = In.Spots[Site].Y;
		}
		else if (T >= 0)
		{
			int Id = In.Armies[Main].Id;
			Say( In, "army %d (%d) attacks %d,%d, defence %d", Id, MainPower, In.Spots[T].X, In.Spots[T].Y,
				AIG_PowerNear( In, In.Spots[T].X, In.Spots[T].Y, kTargetArea, true ) );
			SetState( B, Id, AIG_ATTACK, In.Spots[T].X, In.Spots[T].Y, In.Tick );
			B->Army[Id].StartPower = MainPower;
			B->Army[Id].Since = In.Tick;
			Wait = -1;
			B->Launches++;
		}
		else if (In.WallX >= 0)
		{//The enemy has walled himself in: breach the wall
			int Id = In.Armies[Main].Id;
			if (!Taken( B, In, In.WallX, In.WallY, Id )
				&& NeedFor( B, In, In.WallX, In.WallY, Percent ) <= MainPower)
			{
				Say( In, "army %d (%d) goes for the wall at %d,%d", Id, MainPower, In.WallX, In.WallY, 0 );
				SetState( B, Id, AIG_ATTACK, In.WallX, In.WallY, In.Tick );
				B->Army[Id].StartPower = MainPower;
				B->Army[Id].Since = In.Tick;
				Wait = -1;
				B->Launches++;
			}
		}
	}

	for (int i = 0; i < N; i++)
	{
		AigArmyState* St = &B->Army[In.Armies[i].Id];
		if (St->State == AIG_GATHER || St->State == AIG_RETREAT)
		{
			St->X = In.RallyX;
			St->Y = In.RallyY;
		}
		Out[i].State = St->State;
		Out[i].X = St->X;
		Out[i].Y = St->Y;
	}
}

//----------------------------- Beyond the sea ------------------------------

static const int kBeachWait = 400;   //ticks to wait for the rest of the wave

void AIG_ThinkAway( AigBrain* B, const AigInput& In, AigOrder* Out )
{
	int N = In.NArmies;
	for (int i = 0; i < N; i++)
	{
		const AigArmy& A = In.Armies[i];
		AigArmyState* St = &B->Army[A.Id];
		Out[i].MergeInto = -1;
		if (( St->State != AIG_ATTACK && St->State != AIG_GATHER ) || ( St->State == AIG_GATHER && !St->X && !St->Y ))
		{//New, or was led from home before: stay where it is
			SetState( B, A.Id, AIG_GATHER, A.X, A.Y, In.Tick );
		}
		//Join the strongest neighbour; equal ones: the first
		int Best = -1;
		for (int k = 0; k < N; k++)
		{
			const AigArmy& O = In.Armies[k];
			if (k == i || AIG_Dist( O.X - A.X, O.Y - A.Y ) > kMergeDist
				|| O.Power < A.Power || ( O.Power == A.Power && k > i )
				|| In.Distance( A.X, A.Y, O.X, O.Y, In.User ) < 0)
			{
				continue;
			}
			if (Best < 0 || O.Power > In.Armies[Best].Power)
			{
				Best = k;
			}
		}
		Out[i].MergeInto = Best >= 0 ? In.Armies[Best].Id : -1;
	}
	//Not into an army that is merged away itself in the same moment
	for (int i = 0; i < N; i++)
	{
		for (int k = 0; k < N; k++)
		{
			if (Out[i].MergeInto >= 0 && In.Armies[k].Id == Out[i].MergeInto && Out[k].MergeInto >= 0)
			{
				Out[i].MergeInto = -1;
			}
		}
	}
	for (int i = 0; i < N; i++)
	{
		const AigArmy& A = In.Armies[i];
		AigArmyState* St = &B->Army[A.Id];
		int Enemy = AIG_PowerNear( In, A.X, A.Y, kLocal, true );
		bool Choose = false;
		if (St->State == AIG_GATHER)
		{
			Choose = Enemy > 0 || In.Tick - St->Since >= kBeachWait;
		}
		else
		{
			//Is there still something to take?
			bool Left = false;
			for (int k = 0; k < In.NSpots && !Left; k++)
			{
				const AigSpot& S = In.Spots[k];
				Left = ( S.Value > 0 || S.Power > 0 ) && AIG_Dist( S.X - St->X, S.Y - St->Y ) <= 2;
			}
			bool There = AIG_Dist( A.X - St->X, A.Y - St->Y ) <= kArrived;
			if (There && A.Power == St->SeenOwn && Enemy == St->SeenEnemy)
			{
				St->Quiet++;
			}
			else
			{
				St->Quiet = 0;
			}
			St->SeenOwn = A.Power;
			St->SeenEnemy = Enemy;
			if (St->Quiet >= 25)
			{//Nothing moves here any more: not again to this place for a while
				Remember( B, St->X, St->Y, 4 * A.Power, In.Tick );
			}
			Choose = !Left || St->Quiet >= 25 || In.Tick - St->Since > kMarchMax;
		}
		if (Choose && St->State == AIG_ATTACK && St->StartPower)
		{
			AIG_AddOp( B, St->X, St->Y, St->StartPower, A.Power, St->Quiet >= 25 || In.Tick - St->Since > kMarchMax ? AIG_GAVEUP : AIG_TAKEN, In.Tick );
			St->StartPower = 0;
		}
		if (Choose && !In.Peace && Out[i].MergeInto < 0)
		{
			//Nobody can go home, so the least bad place will do in the end
			int T = ChooseTarget( B, In, A.Id, A.X, A.Y, A.Power, 110 );
			for (int Percent = 70; T < 0 && Percent >= 0; Percent -= 35)
			{
				T = ChooseTarget( B, In, A.Id, A.X, A.Y, A.Power, Percent );
			}
			if (T >= 0)
			{
				Say( In, "landed army %d (%d) goes for %d,%d, value %d", A.Id, A.Power, In.Spots[T].X, In.Spots[T].Y, In.Spots[T].Value );
				SetState( B, A.Id, AIG_ATTACK, In.Spots[T].X, In.Spots[T].Y, In.Tick );
				St->Since = In.Tick;
				St->StartPower = A.Power;
			}
			else if (St->State == AIG_ATTACK)
			{
				SetState( B, A.Id, AIG_GATHER, A.X, A.Y, In.Tick );
			}
		}
		Out[i].State = St->State;
		Out[i].X = St->X;
		Out[i].Y = St->Y;
	}
}

int AIG_ChooseCoast( const AigInput& In, const AigBrain* B, const AigCoast* C, int N, int Power, int NearX, int NearY, int Reach )
{
	int Best = -1;
	int BestScore = 0;
	for (int i = 0; i < N; i++)
	{
		if (!C[i].Free)
		{
			continue;
		}
		if (NearX >= 0)
		{
			int D = AIG_Dist( C[i].X - NearX, C[i].Y - NearY );
			if (D <= Reach && 1000000 - D > BestScore && In.Distance( C[i].X, C[i].Y, NearX, NearY, In.User ) >= 0)
			{
				BestScore = 1000000 - D;
				Best = i;
			}
			continue;
		}
		int Defence = AIG_PowerNear( In, C[i].X, C[i].Y, kLocal + 2, true );
		if (B && In.Difficulty > 0)
		{
			Defence += AIG_MemoryAt( B, C[i].X, C[i].Y, In.Tick );
		}
		if (Defence * 100 > Power * 60)
		{//Whoever leaves a boat fights alone at first
			continue;
		}
		//What can be reached from here?
		int Value = 0;
		int NearestD = 0x7FFFFFFF;
		int Nearest = -1;
		for (int k = 0; k < In.NSpots; k++)
		{
			const AigSpot& S = In.Spots[k];
			int D = S.Value > 0 ? AIG_Dist( S.X - C[i].X, S.Y - C[i].Y ) : 1000;
			if (D > 40)
			{
				continue;
			}
			int V = S.Value * ( S.Nation == In.TargetNation ? 2 : 1 ) * ( Planned( B, In, S.X, S.Y ) ? 5 : 1 );
			Value += V * 20 / ( 10 + D );
			if (S.Building && D < NearestD && In.Distance( C[i].X, C[i].Y, S.X, S.Y, In.User ) >= 0)
			{
				NearestD = D;
				Nearest = k;
			}
		}
		if (Nearest < 0)
		{//A cliff, or another island
			continue;
		}
		int Behind = AIG_PowerNear( In, In.Spots[Nearest].X, In.Spots[Nearest].Y, kTargetArea, true );
		int P = Power > 0 ? Power : 1;
		int Score = 1 + Value * 100 / ( 50 + 100 * Defence / P + 60 * ( Behind > 4 * P ? 4 * P : Behind ) / P );
		if (NearestD < kShore && In.Difficulty > 0)
		{//Room for a base of our own is worth more than a short way
			Score = 1 + Score * ( NearestD + 1 ) / ( kShore + 1 );
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = i;
		}
	}
	return Best;
}

int AIG_MixPercent( int Class, const int* Own, const int* Enemy )
{
	if (Class < 0 || Class >= AIG_NCLASSES)
	{
		return 100;
	}
	int E = 0;
	int O = 0;
	for (int c = 0; c < AIG_NCLASSES; c++)
	{
		E += Enemy[c];
		O += Own[c];
	}
	//A mixed army for the start ...
	int Share[AIG_NCLASSES] = { 25, 35, 8, 7, 12, 8, 5 };
	if (E >= 15)
	{//... shifted against what the enemies really have (in percent of theirs)
		int Mel = Enemy[AIG_MELEE] * 100 / E;
		int Sho = ( Enemy[AIG_SHOOT] + Enemy[AIG_GREN] ) * 100 / E;
		int Cav = ( Enemy[AIG_LIGHTCAV] + Enemy[AIG_HEAVYCAV] + Enemy[AIG_DRAGOON] ) * 100 / E;
		int Art = Enemy[AIG_ART] * 100 / E;
		Share[AIG_MELEE] += Cav * 20 / 100;                          //screen against riders
		Share[AIG_SHOOT] += Cav * 35 / 100 + Mel * 20 / 100;         //bullets kill any rider
		Share[AIG_HEAVYCAV] += Sho * 25 / 100 + Art * 2;             //ride down shooters and guns
		Share[AIG_LIGHTCAV] += Art * 2;
		Share[AIG_ART] += ( Mel + Sho ) * 5 / 100;                   //against dense infantry
		if (Cav > 50)
		{
			Share[AIG_GREN] = 4;
		}
	}
	if (O < 20)
	{//Too few to speak of a composition
		return 100;
	}
	int Sum = 0;
	for (int c = 0; c < AIG_NCLASSES; c++)
	{
		Sum += Share[c];
	}
	//In tenths of a percent; +20 keeps small numbers from jumping
	int Want = Share[Class] * 1000 / Sum + 20;
	int Have = Own[Class] * 1000 / O + 20;
	int P = 100 * Want / Have;
	return P > 400 ? 400 : P;
}
