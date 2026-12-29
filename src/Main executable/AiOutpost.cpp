//=========================================================================//
//      Forward base of a computer player: siege instead of a long march   //
//=========================================================================//
//A good player does not send one troop after the other across the map. He
//takes a place in front of the enemy town, builds towers and barracks there
//and trains his soldiers where they are needed. That is what this file does
//for the general (AiGeneral.cpp):
//
//  planned   the general has chosen a place, the army marches or sails there
//  held      somebody is there: peasants build a tower and at the same time
//            a stable, then more towers, an artillery depot for the siege,
//            and the slow barracks after them.
//            Nobody waits for ferries that are late. New soldiers gather here.
//  ready     a tower and a stable or barracks stand: the attacks start here
//
//When there is nothing left to take around, the base moves on. When it is
//lost, the general remembers how strong the enemy was and tries again later,
//elsewhere.
//
//Part of the synchronized simulation: only game state, tmtmt, rando() and
//integers. Not saved: after loading, AIO_Find finds the buildings of the
//base again.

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
#include "Newai.h"
#include "TopoGraf.h"
#include "ActiveScenary.h"
#include "AiDirector.h"
#include "AiGeneral.h"
#include "AiEconomy.h"
#include "AiOutpost.h"
#include "AiRefuge.h"

extern int tmtmt;
extern City CITY[8];
void BuildObjLink( OneObject* OBJ );
int GetTopology( int x, int y );

static const int kArea = 13;            //cells around the base that belong to it
static const int kPioneers = 20;
static const int kHands = 7;            //pioneers per building site
static const int kMinHome = 40;         //peasants that stay at home
static const int kHoldPower = 180;      //soldiers of a base that can be left alone
static const int kFootPower = 60;       //a handful is enough to begin
static const int kLostTicks = 900;      //nobody there for this long = lost
static const int kMarchTicks = 12000;   //nobody got there in this time = given up
static const int kVoyage = 30000;       //the same with men on board, waiting included
static const int kSiteTicks = 64;       //pause between two attempts to find a place

enum { BASE_NONE = 0, BASE_PLANNED, BASE_HELD };

struct AioBase
{
	int State;
	bool Sea;
	int X, Y;                           //cells of 256 pixels
	int BeachX, BeachY;
	int Planned;                        //tick; begins anew while men are on board
	int First;                          //tick of the plan itself
	int Since;                          //tick when the soldiers came
	int Empty;                          //nobody there since this tick, or -1
	int Next;                           //no new base before this tick
	int NextSite;
	int Tries;
	bool Adopted;                       //looked for a base from a saved game
	int Seen;                           //enemy strength in the last fight
	//What stands there
	int Towers, Foot, Horse, Guns, Sites, Trained;
	const char* Why;                    //why nothing new is being built
	word Men[kPioneers], MenSN[kPioneers];
};
static AioBase Base[8];

void AIO_Reset( byte NI )
{
	if (NI > 7)
	{
		return;
	}
	memset( &Base[NI], 0, sizeof( Base[NI] ) );
	Base[NI].Empty = -1;
	memset( Base[NI].Men, 0xFF, sizeof( Base[NI].Men ) );
}

void AIO_Plan( City* CT, int x, int y, bool Sea, int bx, int by )
{
	AioBase* B = &Base[CT->NI];
	B->State = BASE_PLANNED;
	B->Sea = Sea;
	B->X = x;
	B->Y = y;
	B->BeachX = bx;
	B->BeachY = by;
	B->Planned = tmtmt;
	B->First = tmtmt;
	B->Since = 0;
	B->Empty = -1;
	B->NextSite = 0;
	B->Tries = 0;
	B->Seen = 0;
	B->Why = NULL;
	B->Towers = B->Foot = B->Horse = B->Guns = B->Sites = B->Trained = 0;
	char t[120];
	sprintf( t, "base: planned at %d,%d, %s", x, y, Sea ? "over the sea" : "on land" );
	AIG_Note( byte( CT->NI ), t );
}

