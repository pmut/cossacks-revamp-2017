//LLM adviser, platform independent part: builds the question for the model,
//the HTTP request body, and reads and checks the model's answer.
//No Windows or game headers here, so it can be unit tested on its own
//(tools/llm_core_test.cpp). The network part is in LlmSettings.cpp.

#ifndef LLM_CORE_H
#define LLM_CORE_H

#include <string>

//Some game headers switch to #pragma pack(1) and never switch back. These
//structures are shared between files that do and do not see that, so their
//layout is fixed here; the static_asserts below catch any difference.
#pragma pack(push, 8)

#define LLM_MAX_NATIONS 8
#define LLM_NDIRECTIVES 8 //same order as AID_* in AiDirector.h
#define LLM_MAX_OPTIONS 6 //targets offered to one computer player
#define LLM_MIN_ARMY 300  //below this strength a nation is not planned for
#define LLM_MAX_OPS 4     //latest operations of one computer player

//A place the general could attack. The model may only choose among these.
struct LlmOption
{
	int X, Y;         //cells of 256 pixels
	int Owner;        //nation
	int Kind;         //0 town, 1 mine, 2 port, 3 barracks and the like, 4 other buildings
	int Value;        //what there is to take
	int Defence;      //strength of soldiers and towers there
	int Towers;       //number of towers
	int Distance;     //cells from the own town
	int Sea;          //1 = only by ferry
	int Beaten;       //strength that beat us there before (fades with time)
};

//How an operation of a computer player ended
struct LlmOp
{
	int MinutesAgo;
	int X, Y;
	int Owner;        //whose place it was, -1 = unknown
	int Sent, Left;   //own strength at the beginning and at the end
	int Result;       //AigResult in GeneralCore.h
};

//What the model learns about one nation
struct LlmNation
{
	int Nation;
	bool Computer;
	int TeamMask;     //two nations are allies if their masks share a bit
	int Difficulty;   //0 easy, 1 normal, 2 hard, 3 very hard
	int Res[6];       //wood, gold, stone, food, iron, coal
	int Units[5];     //peasants, infantry, cavalry, artillery, ships
	int Buildings;
	int Towers;
	int ArmyProducers;
	bool Market;
	int EnemyNearTown;
	int EnemyShipsNearTown;
	int BuildingsLost;  //buildings lost recently (mines shot by ships, raids, ...)
	bool UnderAttack;   //the game itself treats the town as under attack
	int Directive[LLM_NDIRECTIVES];
	int Advised;        //the model makes a plan for this nation
	int Power;          //strength of all soldiers
	int Fleet;          //strength of the warships
	int Ferries;
	int BaseReady;      //0 no forward base, 1 being set up, 2 ready
	int AllyMask;       //nations that would accept an alliance
	int NOptions;
	LlmOption Options[LLM_MAX_OPTIONS];
	int NOps;
	LlmOp Ops[LLM_MAX_OPS];
};

struct LlmState
{
	int PeaceTimeLeft;
	int Tick;
	int Phase;          //0 attacks are possible, 1 a wave is running, 2 pause between two waves
	int PauseMinutes;   //until the next wave
	int MapSize;        //cells per side
	int N;
	LlmNation Nations[LLM_MAX_NATIONS];
};

//The model's choice for one computer player, already checked and clamped
struct LlmDecision
{
	int Nation;
	int Value[LLM_NDIRECTIVES]; //same order as AID_* in AiDirector.h
};

#pragma pack(pop)

static_assert( sizeof( LlmOption ) == 40 && sizeof( LlmOp ) == 28, "LlmOption layout differs between source files" );
static_assert( sizeof( LlmNation ) == 124 + 32 + 40 * LLM_MAX_OPTIONS + 28 * LLM_MAX_OPS, "LlmNation layout differs between source files" );
static_assert( sizeof( LlmState ) == 24 + sizeof( LlmNation ) * LLM_MAX_NATIONS, "LlmState layout differs between source files" );
static_assert( sizeof( LlmDecision ) == 36, "LlmDecision layout differs between source files" );

//Position in the directives and in LlmDecision::Value: the campaign plan
#define LLM_TARGET 2 //0 or nation+1
#define LLM_PLACE  4 //1 + x + y * 1024, 0 = no plan
#define LLM_ROLE   5 //0 main attack, 1 diversion
#define LLM_FOCUS  6 //0 balanced, 1 infantry, 2 cavalry, 3 siege, 4 fleet
#define LLM_ALLY   7 //0 or nation+1: offer an alliance

const char* LlmCore_SystemPrompt();

//Compact JSON description of the game for the model. *NAdvise receives the
//number of computer players the model has to advise.
std::string LlmCore_BuildQuestion( const LlmState& S, int* NAdvise );

//Body of a POST to <base_url>/chat/completions (OpenAI-compatible).
//ThinkOff adds "think": false and "reasoning_effort": "none", which local
//servers (Ollama, LiteLLM, ...) use to skip the thinking phase.
std::string LlmCore_BuildRequest( const std::string& Model, const std::string& System,
	const std::string& User, bool JsonMode, int MaxTokens, double Temperature, bool ThinkOff = false );

//Body of a POST to Ollama's own API <server>/api/chat, with thinking off
std::string LlmCore_BuildOllamaRequest( const std::string& Model, const std::string& System,
	const std::string& User, bool JsonMode, int MaxTokens, double Temperature );

//Like LlmCore_ExtractContent, for an answer of Ollama's /api/chat
bool LlmCore_ExtractOllamaContent( const std::string& Body, std::string* Content, std::string* Error,
	int* Tokens = 0 );

//Takes choices[0].message.content out of a successful answer. *Tokens (may
//be null) receives the tokens the server counted for the request (usage),
//or -1 if the server did not say.
bool LlmCore_ExtractContent( const std::string& Body, std::string* Content, std::string* Error,
	int* Tokens = 0 );

//Takes error.message (or the start of the body) out of a failed answer
std::string LlmCore_ErrorText( const std::string& Body );

//Reads the orders out of the model's text. Returns the number of decisions
//(0..MaxOut) or -1 if the text holds no usable orders (*Error says why).
//*Log receives one line per decision with the model's reason.
int LlmCore_ParseOrders( const std::string& Content, const LlmState& S,
	LlmDecision* Out, int MaxOut, std::string* Log, std::string* Error );

//Replaces everything but printable ASCII, for the log and the game fonts
std::string LlmCore_Printable( const std::string& Text, size_t MaxLen );

#endif
