//LLM adviser: settings (Options -> AI Adviser) and the built-in client that
//asks the model over HTTP. See LlmSettings.cpp and docs/LLM-ANBINDUNG.md.

#ifndef LLM_SETTINGS_H
#define LLM_SETTINGS_H

#include "LlmCore.h"

//Fixed layout, see the note in LlmCore.h
#pragma pack(push, 8)

#define LLM_NPROVIDERS 5
#define LLM_PROVIDER_CUSTOM 4
#define LLM_NINTERVALS 6

struct LlmSettings
{
	int Enabled;        //0 off, 1 on, 2/3 comparison: only the 1st, 3rd ... / 2nd, 4th ... computer player
	int Provider;       //index into LLM_ProviderName
	char BaseUrl[256];  //OpenAI-compatible endpoint without /chat/completions
	char Model[128];
	char ApiKey[512];   //bearer token, may be empty (local Ollama)
	int Interval;       //index into LLM_IntervalSeconds
};

extern LlmSettings LLMSET;
extern const char* LLM_ProviderName[LLM_NPROVIDERS];
extern const int LLM_IntervalSeconds[LLM_NINTERVALS];

//Fills BaseUrl and Model with the defaults of a provider (not for "custom")
void LlmSettings_ApplyPreset( LlmSettings* S, int Provider );

//Reads llm_adviser.cfg and starts the background thread (at game start)
void LlmSettings_Startup();
//Stops the background thread (at game exit)
void LlmSettings_Shutdown();
//Takes new settings and writes llm_adviser.cfg
void LlmSettings_Apply( const LlmSettings* S );

//Sends a short test question with the given settings; the result appears in
//the status text
void LlmAdvisor_Test( const LlmSettings* S );

//One line for the settings page
void LlmAdvisor_StatusText( char* Dest, int Len );

//--- called from the game loop (AiDirector.cpp), main thread only ---

bool LlmAdvisor_Enabled();
//Latest state of the game; Session changes when a new game starts
void LlmAdvisor_PostState( const LlmState& S, unsigned int Session, bool Mission, bool Paused );
//Decisions of the model for this session that were not taken yet
int LlmAdvisor_TakeDecisions( unsigned int Session, LlmDecision* Out, int MaxOut );

//Counters of one game (session), for the line under the resource bar
struct LlmStats
{
	int Answers;      //usable answers of the model
	int Failures;     //requests that failed or gave no usable answer
	double Tokens;    //tokens counted by the server
	bool TokensKnown; //false if the server never reported its usage
	bool Busy;        //a request is under way
	bool LastFailed;  //the latest request failed
};
#pragma pack(pop)

static_assert( sizeof( LlmSettings ) == 908, "LlmSettings layout differs between source files" );
static_assert( sizeof( LlmStats ) == 24, "LlmStats layout differs between source files" );

void LlmAdvisor_GetStats( unsigned int Session, LlmStats* Out );

#endif