void AIO_Pause( byte NI, int Ticks )
{
	if (NI < 8)
	{
		Base[NI].Next = tmtmt + Ticks;
	}
}

bool AIO_MayPlan( byte NI )
{
	return NI < 7 && Base[NI].State == BASE_NONE && Base[NI].Next <= tmtmt && CITY[NI].Difficulty > 0
		&& !AIR_Active( NI ); //first the own town
}

bool AIO_Active( byte NI )
{
	return NI < 7 && Base[NI].State != BASE_NONE;
}

bool AIO_Sea( byte NI )
{
	return AIO_Active( NI ) && Base[NI].Sea;
}

bool AIO_Held( byte NI )
{
	return NI < 7 && Base[NI].State == BASE_HELD;
}

//A stable or barracks stands there and can train soldiers
bool AIO_Trains( byte NI )
{
	return AIO_Held( NI ) && Base[NI].Trained > 0;
}

bool AIO_Ready( byte NI )
{
	return AIO_Held( NI ) && Base[NI].Towers > 0 && Base[NI].Trained > 0;
}

int AIO_Age( byte NI )
{
	return AIO_Held( NI ) ? tmtmt - Base[NI].Since : 0;
}

bool AIO_Place( byte NI, int* x, int* y )
{
	if (!AIO_Active( NI ))
	{
		return false;
	}
	*x = Base[NI].X;
	*y = Base[NI].Y;
	return true;
}

bool AIO_Beach( byte NI, int* x, int* y )
{
	if (!AIO_Sea( NI ))
	{
		return false;
	}
	*x = Base[NI].BeachX;
	*y = Base[NI].BeachY;
	return true;
}

bool AIO_Near( byte NI, int x, int y )
{
	return AIO_Active( NI ) && AIG_Dist( x - Base[NI].X, y - Base[NI].Y ) <= kArea;
}

int AIO_Towers( byte NI )
{
	return AIO_Active( NI ) ? Base[NI].Towers : 0;
}

//-------------------------------------------------------------------------//
//                                Pioneers                                 //
//-------------------------------------------------------------------------//

static OneObject* Pioneer( const AioBase* B, int i, int NI )
{
	OneObject* OB = B->Men[i] != 0xFFFF ? Group[B->Men[i]] : NULL;
	if (!OB || OB->Serial != B->MenSN[i] || OB->NNUM != NI || ( OB->Sdoxlo && !OB->Hidden ) || OB->BrigadeID != 0xFFFF)
	{
		return NULL;
	}
	return OB;
}

bool AIO_IsPioneer( OneObject* OB )
{
	if (OB->NNUM > 6)
	{
		return false;
	}
	const AioBase* B = &Base[OB->NNUM];
	for (int i = 0; i < kPioneers; i++)
	{
		if (B->Men[i] == OB->Index && B->MenSN[i] == OB->Serial)
		{
			return true;
		}
	}
	return false;
}

static bool AddPioneer( AioBase* B, OneObject* OB )
{
	for (int i = 0; i < kPioneers; i++)
	{
		if (B->Men[i] == 0xFFFF)
		{
			B->Men[i] = OB->Index;
			B->MenSN[i] = OB->Serial;
			OB->DoNotCall = true;
			OB->NoBuilder = true;
			return true;
		}
	}
	return false;
}

static int CountPioneers( City* CT )
{
	AioBase* B = &Base[CT->NI];
	int N = 0;
	for (int i = 0; i < kPioneers; i++)
	{
		if (Pioneer( B, i, CT->NI ))
		{
			N++;
		}
		else
		{//Dead, captured, or somebody else has taken him
			B->Men[i] = 0xFFFF;
		}
	}
	return N;
}

void AIO_Release( City* CT, OneObject* OB )
{
	AioBase* B = &Base[CT->NI];
	for (int i = 0; i < kPioneers; i++)
	{
		if (B->Men[i] == OB->Index && B->MenSN[i] == OB->Serial)
		{
			B->Men[i] = 0xFFFF;
		}
	}
	if (OB->BrigadeID == 0xFFFF)
	{
		OB->Borg = 1;
		CT->Free.AddObject( OB );
	}
	OB->DoNotCall = false;
	OB->NoBuilder = false;
}

