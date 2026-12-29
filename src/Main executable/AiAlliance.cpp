//=========================================================================//
//                       Alliances during the game                         //
//=========================================================================//
//Who is a friend is a matter of bit masks (NMask) of nations and objects,
//which the missions change in the middle of a game as well.
//
//  A human player offers an alliance to a computer player (key L). It costs
//  gold or another resource, more for a strong partner and for a rich buyer.
//  The computer refuses if the alliance would be too strong for everybody
//  else, or if there would be no enemy left.
//
//  Notice can be given at any time, the alliance ends a minute later.
//
//  Computer players who are enemies unite when somebody has been much
//  stronger than each of them for some minutes, under the same condition.
//
//Part of the synchronized simulation: only game state, tmtmt and integers.
//The masks are stored in saved games, the deadlines are not.

#include "ddini.h"
#include "ResFile.h"
#include "FastDraw.h"
#include "mgraph.h"
#include "mouse.h"
#include "menu.h"
#include "MapDiscr.h"
#include "multipl.h"
#include "fog.h"
#include "walls.h"
#include "Nature.h"
#include "Nucl.h"

#include "Megapolis.h"
#include <stdio.h>
#include <string.h>
#include "NewMon.h"
#include "StrategyResearch.h"
#include "TopoGraf.h"
#include "ActiveScenary.h"
#include "Safety.h"
#include "EinfoClass.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiAlliance.h"
#include "AiHelp.h"

extern City CITY[8];
extern int tmtmt;
extern const int kImportantMessageDisplayTime;
void AttackObjLink( OneObject* OBJ );
void WaterAttackLink( OneObject* OBJ );
void CreateTimedHintEx( char* s, int time, byte opt );
int GetShipForce( byte Usage );

static const int kMinute = 3500;            //ticks
static const int kMaxPercent = 160;         //an alliance may be this strong compared to its strongest enemy
static const int kStay = 5 * kMinute;       //nobody changes sides twice in this time
static const int kGrudge = 15 * kMinute;
static const int kNotice = kMinute;
static const int kUniteFrom = 12 * kMinute; //computer players do not unite in the opening
static const int kUniteAfter = 3 * kMinute;

static int Changed[8];                      //tick of the last change, or -1
static int Left[8][8];                      //[A][B]: A left B in this tick, or -1
static int Ends[8];                         //he leaves his allies in this tick, or -1
static int Pressed[8];                      //somebody is much stronger since, or -1
static int LastStep = -1;
static int Offered[8][8];                   //[A][B]: A offered B an alliance in this tick, or -1
static const int kOffer = 5 * kMinute;

void AIA_Reset( byte NI )
{
	if (NI > 7)
	{
		return;
	}
	Changed[NI] = -1;
	Ends[NI] = -1;
	Pressed[NI] = -1;
	for (int i = 0; i < 8; i++)
	{
		Left[NI][i] = -1;
		Offered[NI][i] = -1;
	}
	LastStep = -1;
}

bool AIA_Possible()
{
	return !SCENINF.hLib;
}

bool AIA_Friends( byte A, byte B )
{
	return A < 7 && B < 7 && ( A == B || ( NATIONS[A].NMask & NATIONS[B].NMask ) );
}

bool AIA_Alive( byte NI )
{
	return NI < 7 && NtNUnits[NI] > 0 && NATIONS[NI].VictState != 1;
}

static void Say( int NI, const char* Text )
{
	char t[256];
	strncpy( t, Text, 255 );
	t[255] = 0;
	CreateTimedHintEx( t, kImportantMessageDisplayTime, 32 );
	char l[300];
	sprintf( l, "alliance: %s", t );
	AIG_Note( byte( NI ), l );
}

//Nations have no names that tell them apart in a game against computers
static void NameOf( int NI, char* Out )
{
	sprintf( Out, "%s %d", NATIONS[NI].AI_Enabled ? "computer" : "player", NI + 1 );
}

void AIA_Name( int NI, char* Out )
{
	NameOf( NI, Out );
}

