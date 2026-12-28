//LLM adviser, platform independent part. See LlmCore.h.

#include "LlmCore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <utility>

//-------------------------------------------------------------------------//
//                          Small JSON reader                              //
//-------------------------------------------------------------------------//

namespace
{

struct JVal
{
	enum Type { Null, Bool, Num, Str, Arr, Obj };
	Type T;
	bool B;
	double N;
	std::string S;
	std::vector<JVal> A;
	std::vector< std::pair<std::string, JVal> > O;

	JVal() : T( Null ), B( false ), N( 0 ) {}

	const JVal* Get( const char* Key ) const
	{
		if (T != Obj)
		{
			return 0;
		}
		for (size_t i = 0; i < O.size(); i++)
		{
			if (O[i].first == Key)
			{
				return &O[i].second;
			}
		}
		return 0;
	}
};

struct JReader
{
	const char* P;
	const char* End;

	void Skip()
	{
		while (P < End && ( *P == ' ' || *P == '\t' || *P == '\r' || *P == '\n' ))
		{
			P++;
		}
	}

	static void PutUtf8( std::string& Out, unsigned int C )
	{
		if (C < 0x80)
		{
			Out += char( C );
		}
		else if (C < 0x800)
		{
			Out += char( 0xC0 | ( C >> 6 ) );
			Out += char( 0x80 | ( C & 0x3F ) );
		}
		else if (C < 0x10000)
		{
			Out += char( 0xE0 | ( C >> 12 ) );
			Out += char( 0x80 | ( ( C >> 6 ) & 0x3F ) );
			Out += char( 0x80 | ( C & 0x3F ) );
		}
		else
		{
			Out += char( 0xF0 | ( C >> 18 ) );
			Out += char( 0x80 | ( ( C >> 12 ) & 0x3F ) );
			Out += char( 0x80 | ( ( C >> 6 ) & 0x3F ) );
			Out += char( 0x80 | ( C & 0x3F ) );
		}
	}

	bool Hex4( unsigned int* C )
	{
		if (End - P < 4)
		{
			return false;
		}
		unsigned int V = 0;
		for (int i = 0; i < 4; i++)
		{
			char h = *P++;
			V <<= 4;
			if (h >= '0' && h <= '9') V |= h - '0';
			else if (h >= 'a' && h <= 'f') V |= h - 'a' + 10;
			else if (h >= 'A' && h <= 'F') V |= h - 'A' + 10;
			else return false;
		}
		*C = V;
		return true;
	}

	bool String( std::string& Out )
	{
		if (P >= End || *P != '"')
		{
			return false;
		}
		P++;
		while (P < End)
		{
			char c = *P++;
			if (c == '"')
			{
				return true;
			}
			if (c != '\\')
			{
				Out += c;
				continue;
			}
			if (P >= End)
			{
				return false;
			}
			char e = *P++;
			switch (e)
			{
			case '"': Out += '"'; break;
			case '\\': Out += '\\'; break;
			case '/': Out += '/'; break;
			case 'b': Out += '\b'; break;
			case 'f': Out += '\f'; break;
			case 'n': Out += '\n'; break;
			case 'r': Out += '\r'; break;
			case 't': Out += '\t'; break;
			case 'u':
			{
				unsigned int C;
				if (!Hex4( &C ))
				{
					return false;
				}
				if (C >= 0xD800 && C < 0xDC00 && End - P >= 6 && P[0] == '\\' && P[1] == 'u')
				{
					P += 2;
					unsigned int Lo;
					if (!Hex4( &Lo ))
					{
						return false;
					}
					C = 0x10000 + ( ( C - 0xD800 ) << 10 ) + ( Lo - 0xDC00 );
				}
				PutUtf8( Out, C );
				break;
			}
			default:
				return false;
			}
		}
		return false;
	}