OneObject* AIO_NextPioneer( City* CT )
{
	int NI = CT->NI;
	AioBase* B = &Base[NI];
	if (B->State == BASE_NONE || AIR_Active( byte( NI ) ) || CT->UnitAmount[CT->Nat->UID_PEASANT] < kMinHome || CountPioneers( CT ) >= kPioneers)
	{
		return NULL;
	}
	int Home = AIG_TopAt( CT->CenterX >> 1, CT->CenterY >> 1 );
	Brigade* From[4] = { &CT->Free, &CT->OnWood, &CT->OnField, &CT->OnStone };
	for (int k = 0; k < 4; k++)
	{
		Brigade* BR = From[k];
		for (int j = BR->NMemb - 1; j >= 0; j--)
		{
			OneObject* OB = BR->Memb[j] != 0xFFFF ? Group[BR->Memb[j]] : NULL;
			if (!OB || OB->Serial != BR->MembSN[j] || OB->Sdoxlo || OB->Hidden || OB->UnlimitedMotion || !OB->newMons->Peasant
				|| !AIG_Linked( Home, GetTopology( OB->RealX >> 4, OB->RealY >> 4 ) ))
			{
				continue;
			}
			CT->UnRegisterNewUnit( OB );
			if (OB->BrigadeID != 0xFFFF || !AddPioneer( B, OB ))
			{
				return NULL;
			}
			return OB;
		}
	}
	return NULL;
}

//-------------------------------------------------------------------------//
//                                Building                                 //
//-------------------------------------------------------------------------//

//The building he has orders to work on, or 0xFFFF
static word SiteOf( OneObject* OB )
{
	for (Order1* O = OB->LocalOrder; O; O = O->NextOrder)
	{
		if (O->DoLink == &BuildObjLink)
		{
			return O->info.BuildObj.ObjIndex;
		}
	}
	return 0xFFFF;
}

static bool Builds( OneObject* OB )
{
	return SiteOf( OB ) != 0xFFFF;
}

//What the base needs next, in this order
static int NextKind( const AioBase* B, int n )
{
	static const struct { signed char Kind, Have; } Plan[] = {
		{ AIE_TOWER, 1 }, { AIE_HORSE, 1 }, { AIE_TOWER, 3 }, { AIE_GUNS, 1 },
		{ AIE_FOOT, 1 }, { AIE_TOWER, 4 }, { AIE_HORSE, 2 }, { AIE_TOWER, 6 }, { AIE_FOOT, 2 }
	};
	for (int i = 0; i < int( sizeof( Plan ) / sizeof( Plan[0] ) ); i++)
	{
		int Have = Plan[i].Kind == AIE_TOWER ? B->Towers : ( Plan[i].Kind == AIE_FOOT ? B->Foot
			: ( Plan[i].Kind == AIE_HORSE ? B->Horse : B->Guns ) );
		if (Have < Plan[i].Have && n-- == 0)
		{
			return Plan[i].Kind;
		}
	}
	return -1;
}

//Two of three pioneers build towers, the third one everything else
static bool Mason( int i )
{
	return i % 3 != 2;
}

//The site for pioneer i: first his trade, then wherever there is room. Only
//nine can work at a tower, more of them would just stand around.
static int SiteFor( City* CT, int i, const word* Site, int NSites, const int* Hands )
{
	for (int pass = 0; pass < 2; pass++)
	{
		for (int k = 0; k < NSites; k++)
		{
			if (Hands[k] < kHands
				&& ( pass || ( AIE_KindOf( CT, Group[Site[k]]->NIndex ) == AIE_TOWER ) == Mason( i ) ))
			{
				return k;
			}
		}
	}
	return NSites ? i % NSites : -1;
}