void AIA_Tell( int NI, const char* Text )
{
	if (AIA_Friends( NatRefTBL[MyNation], byte( NI ) ))
	{//Only the screen differs between the machines, not the game
		Say( NI, Text );
		return;
	}
	char l[300];
	sprintf( l, "alliance: %.250s", Text );
	AIG_Note( byte( NI ), l );
}

int AIA_Ending( byte NI )
{
	return NI < 7 && Ends[NI] >= 0 ? 1 + ( Ends[NI] > tmtmt ? ( Ends[NI] - tmtmt ) / kMinute : 0 ) : 0;
}

//Soldiers, towers, ships, and what they can be replaced with
static void Strengths( int* S );
void AIA_Strengths( int* S )
{
	Strengths( S );
}

static void Strengths( int* S )
{
	for (int i = 0; i < 8; i++)
	{
		S[i] = 0;
	}
	for (int MID = 0; MID < MAXOBJECT; MID++)
	{
		OneObject* OB = Group[MID];
		if (!OB || OB->NNUM > 6 || ( OB->Sdoxlo && !OB->Hidden ) || OB->newMons->Wall)
		{
			continue;
		}
		NewMonster* NM = OB->newMons;
		int P = 0;
		if (NM->LockType)
		{
			P = NM->Transport ? 10 : GetShipForce( NM->Usage ) * 10;
		}
		else if (NM->Peasant)
		{
			P = 6;
		}
		else if (NM->Building)
		{
			P = NM->Usage == TowerID ? AIG_TowerPower() / 2 : ( NM->Usage == FieldID ? 0 : 40 );
		}
		else
		{
			P = AIG_UnitPower( AIG_ClassOf( NM ), OB->MaxLife );
		}
		S[OB->NNUM] += P;
	}
	for (int i = 0; i < 7; i++)
	{//A treasury without a town helps only a little
		int G = XRESRC( i, GoldID ) / 1000;
		G = G < 0 ? 0 : ( G > 1000 ? 1000 : G );
		S[i] += S[i] || NtNUnits[i] ? G : 0;
	}
}

//All living nations on the side of A, as bits
static int SideOf( int A )
{
	int M = 1 << A;
	for (int i = 0; i < 7; i++)
	{
		M |= AIA_Friends( byte( A ), byte( i ) ) ? 1 << i : 0;
	}
	return M;
}

static int Sum( const int* S, int Side )
{
	int P = 0;
	for (int i = 0; i < 7; i++)
	{
		P += ( Side >> i ) & 1 && AIA_Alive( byte( i ) ) ? S[i] : 0;
	}
	return P;
}

//Is there a human player on side B who is not on side A? He would have to be
//asked first.
static bool ForeignHuman( int SideA, int SideB )
{
	for (int i = 0; i < 7; i++)
	{
		if (( SideB >> i ) & 1 && !( ( SideA >> i ) & 1 ) && !NATIONS[i].AI_Enabled && AIA_Alive( byte( i ) ))
		{
			return true;
		}
	}
	return false;
}

//The strongest side that would be against this one; -1 = nobody
static int StrongestEnemy( const int* S, int Side )
{
	int Best = -1;
	for (int i = 0; i < 7; i++)
	{
		if (( Side >> i ) & 1 || !AIA_Alive( byte( i ) ))
		{
			continue;
		}
		int P = Sum( S, SideOf( i ) & ~Side );
		Best = P > Best ? P : Best;
	}
	return Best;
}

static bool Recent( int Tick, int Time )
{
	return Tick >= 0 && tmtmt >= Tick && tmtmt - Tick < Time;
}

