//Settings of the LLM adviser (Options -> AI Adviser) and control of the
//bridge program tools/llm_bridge. See LlmSettings.cpp and docs/LLM-ANBINDUNG.md.

#ifndef LLM_SETTINGS_H
#define LLM_SETTINGS_H

#define LLM_NPROVIDERS 5
#define LLM_PROVIDER_CUSTOM 4
#define LLM_NINTERVALS 6

struct LlmSettings
{
	int Enabled;        //0/1: the game exchanges data with the bridge (llm_bridge.on)
	int Provider;       //index into LLM_ProviderName
	char BaseUrl[256];  //OpenAI-compatible endpoint without /chat/completions
	char Model[128];
	char ApiKey[512];   //bearer token, may be empty (local Ollama)
	int Interval;       //index into LLM_IntervalSeconds
	int AutoStart;      //0/1: the game starts and stops the bridge itself
	char Python[128];   //command that runs Python, e.g. "pyw" or "C:\Python312\pythonw.exe"
};

extern LlmSettings LLMSET;
extern const char* LLM_ProviderName[LLM_NPROVIDERS];
extern const int LLM_IntervalSeconds[LLM_NINTERVALS];

//Fills BaseUrl and Model with the defaults of a provider (not for "custom")
void LlmSettings_ApplyPreset( LlmSettings* S, int Provider );

//Reads llm_bridge.cfg; at game start, also starts the bridge if wanted
void LlmSettings_Startup();
//Stops the bridge when the game exits
void LlmSettings_Shutdown();
//Writes llm_bridge.cfg, switches llm_bridge.on and (re)starts or stops the bridge
void LlmSettings_Apply( const LlmSettings* S );

//One line for the settings page: is the bridge running, and its last message
void LlmBridge_StatusText( char* Dest, int Len );

#endif