	bool Value( JVal& V, int Depth )
	{
		if (Depth > 32)
		{
			return false;
		}
		Skip();
		if (P >= End)
		{
			return false;
		}
		char c = *P;
		if (c == '{')
		{
			V.T = JVal::Obj;
			P++;
			Skip();
			if (P < End && *P == '}')
			{
				P++;
				return true;
			}
			while (true)
			{
				Skip();
				std::pair<std::string, JVal> Item;
				if (!String( Item.first ))
				{
					return false;
				}
				Skip();
				if (P >= End || *P != ':')
				{
					return false;
				}
				P++;
				if (!Value( Item.second, Depth + 1 ))
				{
					return false;
				}
				V.O.push_back( Item );
				Skip();
				if (P < End && *P == ',')
				{
					P++;
					continue;
				}
				if (P < End && *P == '}')
				{
					P++;
					return true;
				}
				return false;
			}
		}
		if (c == '[')
		{
			V.T = JVal::Arr;
			P++;
			Skip();
			if (P < End && *P == ']')
			{
				P++;
				return true;
			}
			while (true)
			{
				JVal Item;
				if (!Value( Item, Depth + 1 ))
				{
					return false;
				}
				V.A.push_back( Item );
				Skip();
				if (P < End && *P == ',')
				{
					P++;
					continue;
				}
				if (P < End && *P == ']')
				{
					P++;
					return true;
				}
				return false;
			}
		}
		if (c == '"')
		{
			V.T = JVal::Str;
			return String( V.S );
		}
		if (End - P >= 4 && !strncmp( P, "true", 4 ))
		{
			V.T = JVal::Bool;
			V.B = true;
			P += 4;
			return true;
		}
		if (End - P >= 5 && !strncmp( P, "false", 5 ))
		{
			V.T = JVal::Bool;
			V.B = false;
			P += 5;
			return true;
		}
		if (End - P >= 4 && !strncmp( P, "null", 4 ))
		{
			V.T = JVal::Null;
			P += 4;
			return true;
		}
		if (c == '-' || ( c >= '0' && c <= '9' ))
		{
			std::string Num;
			while (P < End && ( *P == '-' || *P == '+' || *P == '.' || *P == 'e' || *P == 'E' || ( *P >= '0' && *P <= '9' ) ))
			{
				Num += *P++;
			}
			V.T = JVal::Num;
			V.N = atof( Num.c_str() );
			return true;
		}
		return false;
	}
};

bool ParseJson( const std::string& Text, JVal& Out )
{
	JReader R;
	R.P = Text.c_str();
	R.End = R.P + Text.size();
	if (!R.Value( Out, 0 ))
	{
		return false;
	}
	R.Skip();
	return R.P == R.End;
}

void JsonString( std::string& Out, const std::string& S )
{
	Out += '"';
	for (size_t i = 0; i < S.size(); i++)
	{
		unsigned char c = (unsigned char) S[i];
		switch (c)
		{
		case '"': Out += "\\\""; break;
		case '\\': Out += "\\\\"; break;
		case '\n': Out += "\\n"; break;
		case '\r': Out += "\\r"; break;
		case '\t': Out += "\\t"; break;
		default:
			if (c < 0x20)
			{
				char b[8];
				sprintf( b, "\\u%04x", c );
				Out += b;
			}
			else
			{
				Out += char( c );
			}
		}
	}
	Out += '"';
}

void Append( std::string& Out, const char* Fmt, int A )
{
	char b[64];
	sprintf( b, Fmt, A );
	Out += b;
}

//Whole number from a JSON value; numbers and numeric strings count
bool AsInt( const JVal* V, int* Out )
{
	if (!V)
	{
		return false;
	}
	if (V->T == JVal::Num)
	{
		*Out = int( V->N );
		return true;
	}
	if (V->T == JVal::Str && !V->S.empty())
	{
		char* e = 0;
		long L = strtol( V->S.c_str(), &e, 10 );
		if (e && *e == 0)
		{
			*Out = int( L );
			return true;
		}
	}
	return false;
}

int Clamp( const JVal* V, int Low, int High, int Default )
{
	int X;
	if (!AsInt( V, &X ))
	{
		return Default;
	}
	return X < Low ? Low : ( X > High ? High : X );
}

const char* kDirectiveNames[LLM_NDIRECTIVES] = { "military", "stance", "target", "armysize" };

} //namespace