static int Judge( const int* S, int A, int B, AiaOffer* Out )
{
	if (A > 6 || B > 6 || A == B || !AIA_Possible() || !AIA_Alive( byte( A ) ) || !AIA_Alive( byte( B ) ))
	{
		return AIA_NOT_POSSIBLE;
	}
	Out->We = Sum( S, SideOf( A ) );
	Out->They = Sum( S, SideOf( B ) );
	if (AIA_Friends( byte( A ), byte( B ) ))
	{
		Out->Rest = StrongestEnemy( S, SideOf( A ) );
		return AIA_ALLIED;
	}
	const int Side = SideOf( A ) | SideOf( B );
	Out->Rest = StrongestEnemy( S, Side );
	if (Out->Rest < 0)
	{
		return AIA_NO_ENEMY;
	}
	if (Out->We + Out->They > Out->Rest / 100 * kMaxPercent)
	{
		return AIA_TOO_STRONG;
	}
	if (Recent( Left[A][B], kGrudge ))
	{
		return AIA_BROKEN;
	}
	if (Recent( Changed[A], kStay ) || Recent( Changed[B], kStay ) || Ends[A] >= 0 || Ends[B] >= 0)
	{
		return AIA_TOO_SOON;
	}
	return AIA_OK;
}

static int PriceOf( const int* S, int A, int B, int Res )
{
	int P = 3000 + 2 * S[B];
	if (Res != GoldID && Res != IronID && Res != CoalID)
	{//Easier to come by
		P *= 2;
	}
	int Stock = XRESRC( A, Res );
	P += Stock > 0 ? Stock / 10 : 0;
	return ( P + 99 ) / 100 * 100;
}

void AIA_Ask( byte NI, byte With, byte Res, AiaOffer* Out )
{
	memset( Out, 0, sizeof( *Out ) );
	int S[8];
	Strengths( S );
	Out->Answer = Judge( S, NI, With, Out );
	if (Out->Answer == AIA_OK && ( !NATIONS[With].AI_Enabled || ForeignHuman( SideOf( NI ), SideOf( With ) ) ))
	{
		Out->Answer = AIA_NOT_POSSIBLE;
	}
	if (With < 7 && NI < 7 && Res < 8)
	{
		Out->Price = PriceOf( S, NI, With, Res );
		if (Recent( Offered[With][NI], kOffer ))
		{//His own idea
			Out->Price = ( Out->Price / 2 + 99 ) / 100 * 100;
		}
		if (Out->Answer == AIA_OK && XRESRC( NI, Res ) < Out->Price)
		{
			Out->Answer = AIA_TOO_POOR;
		}
		int E = Ends[NI] >= 0 ? Ends[NI] : Ends[With];
		Out->Ending = E >= 0 ? 1 + ( E > tmtmt ? ( E - tmtmt ) / kMinute : 0 ) : 0;
	}
}

//-------------------------------------------------------------------------//

//The masks of the nations have changed: objects, running attacks, and all
//that the computer players know about their enemies
static void Apply( int Side )
{
	for (int MID = 0; MID < MAXOBJECT; MID++)
	{
		OneObject* OB = Group[MID];
		if (OB && OB->NNUM < 7)
		{
			OB->NMask = NATIONS[OB->NNUM].NMask;
		}
	}
	for (int MID = 0; MID < MAXOBJECT; MID++)
	{//Nobody goes on shooting at his new friend
		OneObject* OB = Group[MID];
		if (!OB || OB->Sdoxlo || !OB->LocalOrder || OB->EnemyID == 0xFFFF
			|| ( OB->LocalOrder->DoLink != &AttackObjLink && OB->LocalOrder->DoLink != &WaterAttackLink ))
		{
			continue;
		}
		OneObject* EOB = Group[OB->EnemyID];
		if (EOB && ( EOB->NMask & OB->NMask ))
		{
			OB->DeleteLastOrder();
			OB->EnemyID = 0xFFFF;
			OB->EnemySN = 0xFFFF;
		}
	}
	GNFO.Clear();
	GNFO.Setup();
	for (int MID = 0; MID < MAXOBJECT; MID++)
	{
		OneObject* OB = Group[MID];
		if (OB && !OB->Sdoxlo && OB->Ready && OB->newMons->Usage == TowerID)
		{
			GNFO.AddTow( OB );
		}
	}
	//The generals concerned judge the situation anew, the others go on
	for (int i = 0; i < 7; i++)
	{
		if (NATIONS[i].AI_Enabled && ( ( Side >> i ) & 1 ))
		{
			AIG_NewSides( byte( i ) );
		}
	}
}