//Somebody holds the place: build and repair
static void Work( City* CT, const word* Site, int NSites, const word* Broken, int NBroken, int Enemy, int Own )
{
	int NI = CT->NI;
	AioBase* B = &Base[NI];
	int Here = 0;
	int Hands[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	for (int i = 0; i < kPioneers; i++)
	{
		OneObject* OB = Pioneer( B, i, NI );
		word S = OB ? SiteOf( OB ) : 0xFFFF;
		for (int k = 0; k < NSites && S != 0xFFFF; k++)
		{
			Hands[k] += Site[k] == S;
		}
	}
	for (int i = 0; i < kPioneers; i++)
	{
		OneObject* OB = Pioneer( B, i, NI );
		if (!OB || OB->Hidden || OB->UnlimitedMotion)
		{
			continue;
		}
		OB->DoNotCall = true;
		OB->NoBuilder = true;
		int D = AIG_Dist( ( OB->RealX >> 12 ) - B->X, ( OB->RealY >> 12 ) - B->Y );
		if (D > kArea)
		{//On the way
			if (!OB->LocalOrder && AIG_Linked( AIG_TopAt( B->X, B->Y ), GetTopology( OB->RealX >> 4, OB->RealY >> 4 ) ))
			{
				OB->UnBlockUnit();
				OB->NewMonsterSmartSendTo( ( B->X << 8 ) + 128, ( B->Y << 8 ) + 128, 0, 0, 128 + 16, 0 );
			}
			continue;
		}
		Here++;
		if (Builds( OB ))
		{
			continue;
		}
		const int At = SiteFor( CT, i, Site, NSites, Hands );
		word Goal = At >= 0 ? Site[At] : ( NBroken ? Broken[i % NBroken] : 0xFFFF );
		if (Goal != 0xFFFF)
		{
			OB->UnBlockUnit();
			if (OB->BuildObj( Goal, 128 + 16, true, 0 ) && At >= 0)
			{
				Hands[At]++;
			}
		}
	}
	//Every order reserves a place at the site, so that not all go to the same
	//one. They must be given back, or the site is soon walled in and the
	//peasants only stand around it.
	for (int k = 0; k < NSites; k++)
	{
		OneObject* S = Group[Site[k]];
		S->ClearBuildPt();
		if (AIE_SiteStalled( S, 500 ) && AIE_RestartSite( S ))
		{
			char t[120];
			sprintf( t, "base: site at %d,%d makes no progress, new orders", S->RealX >> 12, S->RealY >> 12 );
			AIG_Note( byte( NI ), t );
		}
	}
	for (int k = 0; k < NBroken; k++)
	{
		Group[Broken[k]]->ClearBuildPt();
	}
	//The next building. Nobody digs foundations in the middle of a battle, but
	//without a tower it does not get better by waiting either: dare more and more.
	int Dare = 7;
	if (!B->Towers)
	{
		Dare += ( tmtmt - B->Since ) / 100;
		Dare = Dare > 25 ? 25 : Dare;
	}
	const int MaxSites = Here < 5 ? 1 : ( Here < 12 ? 2 : 3 );
	B->Why = !Here ? "no pioneers" : ( NSites >= MaxSites ? "busy" : ( Enemy * 10 > Own * Dare && Enemy > 30 ? "enemy too strong" : NULL ) );
	if (B->Why)
	{
		return;
	}
	B->Why = "no money or no place";
	if (B->NextSite > tmtmt)
	{
		return;
	}
	B->NextSite = tmtmt + kSiteTicks;
	int ex = B->X;
	int ey = B->Y;
	int D = AIG_NearestEnemy( byte( NI ), B->X, B->Y, &ex, &ey );
	for (int n = 0; n < 9; n++)
	{
		int Kind = NextKind( B, n );
		if (Kind < 0)
		{
			return;
		}
		int U = AIE_BaseBuilding( CT, Kind );
		if (U < 0)
		{//Not possible or too expensive now: the next one
			continue;
		}
		//Towers towards the enemy, barracks behind them. Cells of 128 pixels.
		int cx = B->X * 2;
		int cy = B->Y * 2;
		if (D > 0)
		{
			int Step = Kind == AIE_TOWER ? 4 : -4;
			cx += ( ex - B->X ) * Step / D;
			cy += ( ey - B->Y ) * Step / D;
		}
		int r0 = ( B->Tries % 5 ) * 2;
		int IDX = AIE_PlaceAt( CT, word( U ), cx, cy, r0, r0 + 6 );
		if (IDX < 0)
		{
			B->Tries++;
			continue;
		}
		B->Tries = 0;
		B->Why = NULL;
		char t[120];
		sprintf( t, "base: builds %s at %d,%d", Kind == AIE_TOWER ? "a tower" : ( Kind == AIE_FOOT ? "barracks"
			: ( Kind == AIE_HORSE ? "a stable" : "an artillery depot" ) ), Group[IDX]->RealX >> 12, Group[IDX]->RealY >> 12 );
		AIG_Note( byte( NI ), t );
		bool Same = false;              //another site for the same trade?
		for (int k = 0; k < NSites; k++)
		{
			Same = Same || ( AIE_KindOf( CT, Group[Site[k]]->NIndex ) == AIE_TOWER ) == ( Kind == AIE_TOWER );
		}
		for (int i = 0; i < kPioneers; i++)
		{
			OneObject* OB = Pioneer( B, i, NI );
			if (!OB || OB->Hidden || OB->UnlimitedMotion || !AIO_Near( byte( NI ), OB->RealX >> 12, OB->RealY >> 12 ))
			{
				continue;
			}
			//Those whose trade it is leave the site where they only helped, and
			//everybody for whom there is no room at the old one
			const bool Mine = Mason( i ) == ( Kind == AIE_TOWER );
			const word S = SiteOf( OB );
			int At = -1;
			for (int k = 0; k < NSites; k++)
			{
				At = Site[k] == S ? k : At;
			}
			if (S == 0xFFFF || ( Mine && !Same ) || ( At >= 0 && Hands[At] > kHands ))
			{
				if (At >= 0)
				{
					Hands[At]--;
				}
				OB->UnBlockUnit();
				OB->BuildObj( word( IDX ), 128 + 16, true, 0 );
			}
		}
		Group[IDX]->ClearBuildPt();
		return;
	}
}

//A base from a saved game, or barracks captured far from home
static void Adopt( City* CT )
{
	int NI = CT->NI;
	AioBase* B = &Base[NI];
	int hx = CT->CenterX >> 1;
	int hy = CT->CenterY >> 1;
	int Home = AIG_TopAt( hx, hy );
	if (CT->Difficulty == 0 || Home < 0)
	{
		return;
	}
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || !OB->NewBuilding || !OB->Ready || !AID_IsArmyProducer( CT->Nat, OB->NIndex ))
		{
			continue;
		}
		int x = OB->RealX >> 12;
		int y = OB->RealY >> 12;
		int ex, ey;
		int Top = AIG_TopAt( x, y );
		if (Top < 0 || AIG_NearestEnemy( byte( NI ), x, y, &ex, &ey ) < 0)
		{
			continue;
		}
		const bool Sea = !AIG_Linked( Home, Top );
		if (!Sea && ( AIG_Overseas( byte( NI ) ) || AIG_Dist( x - hx, y - hy ) < 45 ))
		{
			continue;
		}
		AIO_Plan( CT, x, y, Sea, x, y );
		for (int k = 0; k < NU; k++)
		{
			OneObject* P = Units[k] != 0xFFFF ? Group[Units[k]] : NULL;
			if (P && P->NNUM == NI && !P->Sdoxlo && P->newMons->Peasant && !P->UnlimitedMotion
				&& AIO_Near( byte( NI ), P->RealX >> 12, P->RealY >> 12 ) && !AIO_IsPioneer( P ))
			{
				CT->UnRegisterNewUnit( P );
				if (P->BrigadeID == 0xFFFF)
				{
					AddPioneer( B, P );
				}
			}
		}
		return;
	}
}