//-------------------------------------------------------------------------//

const char* LlmCore_SystemPrompt()
{
	return
		"You advise the computer players in the real-time strategy game "
		"Cossacks: Back to War (17th/18th century Europe). Each computer player already "
		"builds its town and army by a fixed script. You do not control units. You only "
		"set four dials per computer player, and you are asked again about once a minute.\n"
		"\n"
		"Dials:\n"
		"- military: 1 = produce as scripted, 2..4 = spend a larger share of the stock "
		"on army units and build extra barracks and stables. 0 = let the game decide "
		"from the size of the stock. Raise it when the player is rich, when an enemy "
		"army is close to its town, or when it is clearly weaker than its enemies. "
		"Lower it when one resource is almost empty.\n"
		"- stance: 0 = as scripted, 1 = defend (armies stay near the town), "
		"2 = attack. Use stance 1 and military 4 only while enemy_units_near_town is "
		"above 0. Enemy ships alone are NO reason for stance 1: soldiers cannot fight "
		"ships, and the game builds towers and warships by itself; answer ships with "
		"stance 0 or 2. A player with a large army who waits at home loses the game: "
		"use stance 2 for him.\n"
		"- target: nation number of the enemy to attack first, or null for the nearest "
		"enemy. Only nations on another team are valid. All computer players form one "
		"side against the human players (computer: false): give every computer player "
		"the same human player as target, so that they strike together, preferably the "
		"weakest or nearest human. Choose another computer player as target only when "
		"no human player is left on the map.\n"
		"- armysize: 1..4. Armies wait until they are this many times the usual size "
		"before they march. Use 1 early, 2 or 3 against a strong defender with many "
		"towers or a large army, so that the player stops sending small groups to die.\n"
		"\n"
		"Coordinate the computer players: they should attack at the same time (all "
		"stance 2 when they are ready, armysize 1 or 2 then) rather than one after "
		"another. A player whose town is attacked defends; its allies may then "
		"attack the attacker's home to draw his army back.\n"
		"\n"
		"Facts about the state you receive: two nations are allies if their team_mask "
		"values share a bit. peace_time_left > 0 means nobody may attack yet: use the "
		"time to grow (stance 0, armysize 2 or more). Resources below about 2000 are "
		"nearly empty, above 40000 is rich.\n"
		"\n"
		"Answer with one JSON object and nothing else:\n"
		"{\"orders\": [{\"nation\": <number>, \"military\": <0-4>, \"stance\": <0-2>, "
		"\"target\": <number or null>, \"armysize\": <1-4>, \"reason\": \"<one short sentence>\"}]}\n"
		"Give exactly one entry for every computer player listed in the question.";
}