static void Unite( int A, int B )
{
	int Side = 0;
	for (int i = 0; i < 7; i++)
	{//Also those who are dead, so that nothing is left over from old friendships
		if (AIA_Friends( byte( A ), byte( i ) ) || AIA_Friends( byte( B ), byte( i ) ))
		{
			Side |= 1 << i;
		}
	}
	for (int i = 0; i < 7; i++)
	{
		if (( Side >> i ) & 1)
		{
			NATIONS[i].NMask = byte( Side );
			Changed[i] = tmtmt;
			Ends[i] = -1;
			Pressed[i] = -1;
		}
	}
	Apply( Side );
}

static void Leave( int A )
{
	Ends[A] = -1;
	bool Any = false;
	int Side = 1 << A;
	for (int i = 0; i < 7; i++)
	{
		if (i != A && AIA_Friends( byte( A ), byte( i ) ))
		{
			Any = true;
			Side |= 1 << i;
			Left[A][i] = tmtmt;
		}
	}
	if (!Any)
	{
		return;
	}
	for (int i = 0; i < 7; i++)
	{
		if (i != A)
		{
			NATIONS[i].NMask = byte( ( NATIONS[i].NMask & ~( 1 << A ) ) | ( 1 << i ) );
		}
	}
	NATIONS[A].NMask = byte( 1 << A );
	Changed[A] = tmtmt;
	Apply( Side );
	char n[40], t[160];
	NameOf( A, n );
	sprintf( t, "%s has left the alliance", n );
	Say( A, t );
}

void DoCmdAlliance( byte NI, byte Kind, byte With, byte Res )
{
	if (Kind == 2)
	{
		if (NI < 7 && !NATIONS[NI].AI_Enabled && AIA_Possible())
		{
			AIH_Call( NI );
		}
		return;
	}
	if (NI > 6 || With > 6 || Res > 5 || NATIONS[NI].AI_Enabled || !NATIONS[With].AI_Enabled || !AIA_Possible())
	{
		return;
	}
	char a[40], b[40], t[200];
	NameOf( NI, a );
	NameOf( With, b );
	if (Kind == 1)
	{
		if (AIA_Friends( NI, With ) && NI != With && Ends[NI] < 0)
		{
			Ends[NI] = tmtmt + kNotice;
			sprintf( t, "%s leaves the alliance with %s in one minute", a, b );
			Say( NI, t );
		}
		return;
	}
	//Judged again: between the click and now things may have changed
	AiaOffer O;
	AIA_Ask( NI, With, Res, &O );
	if (O.Answer != AIA_OK)
	{
		return;
	}
	AddXRESRC( NI, Res, -O.Price );
	AddXRESRC( With, Res, O.Price );
	Unite( NI, With );
	sprintf( t, "%s and %s are allies now", a, b );
	Say( NI, t );
}

//-------------------------------------------------------------------------//

//May A propose an alliance to B?
static bool MayPropose( const int* S, int A, int B )
{
	AiaOffer O;
	memset( &O, 0, sizeof( O ) );
	if (Judge( S, A, B, &O ) != AIA_OK || Recent( Offered[A][B], 2 * kOffer ))
	{
		return false;
	}
	if (!NATIONS[B].AI_Enabled)
	{//His human friends would have to agree as well
		return !ForeignHuman( SideOf( A ), SideOf( B ) & ~( 1 << B ) ) && !ForeignHuman( SideOf( B ), SideOf( A ) );
	}
	return AIG_MayUnite() && !ForeignHuman( 0, SideOf( A ) ) && !ForeignHuman( 0, SideOf( B ) );
}

