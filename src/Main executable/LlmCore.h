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
#define LLM_NDIRECTIVES 4 //same order as AID_* in AiDirector.h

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
};

struct LlmState
{
	int PeaceTimeLeft;
	int Tick;
	int N;
	LlmNation Nations[LLM_MAX_NATIONS];
};

//The model's choice for one computer player, already checked and clamped
struct LlmDecision
{
	int Nation;
	int Value[LLM_NDIRECTIVES]; //military 0-4, stance 0-2, target 0 or nation+1, armysize 1-4
};

#pragma pack(pop)

static_assert( sizeof( LlmNation ) == 108, "LlmNation layout differs between source files" );
static_assert( sizeof( LlmState ) == 12 + 108 * LLM_MAX_NATIONS, "LlmState layout differs between source files" );
static_assert( sizeof( LlmDecision ) == 20, "LlmDecision layout differs between source files" );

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