std::string LlmCore_BuildQuestion( const LlmState& S, int* NAdvise )
{
	std::string Q;
	Append( Q, "{\"peace_time_left\":%d", S.PeaceTimeLeft );
	Append( Q, ",\"game_tick\":%d,\"nations\":[", S.Tick );
	for (int i = 0; i < S.N; i++)
	{
		const LlmNation& N = S.Nations[i];
		Append( Q, i ? ",{\"nation\":%d" : "{\"nation\":%d", N.Nation );
		Q += N.Computer ? ",\"computer\":true" : ",\"computer\":false";
		Append( Q, ",\"team_mask\":%d", N.TeamMask );
		Append( Q, ",\"resources\":{\"wood\":%d", N.Res[0] );
		Append( Q, ",\"gold\":%d", N.Res[1] );
		Append( Q, ",\"stone\":%d", N.Res[2] );
		Append( Q, ",\"food\":%d", N.Res[3] );
		Append( Q, ",\"iron\":%d", N.Res[4] );
		Append( Q, ",\"coal\":%d}", N.Res[5] );
		Append( Q, ",\"units\":{\"peasants\":%d", N.Units[0] );
		Append( Q, ",\"infantry\":%d", N.Units[1] );
		Append( Q, ",\"cavalry\":%d", N.Units[2] );
		Append( Q, ",\"artillery\":%d", N.Units[3] );
		Append( Q, ",\"ships\":%d}", N.Units[4] );
		Append( Q, ",\"buildings\":{\"total\":%d", N.Buildings );
		Append( Q, ",\"towers\":%d", N.Towers );
		Append( Q, ",\"barracks_and_stables\":%d", N.ArmyProducers );
		Q += N.Market ? ",\"market\":true}" : ",\"market\":false}";
		Append( Q, ",\"enemy_units_near_town\":%d", N.EnemyNearTown );
		Append( Q, ",\"enemy_ships_near_town\":%d", N.EnemyShipsNearTown );
		Append( Q, ",\"buildings_lost_recently\":%d", N.BuildingsLost );
		Q += N.UnderAttack ? ",\"under_attack\":true" : ",\"under_attack\":false";
		Q += ",\"current\":{";
		for (int d = 0; d < LLM_NDIRECTIVES; d++)
		{
			Q += d ? ",\"" : "\"";
			Q += kDirectiveNames[d];
			Append( Q, "\":%d", N.Directive[d] );
		}
		Q += "}}";
	}
	Q += "],\"computer_players_to_advise\":[";
	int Count = 0;
	for (int i = 0; i < S.N; i++)
	{
		if (S.Nations[i].Computer)
		{
			Append( Q, Count ? ",%d" : "%d", S.Nations[i].Nation );
			Count++;
		}
	}
	Q += "]}";
	if (NAdvise)
	{
		*NAdvise = Count;
	}
	return Q;
}

std::string LlmCore_BuildRequest( const std::string& Model, const std::string& System,
	const std::string& User, bool JsonMode, int MaxTokens, double Temperature, bool ThinkOff )
{
	std::string R = "{\"model\":";
	JsonString( R, Model );
	R += ",\"messages\":[{\"role\":\"system\",\"content\":";
	JsonString( R, System );
	R += "},{\"role\":\"user\",\"content\":";
	JsonString( R, User );
	R += "}]";
	char b[96];
	sprintf( b, ",\"temperature\":%.2f,\"max_tokens\":%d,\"stream\":false", Temperature, MaxTokens );
	R += b;
	if (JsonMode)
	{
		R += ",\"response_format\":{\"type\":\"json_object\"}";
	}
	if (ThinkOff)
	{
		R += ",\"think\":false,\"reasoning_effort\":\"none\"";
	}
	R += "}";
	return R;
}

std::string LlmCore_BuildOllamaRequest( const std::string& Model, const std::string& System,
	const std::string& User, bool JsonMode, int MaxTokens, double Temperature )
{
	std::string R = "{\"model\":";
	JsonString( R, Model );
	R += ",\"messages\":[{\"role\":\"system\",\"content\":";
	JsonString( R, System );
	R += "},{\"role\":\"user\",\"content\":";
	JsonString( R, User );
	R += "}],\"stream\":false,\"think\":false";
	if (JsonMode)
	{
		R += ",\"format\":\"json\"";
	}
	//num_ctx: Ollama's default context can be too small for question + answer
	char b[128];
	sprintf( b, ",\"options\":{\"temperature\":%.2f,\"num_predict\":%d,\"num_ctx\":8192}}", Temperature, MaxTokens );
	R += b;
	return R;
}

