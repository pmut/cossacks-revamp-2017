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

const char* kKind[5] = { "town", "mine", "port", "barracks", "buildings" };
const char* kFocus[5] = { "balanced", "infantry", "cavalry", "siege", "fleet" };
const char* kResult[6] = { "unknown", "success", "beaten", "gave up", "turned back, enemy too strong", "forward base lost" };

//Compass direction of a place on the map
const char* Where( int X, int Y, int Size )
{
	static const char* Name[9] = { "north-west", "north", "north-east", "west", "centre", "east", "south-west", "south", "south-east" };
	int T = Size > 0 ? Size : 1;
	int cx = X * 3 / T;
	int cy = Y * 3 / T;
	cx = cx < 0 ? 0 : ( cx > 2 ? 2 : cx );
	cy = cy < 0 ? 0 : ( cy > 2 ? 2 : cy );
	return Name[cy * 3 + cx];
}

} //namespace

//-------------------------------------------------------------------------//

const char* LlmCore_SystemPrompt()
{
	return
		"You are the chief of staff of the computer players in the real-time strategy "
		"game Cossacks: Back to War (17th/18th century Europe). Each of them has a "
		"general who gathers armies, marches, lands with ferries, sets up forward bases, "
		"fights and retreats on his own. You do not command units. Every few minutes you "
		"make the campaign plan: where to strike next, who ties the enemy down, and what "
		"to train for it.\n"
		"\n"
		"For every nation in \"make_plans_for\" choose:\n"
		"- target: the id of ONE of its own \"options\", or null if there are none. The "
		"general attacks there as soon as he is strong enough, also over the sea.\n"
		"- role: \"main\" for the decisive attack, \"diversion\" for a smaller, earlier "
		"attack at another place that draws defenders away. Diversions only make sense if "
		"an ally makes the main attack against the same enemy.\n"
		"- focus: what to train more of: \"balanced\", \"infantry\", \"cavalry\", \"siege\" "
		"or \"fleet\".\n"
		"- ally: the number of ONE nation from its \"possible_allies\", or null. Propose an "
		"alliance if one enemy is much stronger than everybody else.\n"
		"- reason: one short sentence that names the numbers you based it on.\n"
		"\n"
		"How to plan:\n"
		"- \"odds\" already compares the defence of an option with the army of the nation. Do not "
		"calculate it again. Prefer good odds, then the highest \"worth\". Take poor odds only if "
		"nothing else is left. Hopeless places are not listed.\n"
		"- Read \"last_operations\". If an attack was beaten somewhere, do not simply repeat it: "
		"take another place, or focus on what was missing.\n"
		"- Mines and ports are usually weakly defended, and without them an enemy runs out of "
		"money. Towns decide the war.\n"
		"- Many towers: siege (mortars outrange towers). Enemy with much cavalry: infantry. "
		"Enemy with many shooters or guns: cavalry. Options over the sea and a fleet weaker "
		"than the enemy's: fleet.\n"
		"- Allied computer players choose different places of the same enemy, one main and one "
		"diversion. Nations that are not allied plan for themselves.\n"
		"- A human player (computer: false) is the most dangerous enemy.\n"
		"- Do not give every nation the same plan out of habit. Use its own numbers.\n"
		"\n"
		"Facts: \"allies\" lists the friends of a nation. Strength values are comparable: a "
		"musketeer counts about 14, a tower 160. \"phase\" pause means that the next large "
		"wave is being prepared, so plan for that wave.\n"
		"\n"
		"Answer with one JSON object and nothing else:\n"
		"{\"plans\": [{\"nation\": <number>, \"target\": <option id or null>, \"role\": \"main\", "
		"\"focus\": \"balanced\", \"ally\": <number or null>, \"reason\": \"<one short sentence>\"}]}\n"
		"Give exactly one entry for every nation in \"make_plans_for\".";
}

//Small models cannot tell that 1130 defenders are too many for an army of
//104, so they are told. 0 = hopeless, not offered at all.
static int Odds( const LlmNation& N, const LlmOption& O )
{
	const double Need = double( O.Defence ) + O.Beaten;
	return Need * 2 <= N.Power ? 3 : ( Need * 1.25 <= N.Power ? 2 : ( Need <= N.Power * 1.25 ? 1 : 0 ) );
}