void AIO_Find( City* CT )
{
	AioBase* B = &Base[CT->NI];
	if (!B->Adopted)
	{
		B->Adopted = true;
		if (B->State == BASE_NONE)
		{
			Adopt( CT );
		}
	}
}

static void Drop( City* CT, const char* Why )
{
	int NI = CT->NI;
	AioBase* B = &Base[NI];
	char t[160];
	sprintf( t, "base: %s at %d,%d", Why, B->X, B->Y );
	AIG_Note( byte( NI ), t );
	B->State = BASE_NONE;
	B->Next = tmtmt + 3000;
}

void AIO_Cancel( City* CT, const char* Why )
{
	if (Base[CT->NI].State == BASE_PLANNED)
	{
		Drop( CT, Why );
		Base[CT->NI].Next = 0;
	}
}

//Old enemies are friends now, or the other way round. True: the landing place
//that was planned makes no sense any more.
bool AIO_NewSides( City* CT )
{
	AioBase* B = &Base[CT->NI];
	if (B->State != BASE_PLANNED)
	{
		return false;
	}
	int ex, ey;
	const int D = AIG_NearestEnemy( byte( CT->NI ), B->X, B->Y, &ex, &ey );
	if (D >= 0 && D <= 40)
	{
		return false;
	}
	Drop( CT, "no enemies left" );
	B->Next = 0;
	return true;
}