bool LlmCore_ExtractOllamaContent( const std::string& Body, std::string* Content, std::string* Error,
	int* Tokens )
{
	if (Tokens)
	{
		*Tokens = -1;
	}
	JVal Root;
	if (!ParseJson( Body, Root ))
	{
		*Error = "the server's answer is not JSON";
		return false;
	}
	int In, Out;
	if (Tokens && AsInt( Root.Get( "prompt_eval_count" ), &In ) && AsInt( Root.Get( "eval_count" ), &Out ))
	{
		*Tokens = In + Out;
	}
	const JVal* Msg = Root.Get( "message" );
	const JVal* Text = Msg ? Msg->Get( "content" ) : 0;
	const JVal* Done = Root.Get( "done_reason" );
	Content->clear();
	if (Text && Text->T == JVal::Str)
	{
		*Content = Text->S;
	}
	if (Content->find( '{' ) == std::string::npos && Msg)
	{
		const JVal* Th = Msg->Get( "thinking" );
		if (Th && Th->T == JVal::Str && Th->S.find( '{' ) != std::string::npos)
		{
			*Content = Th->S;
		}
	}
	if (Content->find( '{' ) == std::string::npos)
	{
		if (Done && Done->T == JVal::Str && Done->S == "length")
		{
			*Error = "the model used up all tokens while thinking, before it answered";
		}
		else if (!Msg)
		{
			*Error = "the server's answer has no message";
		}
		else
		{
			*Error = "no JSON object in the model's answer";
		}
		return false;
	}
	return true;
}

bool LlmCore_ExtractContent( const std::string& Body, std::string* Content, std::string* Error,
	int* Tokens )
{
	if (Tokens)
	{
		*Tokens = -1;
	}
	JVal Root;
	if (!ParseJson( Body, Root ))
	{
		*Error = "the server's answer is not JSON";
		return false;
	}
	const JVal* Usage = Root.Get( "usage" );
	if (Tokens && Usage)
	{//Counted first: failed answers cost tokens as well
		int Total, In, Out;
		if (AsInt( Usage->Get( "total_tokens" ), &Total ))
		{
			*Tokens = Total;
		}
		else if (AsInt( Usage->Get( "prompt_tokens" ), &In ) && AsInt( Usage->Get( "completion_tokens" ), &Out ))
		{
			*Tokens = In + Out;
		}
	}
	const JVal* Choices = Root.Get( "choices" );
	if (!Choices || Choices->T != JVal::Arr || Choices->A.empty())
	{
		*Error = "the server's answer has no 'choices'";
		return false;
	}
	const JVal* Msg = Choices->A[0].Get( "message" );
	const JVal* Text = Msg ? Msg->Get( "content" ) : 0;
	const JVal* Finish = Choices->A[0].Get( "finish_reason" );
	bool OutOfTokens = Finish && Finish->T == JVal::Str && Finish->S == "length";
	Content->clear();
	if (Text && Text->T == JVal::Str)
	{
		*Content = Text->S;
	}
	if (Content->find( '{' ) == std::string::npos && Msg)
	{//Thinking models may deliver their text separately (Ollama, DeepSeek, ...)
		const char* Fields[2] = { "reasoning_content", "reasoning" };
		for (int i = 0; i < 2; i++)
		{
			const JVal* R = Msg->Get( Fields[i] );
			if (R && R->T == JVal::Str && R->S.find( '{' ) != std::string::npos)
			{
				*Content = R->S;
				break;
			}
		}
	}
	if (Content->find( '{' ) == std::string::npos)
	{
		if (OutOfTokens)
		{
			*Error = "the model used up all tokens while thinking, before it answered";
		}
		else if (!Text || Text->T != JVal::Str)
		{
			*Error = "the server's answer has no message text";
		}
		else
		{
			*Error = "no JSON object in the model's answer";
		}
		return false;
	}
	return true;
}

std::string LlmCore_ErrorText( const std::string& Body )
{
	JVal Root;
	if (ParseJson( Body, Root ))
	{
		const JVal* E = Root.Get( "error" );
		if (E && E->T == JVal::Str)
		{
			return LlmCore_Printable( E->S, 160 );
		}
		const JVal* M = E ? E->Get( "message" ) : 0;
		if (M && M->T == JVal::Str)
		{
			return LlmCore_Printable( M->S, 160 );
		}
		//Some servers send a list of errors
		if (Root.T == JVal::Arr && !Root.A.empty())
		{
			E = Root.A[0].Get( "error" );
			M = E ? E->Get( "message" ) : 0;
			if (M && M->T == JVal::Str)
			{
				return LlmCore_Printable( M->S, 160 );
			}
		}
	}
	return LlmCore_Printable( Body, 160 );
}