//Without an army there is nothing to plan: that costs only tokens
static bool Plans( const LlmNation& N )
{
	return N.Computer && N.Advised && N.Power >= LLM_MIN_ARMY;
}

std::string LlmCore_BuildQuestion( const LlmState& S, int* NAdvise )
{
	std::string Q;
	Append( Q, "{\"peace_seconds_left\":%d", S.PeaceTimeLeft );
	Q += S.Phase == 2 ? ",\"phase\":\"pause\"" : ( S.Phase == 1 ? ",\"phase\":\"attack\"" : ",\"phase\":\"open\"" );
	if (S.Phase == 2)
	{
		Append( Q, ",\"next_wave_in_minutes\":%d", S.PauseMinutes );
	}
	Q += ",\"nations\":[";
	for (int i = 0; i < S.N; i++)
	{
		const LlmNation& N = S.Nations[i];
		Append( Q, i ? ",{\"nation\":%d" : "{\"nation\":%d", N.Nation );
		Q += N.Computer ? ",\"computer\":true" : ",\"computer\":false";
		Q += ",\"allies\":[";
		int Friends = 0;
		for (int k = 0; k < S.N; k++)
		{
			if (k != i && ( S.Nations[k].TeamMask & N.TeamMask ))
			{
				Append( Q, Friends ? ",%d" : "%d", S.Nations[k].Nation );
				Friends++;
			}
		}
		Append( Q, "],\"army\":%d", N.Power );
		Append( Q, ",\"infantry\":%d", N.Units[1] );
		Append( Q, ",\"cavalry\":%d", N.Units[2] );
		Append( Q, ",\"guns\":%d", N.Units[3] );
		Append( Q, ",\"fleet\":%d", N.Fleet );
		Append( Q, ",\"peasants\":%d", N.Units[0] );
		Append( Q, ",\"towers\":%d", N.Towers );
		Append( Q, ",\"barracks\":%d", N.ArmyProducers );
		Append( Q, ",\"gold\":%d", N.Res[1] );
		Append( Q, ",\"iron\":%d", N.Res[4] );
		Append( Q, ",\"food\":%d", N.Res[3] );
		if (N.UnderAttack)
		{
			Q += ",\"town_under_attack\":true";
		}
		if (N.Advised)
		{
			Append( Q, ",\"ferries\":%d", N.Ferries );
			Q += N.BaseReady == 2 ? ",\"forward_base\":\"ready\"" : ( N.BaseReady ? ",\"forward_base\":\"being set up\"" : ",\"forward_base\":\"none\"" );
			Q += ",\"options\":[";
			int Shown = 0;
			for (int k = 0; k < N.NOptions; k++)
			{
				const LlmOption& O = N.Options[k];
				if (!Odds( N, O ))
				{
					continue;
				}
				static const char* kOdds[4] = { "", "poor", "fair", "good" };
				Append( Q, Shown++ ? ",{\"id\":%d" : "{\"id\":%d", k + 1 );
				Q += ",\"odds\":\"";
				Q += kOdds[Odds( N, O )];
				Q += "\"";
				Append( Q, ",\"enemy\":%d,\"what\":\"", O.Owner );
				Q += kKind[O.Kind < 0 || O.Kind > 4 ? 4 : O.Kind];
				Q += "\",\"where\":\"";
				Q += Where( O.X, O.Y, S.MapSize );
				Append( Q, "\",\"worth\":%d", O.Value );
				Append( Q, ",\"defence\":%d", O.Defence );
				Append( Q, ",\"towers\":%d", O.Towers );
				Append( Q, ",\"distance\":%d", O.Distance );
				Q += O.Sea ? ",\"way\":\"sea\"" : ",\"way\":\"land\"";
				if (O.Beaten)
				{
					Append( Q, ",\"beaten_there_by\":%d", O.Beaten );
				}
				Q += "}";
			}
			Q += "],\"last_operations\":[";
			for (int k = 0; k < N.NOps; k++)
			{
				const LlmOp& O = N.Ops[k];
				Append( Q, k ? ",{\"minutes_ago\":%d" : "{\"minutes_ago\":%d", O.MinutesAgo );
				if (O.Owner >= 0)
				{
					Append( Q, ",\"enemy\":%d", O.Owner );
				}
				Q += ",\"where\":\"";
				Q += Where( O.X, O.Y, S.MapSize );
				//Which of the options is it?
				bool Closed = false;
				for (int o = 0; o < N.NOptions; o++)
				{
					int dx = N.Options[o].X - O.X;
					int dy = N.Options[o].Y - O.Y;
					if (dx * dx + dy * dy <= 144)
					{
						Append( Q, "\",\"option\":%d", o + 1 );
						Closed = true;
						break;
					}
				}
				Append( Q, Closed ? ",\"sent\":%d" : "\",\"sent\":%d", O.Sent );
				Append( Q, ",\"left\":%d,\"result\":\"", O.Left );
				Q += kResult[O.Result < 0 || O.Result > 5 ? 0 : O.Result];
				Q += "\"}";
			}
			Q += "],\"possible_allies\":[";
			int Any = 0;
			for (int k = 0; k < 7; k++)
			{
				if (( N.AllyMask >> k ) & 1)
				{
					Append( Q, Any ? ",%d" : "%d", k );
					Any++;
				}
			}
			Q += "]";
		}
		Q += "}";
	}
	Q += "],\"make_plans_for\":[";
	int Count = 0;
	for (int i = 0; i < S.N; i++)
	{
		if (Plans( S.Nations[i] ))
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
	const JVal* Orders = Root.Get( "plans" );
	if (!Orders || Orders->T != JVal::Arr)
	{
		*Error = "the model's answer has no 'plans' list";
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
		if (!Me || !Plans( *Me ))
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
		memset( &D, 0, sizeof( D ) );
		D.Nation = Nation;
		//Only one of the places the general has offered
		int Id;
		const LlmOption* Place = 0;
		if (AsInt( O.Get( "target" ), &Id ) && Id >= 1 && Id <= Me->NOptions && Odds( *Me, Me->Options[Id - 1] ))
		{
			Place = &Me->Options[Id - 1];
			D.Value[LLM_PLACE] = 1 + Place->X + Place->Y * 1024;
			D.Value[LLM_TARGET] = Place->Owner + 1;
		}
		const JVal* Role = O.Get( "role" );
		if (Place && Role && Role->T == JVal::Str && Role->S == "diversion")
		{//Pointless without a friend who makes the main attack
			for (int k = 0; k < S.N; k++)
			{
				const LlmNation& F = S.Nations[k];
				if (F.Nation != Nation && F.Computer && ( F.TeamMask & Me->TeamMask ))
				{
					D.Value[LLM_ROLE] = 1;
				}
			}
		}
		const JVal* Focus = O.Get( "focus" );
		for (int k = 1; k < 5 && Focus && Focus->T == JVal::Str; k++)
		{
			if (Focus->S == kFocus[k])
			{
				D.Value[LLM_FOCUS] = k;
			}
		}
		int Ally;
		if (AsInt( O.Get( "ally" ), &Ally ) && Ally >= 0 && Ally < 7 && ( ( Me->AllyMask >> Ally ) & 1 ))
		{
			D.Value[LLM_ALLY] = Ally + 1;
		}
		Out[Count++] = D;

		if (Log)
		{
			char b[200];
			if (Place)
			{
				sprintf( b, "nation %d: %s against the %s of nation %d in the %s (%d,%d; defence %d, own army %d)", Nation,
					D.Value[LLM_ROLE] ? "diversion" : "main attack", kKind[Place->Kind < 0 || Place->Kind > 4 ? 4 : Place->Kind],
					Place->Owner, Where( Place->X, Place->Y, S.MapSize ), Place->X, Place->Y, Place->Defence, Me->Power );
			}
			else
			{
				sprintf( b, "nation %d: no target", Nation );
			}
			*Log += b;
			sprintf( b, ", focus %s", kFocus[D.Value[LLM_FOCUS]] );
			*Log += b;
			if (D.Value[LLM_ALLY])
			{
				sprintf( b, ", alliance with %d", Ally );
				*Log += b;
			}
			*Log += " -- ";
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