void AIO_Step( City* CT, int Own )
{
	int NI = CT->NI;
	AioBase* B = &Base[NI];
	int Men = CountPioneers( CT );
	if (B->State == BASE_NONE)
	{
		//Whoever is still at home goes back to work
		int Home = AIG_TopAt( CT->CenterX >> 1, CT->CenterY >> 1 );
		for (int i = 0; i < kPioneers && Men; i++)
		{
			OneObject* OB = Pioneer( B, i, NI );
			if (OB && !OB->Hidden && !OB->UnlimitedMotion && AIG_Linked( Home, GetTopology( OB->RealX >> 4, OB->RealY >> 4 ) ))
			{
				AIO_Release( CT, OB );
			}
		}
		return;
	}

	//What stands here?
	word Site[8], Broken[8];
	int NSites = 0;
	int NBroken = 0;
	int Standing = 0;
	int Ashore = 0;
	//Everybody who is there counts, also those who have not formed up yet
	int Armed = 0;
	B->Towers = B->Foot = B->Horse = B->Guns = B->Sites = B->Trained = 0;
	int NU = NtNUnits[NI];
	word* Units = NatList[NI];
	for (int i = 0; i < NU; i++)
	{
		OneObject* OB = Units[i] != 0xFFFF ? Group[Units[i]] : NULL;
		if (!OB || OB->NNUM != NI || OB->Sdoxlo || OB->newMons->Wall
			|| !AIO_Near( byte( NI ), OB->RealX >> 12, OB->RealY >> 12 ))
		{
			continue;
		}
		if (!OB->NewBuilding)
		{
			if (OB->LockType != 1 && !OB->Hidden)
			{
				int C = AIG_ClassOf( OB->newMons );
				Armed += C >= 0 ? AIG_UnitPower( C, OB->MaxLife ) : 0;
				Ashore += OB->newMons->Peasant && AIO_IsPioneer( OB );
			}
			continue;
		}
		const bool Done = OB->Stage >= OB->Ref.General->MoreCharacter->ProduceStages;
		int Kind = AIE_KindOf( CT, OB->NIndex );
		B->Towers += Kind == AIE_TOWER;
		B->Foot += Kind == AIE_FOOT;
		B->Horse += Kind == AIE_HORSE;
		B->Guns += Kind == AIE_GUNS;
		if (!Done)
		{
			if (NSites < 8)
			{
				Site[NSites++] = OB->Index;
			}
			B->Sites++;
			continue;
		}
		Standing++;
		B->Trained += Kind == AIE_FOOT || Kind == AIE_HORSE;
		if (OB->Life * 10 < OB->MaxLife * 9 && NBroken < 8)
		{
			Broken[NBroken++] = OB->Index;
		}
	}
	Own = Armed > Own ? Armed : Own;
	int Enemy = AIG_EnemyPowerNear( byte( NI ), B->X, B->Y, 9 );
	B->Seen = Enemy > B->Seen ? Enemy : B->Seen;

	if (B->State == BASE_PLANNED && B->Sea)
	{//The time runs for those who are on their way. Loading, waiting for the
		//fleet and a long voyage took all of it, and the place was given up
		//just before the ferries arrived.
		if (AIG_Rests( byte( NI ) ))
		{
			B->First = B->Planned = tmtmt;
		}
		else if (tmtmt - B->First < kVoyage && AIG_MenOnBoard( CT ))
		{
			B->Planned = tmtmt;
		}
	}
	if (B->State == BASE_PLANNED)
	{
		if (Own >= kFootPower || Ashore >= 3)
		{
			B->State = BASE_HELD;
			B->Since = tmtmt;
			B->Empty = -1;
			B->Seen = Enemy;
			char t[120];
			sprintf( t, "base: %d,%d is ours (%d), pioneers %d", B->X, B->Y, Own, Men );
			AIG_Note( byte( NI ), t );
		}
		else if (tmtmt - B->Planned > kMarchTicks)
		{
			Drop( CT, "nobody got there" );
		}
		return;
	}

	//Lost?
	if (Own < kFootPower && ( ( !Standing && Ashore < 3 ) || Enemy > 100 ))
	{
		if (B->Empty < 0)
		{
			B->Empty = tmtmt;
		}
		if (tmtmt - B->Empty > kLostTicks)
		{
			AIG_Defeat( byte( NI ), B->X, B->Y, B->Seen );
			Drop( CT, "lost" );
			return;
		}
	}
	else
	{
		B->Empty = -1;
	}

	//Peasants follow on foot; over the sea they come with the ferries
	if (!B->Sea && Men < 14 && Own > Enemy && Own >= kHoldPower)
	{
		for (int n = 0; n < 4; n++)
		{
			OneObject* OB = AIO_NextPioneer( CT );
			if (!OB)
			{
				break;
			}
			OB->ClearOrders();
			OB->UnBlockUnit();
			OB->NewMonsterSmartSendTo( ( B->X << 8 ) + 128, ( B->Y << 8 ) + 128, 0, 0, 128 + 16, 0 );
		}
	}
	Work( CT, Site, NSites, Broken, NBroken, AIG_EnemyPowerNear( byte( NI ), B->X, B->Y, 6 ), Own );

	//Nothing left to take around here: closer to the next town
	if (tmtmt - B->Since > 5000 && !( ( tmtmt >> 6 ) & 15 ) && Own >= 2 * kHoldPower && !Enemy)
	{
		int ex, ey, x, y;
		int D = AIG_NearestEnemy( byte( NI ), B->X, B->Y, &ex, &ey );
		if (D > 26 && AIG_FindSite( CT, B->X, B->Y, ex, ey, &x, &y ))
		{
			AIG_Note( byte( NI ), "base: moves on" );
			AIO_Plan( CT, x, y, B->Sea, B->BeachX, B->BeachY );
		}
	}
}

void AIO_Report( City* CT, char* Text )
{
	AioBase* B = &Base[CT->NI];
	int Men = CountPioneers( CT );
	if (B->State == BASE_NONE)
	{
		sprintf( Text, "base: none, next not before %d", B->Next );
		return;
	}
	sprintf( Text, "base: %s at %d,%d%s; towers %d, barracks %d, stables %d, depots %d, unfinished %d; pioneers %d; enemies near %d; waits: %s",
		B->State == BASE_PLANNED ? "planned" : ( AIO_Ready( byte( CT->NI ) ) ? "ready" : "held" ), B->X, B->Y,
		B->Sea ? " (sea)" : "", B->Towers, B->Foot, B->Horse, B->Guns, B->Sites, Men,
		AIG_EnemyPowerNear( byte( CT->NI ), B->X, B->Y, 9 ),
		B->State == BASE_PLANNED ? "nobody there yet" : ( B->Why ? B->Why : "no" ) );
}