int AIA_PossibleAllies( byte NI )
{
	int S[8];
	Strengths( S );
	int M = 0;
	for (int i = 0; i < 7; i++)
	{
		M |= NI < 7 && MayPropose( S, NI, i ) ? 1 << i : 0;
	}
	return M;
}

//The richer one helps the other
static void HelpPoor( int A, int B )
{
	const int Rich = XRESRC( A, GoldID ) >= XRESRC( B, GoldID ) ? A : B;
	const int Poor = Rich == A ? B : A;
	const int Gift = XRESRC( Rich, GoldID ) / 10;
	if (Gift > 0)
	{
		AddXRESRC( Rich, GoldID, -Gift );
		AddXRESRC( Poor, GoldID, Gift );
	}
}

void AIA_Propose( byte NI, byte With )
{
	if (NI > 6 || With > 6 || !NATIONS[NI].AI_Enabled)
	{
		return;
	}
	int S[8];
	Strengths( S );
	if (!MayPropose( S, NI, With ))
	{
		return;
	}
	Offered[NI][With] = tmtmt;
	char a[40], b[40], t[200];
	NameOf( NI, a );
	NameOf( With, b );
	if (!NATIONS[With].AI_Enabled)
	{
		sprintf( t, "%s offers %s an alliance at half price for 5 minutes (key L)", a, b );
		Say( NI, t );
		return;
	}
	HelpPoor( NI, With );
	Unite( NI, With );
	sprintf( t, "%s and %s are allies now", a, b );
	Say( NI, t );
}

//Two weak computer players who are not friends of each other
static void UniteWeak( const int* S )
{
	int Top = -1;
	int TopP = 0;
	for (int i = 0; i < 7; i++)
	{
		int P = AIA_Alive( byte( i ) ) ? Sum( S, SideOf( i ) ) : 0;
		if (P > TopP)
		{
			TopP = P;
			Top = i;
		}
	}
	int BestA = -1;
	int BestB = -1;
	int BestP = 0;
	for (int i = 0; i < 7; i++)
	{
		const bool Weak = Top >= 0 && AIA_Alive( byte( i ) ) && NATIONS[i].AI_Enabled && CITY[i].Difficulty > 0
			&& !ForeignHuman( 0, SideOf( i ) )
			&& !AIA_Friends( byte( i ), byte( Top ) ) && Sum( S, SideOf( i ) ) < TopP / 100 * 75;
		if (!Weak)
		{
			Pressed[i] = -1;
			continue;
		}
		if (Pressed[i] < 0)
		{
			Pressed[i] = tmtmt;
		}
	}
	for (int a = 0; a < 7; a++)
	{
		for (int b = a + 1; b < 7; b++)
		{
			if (Pressed[a] < 0 || Pressed[b] < 0 || tmtmt - Pressed[a] < kUniteAfter || tmtmt - Pressed[b] < kUniteAfter)
			{
				continue;
			}
			AiaOffer O;
			memset( &O, 0, sizeof( O ) );
			if (Judge( S, a, b, &O ) == AIA_OK && O.We + O.They > BestP)
			{
				BestP = O.We + O.They;
				BestA = a;
				BestB = b;
			}
		}
	}
	if (BestA < 0)
	{
		return;
	}
	HelpPoor( BestA, BestB );
	char a[40], b[40], t[200];
	NameOf( BestA, a );
	NameOf( BestB, b );
	Unite( BestA, BestB );
	sprintf( t, "%s and %s have united against their strongest enemy", a, b );
	Say( BestA, t );
}

void AIA_Step( byte NI )
{
	if (!AIG_Active( NI ) || ( LastStep >= 0 && tmtmt >= LastStep && tmtmt - LastStep < 256 ))
	{
		return;
	}
	LastStep = tmtmt;
	for (int i = 0; i < 7; i++)
	{
		if (Ends[i] >= 0 && tmtmt >= Ends[i])
		{
			Leave( i );
			return;
		}
	}
	if (tmtmt < kUniteFrom || !AIG_MayUnite())
	{
		return;
	}
	int S[8];
	Strengths( S );
	UniteWeak( S );
}