std::string LlmCore_Printable( const std::string& Text, size_t MaxLen )
{
	std::string Out;
	for (size_t i = 0; i < Text.size() && Out.size() < MaxLen; i++)
	{
		unsigned char c = (unsigned char) Text[i];
		if (c == '\n' || c == '\r' || c == '\t')
		{
			Out += ' ';
		}
		else if (c >= 32 && c < 127)
		{
			Out += char( c );
		}
		else if (c >= 0xC0 || c < 0x80)
		{//one replacement per UTF-8 character
			Out += '?';
		}
	}
	return Out;
}

int LlmCore_ParseOrders( const std::string& Content, const LlmState& S,
	LlmDecision* Out, int MaxOut, std::string* Log, std::string* Error )
{
	//Models put reasoning in front of the JSON or wrap it in a code fence
	std::string Text = Content;
	size_t a;
	while (( a = Text.find( "<think>" ) ) != std::string::npos)
	{
		size_t b = Text.find( "</think>", a );
		Text.erase( a, b == std::string::npos ? std::string::npos : b + 8 - a );
	}
	size_t Start = Text.find( '{' );
	size_t End = Text.rfind( '}' );
	if (Start == std::string::npos || End == std::string::npos || End <= Start)
	{
		*Error = "no JSON object in the model's answer";
		return -1;
	}
	JVal Root;
	if (!ParseJson( Text.substr( Start, End - Start + 1 ), Root ))
	{
		*Error = "the model's answer is not valid JSON";
		return -1;
	}
	const JVal* Orders = Root.Get( "orders" );
	if (!Orders || Orders->T != JVal::Arr)
	{
		*Error = "the model's answer has no 'orders' list";
		return -1;
	}

	int Count = 0;
	for (size_t i = 0; i < Orders->A.size() && Count < MaxOut; i++)
	{
		const JVal& O = Orders->A[i];
		if (O.T != JVal::Obj)
		{
			continue;
		}
		const JVal* NV = O.Get( "nation" );
		if (!NV || NV->T != JVal::Num)
		{
			continue;
		}
		int Nation = int( NV->N );
		if (double( Nation ) != NV->N)
		{
			continue;
		}
		//Only computer players that are advised, and each one once
		const LlmNation* Me = 0;
		for (int k = 0; k < S.N; k++)
		{
			if (S.Nations[k].Nation == Nation)
			{
				Me = &S.Nations[k];
			}
		}
		if (!Me || !Me->Computer)
		{
			continue;
		}
		bool Seen = false;
		for (int k = 0; k < Count; k++)
		{
			if (Out[k].Nation == Nation)
			{
				Seen = true;
			}
		}
		if (Seen)
		{
			continue;
		}

		LlmDecision D;
		D.Nation = Nation;
		D.Value[0] = Clamp( O.Get( "military" ), 0, 4, 0 );
		D.Value[1] = Clamp( O.Get( "stance" ), 0, 2, 0 );
		D.Value[2] = 0;
		const JVal* TV = O.Get( "target" );
		if (TV && TV->T == JVal::Num && double( int( TV->N ) ) == TV->N)
		{//A nation on the map, not itself, not an ally
			int Target = int( TV->N );
			for (int k = 0; k < S.N; k++)
			{
				const LlmNation& T = S.Nations[k];
				if (T.Nation == Target && Target != Nation && !( T.TeamMask & Me->TeamMask ))
				{
					D.Value[2] = Target + 1;
				}
			}
		}
		D.Value[3] = Clamp( O.Get( "armysize" ), 1, 4, 1 );
		Out[Count++] = D;

		if (Log)
		{
			char b[160];
			sprintf( b, "nation %d: military %d, stance %d, target %d, armysize %d -- ",
				Nation, D.Value[0], D.Value[1], D.Value[2] ? D.Value[2] - 1 : -1, D.Value[3] );
			*Log += b;
			const JVal* Reason = O.Get( "reason" );
			if (Reason && Reason->T == JVal::Str)
			{
				*Log += LlmCore_Printable( Reason->S, 160 );
			}
			*Log += "\n";
		}
	}
	return Count;
}
