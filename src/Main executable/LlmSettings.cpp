//=========================================================================//
//              LLM adviser: settings and built-in HTTP client             //
//=========================================================================//
//The settings page (Options -> AI Adviser, ProcessAiAdviserOptions() in
//Interface.cpp) edits LLMSET. The settings are kept in llm_adviser.cfg in the
//game folder, a plain "key=value" file:
//
//  enabled=1
//  provider=0
//  base_url=http://localhost:11434/v1
//  model=qwen3:14b
//  api_key=
//  plan_seconds=300
//
//enabled: 0 off, 1 on, 2 and 3 comparison (every second computer player).
//
//A background thread asks the model. Windows' own HTTP library (WinHTTP) is
//used, so no other program is needed. The thread never touches the game:
//
//  main thread, every 3 s (AiBridge_Process in AiDirector.cpp):
//      LlmAdvisor_PostState()     copies the state of the computer players
//      LlmAdvisor_TakeDecisions() takes the model's latest answer, which the
//                                 game turns into recorded game commands
//  background thread, every "interval" seconds and when a pause between two
//  waves begins:
//      question from the latest state -> POST <base_url>/chat/completions
//      -> check the answer (LlmCore.cpp) -> decisions for the main thread
//
//Every exchange is written to llm_adviser.log in the game folder, and to
//llm_plans.jsonl with the whole situation: material to train or test a model
//on this game later.

#include <windows.h>
#include <winhttp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <string>
#include "LlmSettings.h"

#pragma comment( lib, "winhttp.lib" )

#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

static const char* kCfgFile = "llm_adviser.cfg";
static const char* kLogFile = "llm_adviser.log";
static const char* kPlanFile = "llm_plans.jsonl";

const char* LLM_ProviderName[LLM_NPROVIDERS] = {
	"Ollama (local)",
	"Anthropic Claude",
	"Google Gemini",
	"xAI Grok",
	"Custom server"
};

//Default address and model per provider. The model names are only a
//starting point; the providers rename their models from time to time.
static const char* kPresetUrl[LLM_NPROVIDERS] = {
	"http://localhost:11434/v1",
	"https://api.anthropic.com/v1",
	"https://generativelanguage.googleapis.com/v1beta/openai",
	"https://api.x.ai/v1",
	""
};
static const char* kPresetModel[LLM_NPROVIDERS] = {
	"qwen3:14b",
	"claude-haiku-5-5",
	"gemini-2.5-flash",
	"grok-3-mini",
	""
};

const int LLM_IntervalSeconds[LLM_NINTERVALS] = { 120, 180, 300, 480, 600, 900 };

static const int kTimeoutMs = 180000;   //answer of the model (thinking models are slow)
static const int kMaxTokens = 4000; //upper limit only; thinking models need room
static const DWORD kStaleStateMs = 20000; //older state: no game is running

LlmSettings LLMSET;

//--- shared between the main thread and the background thread (Lock) ---
static CRITICAL_SECTION Lock;
static bool LockReady = false;
static LlmSettings Shared;            //settings the thread works with
static bool TestWanted = false;
static LlmSettings TestSettings;
static LlmState State;
static unsigned int StateSession = 0;
static bool StateMission = false;
static bool StatePaused = false;
static DWORD StateTime = 0;           //0 = no state yet
static LlmDecision Decisions[LLM_MAX_NATIONS];
static int NDecisions = 0;
static unsigned int DecisionSession = 0;
static std::string StatusLine;
static LlmStats Stats;
static unsigned int StatsSession = 0;
//------------------------------------------------------------------------

static HANDLE Thread = NULL;
static HANDLE WakeEvent = NULL;
static volatile LONG StopThread = 0;
static HINTERNET Session = NULL;      //closed on exit to abort a request
static bool NoJsonMode = false;       //server refused response_format
static bool NoNativeOllama = false;   //no Ollama API (/api/chat) at this address
static bool NoThinkFields = false;    //server refused "think"/"reasoning_effort"
static bool UsedNativeLogged = false;
static DWORD TestDoneAt = 0;          //the test result stays on screen for a while
static unsigned int DiagSession = 0;  //game whose description was logged

//-------------------------------------------------------------------------//

static void CopyLimited( char* Dest, const char* Src, size_t Size )
{
	strncpy( Dest, Src, Size - 1 );
	Dest[Size - 1] = 0;
}

//Removes spaces and line breaks at both ends (pasted keys often carry them)
static void Trim( char* s )
{
	size_t L = strlen( s );
	while (L > 0 && (unsigned char) s[L - 1] <= ' ')
	{
		s[--L] = 0;
	}
	size_t i = 0;
	while (s[i] && (unsigned char) s[i] <= ' ')
	{
		i++;
	}
	if (i)
	{
		memmove( s, s + i, L - i + 1 );
	}
}

static int IntervalIndex( int Seconds )
{
	int Best = 0;
	for (int i = 0; i < LLM_NINTERVALS; i++)
	{
		if (LLM_IntervalSeconds[i] <= Seconds)
		{
			Best = i;
		}
	}
	return Best;
}

void LlmSettings_ApplyPreset( LlmSettings* S, int Provider )
{
	if (Provider < 0 || Provider >= LLM_NPROVIDERS || Provider == LLM_PROVIDER_CUSTOM)
	{
		return;
	}
	CopyLimited( S->BaseUrl, kPresetUrl[Provider], sizeof( S->BaseUrl ) );
	CopyLimited( S->Model, kPresetModel[Provider], sizeof( S->Model ) );
}

static void LoadSettings( LlmSettings* S )
{
	memset( S, 0, sizeof( *S ) );
	LlmSettings_ApplyPreset( S, 0 );
	S->Interval = 2; //5 minutes

	FILE* F = fopen( kCfgFile, "r" );
	if (!F)
	{
		return;
	}
	char Line[1024];
	while (fgets( Line, sizeof( Line ), F ))
	{
		char* Eq = strchr( Line, '=' );
		if (!Eq || Line[0] == '#')
		{
			continue;
		}
		*Eq = 0;
		char* Key = Line;
		char* Val = Eq + 1;
		Trim( Key );
		Trim( Val );
		if (!strcmp( Key, "enabled" ))
		{
			S->Enabled = atoi( Val );
			S->Enabled = S->Enabled < 0 || S->Enabled > 3 ? 1 : S->Enabled;
		}
		else if (!strcmp( Key, "provider" ))
		{
			S->Provider = atoi( Val );
			if (S->Provider < 0 || S->Provider >= LLM_NPROVIDERS)
			{
				S->Provider = LLM_PROVIDER_CUSTOM;
			}
		}
		else if (!strcmp( Key, "base_url" ))
		{
			CopyLimited( S->BaseUrl, Val, sizeof( S->BaseUrl ) );
		}
		else if (!strcmp( Key, "model" ))
		{
			CopyLimited( S->Model, Val, sizeof( S->Model ) );
		}
		else if (!strcmp( Key, "api_key" ))
		{
			CopyLimited( S->ApiKey, Val, sizeof( S->ApiKey ) );
		}
		else if (!strcmp( Key, "plan_seconds" ))
		{
			S->Interval = IntervalIndex( atoi( Val ) );
		}
	}
	fclose( F );
}

static void SaveSettings( const LlmSettings* S )
{
	FILE* F = fopen( kCfgFile, "w" );
	if (!F)
	{
		return;
	}
	fprintf( F, "# Written by the game (Options -> AI Adviser).\n" );
	fprintf( F, "# Contains your API key: do not share this file.\n" );
	fprintf( F, "enabled=%d\n", S->Enabled );
	fprintf( F, "provider=%d\n", S->Provider );
	fprintf( F, "base_url=%s\n", S->BaseUrl );
	fprintf( F, "model=%s\n", S->Model );
	fprintf( F, "api_key=%s\n", S->ApiKey );
	fprintf( F, "plan_seconds=%d\n", LLM_IntervalSeconds[S->Interval] );
	fclose( F );
}

//-------------------------------------------------------------------------//

static void Log( const std::string& Text )
{
	FILE* F = fopen( kLogFile, "a" );
	if (!F)
	{
		return;
	}
	char Stamp[16];
	time_t Now = time( NULL );
	strftime( Stamp, sizeof( Stamp ), "%H:%M:%S", localtime( &Now ) );
	size_t Pos = 0;
	while (Pos < Text.size())
	{
		size_t Nl = Text.find( '\n', Pos );
		std::string Line = Text.substr( Pos, Nl == std::string::npos ? std::string::npos : Nl - Pos );
		if (!Line.empty())
		{
			fprintf( F, "%s %s\n", Stamp, Line.c_str() );
		}
		if (Nl == std::string::npos)
		{
			break;
		}
		Pos = Nl + 1;
	}
	fclose( F );
}

//One line of JSON per plan: situation, answer, and in the situation how the
//earlier plans ended
static void SavePlan( const std::string& Model, unsigned int Game, int Tick, const std::string& Question, const std::string& Answer )
{
	size_t a = Answer.find( '{' );
	size_t b = Answer.rfind( '}' );
	FILE* F = a == std::string::npos || b == std::string::npos ? NULL : fopen( kPlanFile, "a" );
	if (!F)
	{
		return;
	}
	std::string A = Answer.substr( a, b - a + 1 );
	for (size_t i = 0; i < A.size(); i++)
	{
		A[i] = A[i] == '\n' || A[i] == '\r' ? ' ' : A[i];
	}
	fprintf( F, "{\"model\":\"%s\",\"time\":%u,\"game\":%u,\"tick\":%d,\"situation\":%s,\"answer\":%s}\n",
		LlmCore_Printable( Model, 100 ).c_str(), (unsigned int) time( NULL ), Game, Tick, Question.c_str(), A.c_str() );
	fclose( F );
}

//Status line for the settings page; also logged if it changed
static void SetStatus( const std::string& Text, bool ToLog )
{
	char Stamp[16];
	time_t Now = time( NULL );
	strftime( Stamp, sizeof( Stamp ), "%H:%M:%S", localtime( &Now ) );
	bool Changed;
	EnterCriticalSection( &Lock );
	std::string Old = StatusLine.size() > 9 ? StatusLine.substr( 9 ) : "";
	Changed = ( Old != Text );
	StatusLine = std::string( Stamp ) + " " + Text;
	LeaveCriticalSection( &Lock );
	if (ToLog && Changed)
	{
		Log( Text );
	}
}

static std::wstring Widen( const std::string& S )
{
	if (S.empty())
	{
		return std::wstring();
	}
	int N = MultiByteToWideChar( CP_UTF8, 0, S.c_str(), int( S.size() ), NULL, 0 );
	std::wstring W( N, L'\0' );
	MultiByteToWideChar( CP_UTF8, 0, S.c_str(), int( S.size() ), &W[0], N );
	return W;
}

static std::string WinHttpErrorText( DWORD Err )
{
	switch (Err)
	{
	case ERROR_WINHTTP_TIMEOUT:
		return "no answer in time (model too slow or server not reachable)";
	case ERROR_WINHTTP_NAME_NOT_RESOLVED:
		return "server name not found (check the server URL)";
	case ERROR_WINHTTP_CANNOT_CONNECT:
		return "cannot connect (server not running, wrong address or port, or firewall)";
	case ERROR_WINHTTP_CONNECTION_ERROR:
		return "connection lost";
	case ERROR_WINHTTP_SECURE_FAILURE:
		return "secure connection failed (https certificate or TLS problem)";
	case ERROR_WINHTTP_INVALID_URL:
	case ERROR_WINHTTP_UNRECOGNIZED_SCHEME:
		return "server URL is not valid (must start with http:// or https://)";
	case ERROR_WINHTTP_OPERATION_CANCELLED:
		return "cancelled";
	}
	char b[64];
	sprintf( b, "network error %u", (unsigned int) Err );
	return b;
}

static bool OpenSession()
{
	if (Session)
	{
		return true;
	}
	Session = WinHttpOpen( L"CossacksAiAdviser/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
		WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
	if (!Session)
	{//Before Windows 8.1
		Session = WinHttpOpen( L"CossacksAiAdviser/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
			WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
	}
	if (!Session)
	{
		return false;
	}
	DWORD Protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
	if (!WinHttpSetOption( Session, WINHTTP_OPTION_SECURE_PROTOCOLS, &Protocols, sizeof( Protocols ) ))
	{//Windows without TLS 1.3 support
		Protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
		WinHttpSetOption( Session, WINHTTP_OPTION_SECURE_PROTOCOLS, &Protocols, sizeof( Protocols ) );
	}
	WinHttpSetTimeouts( Session, 15000, 15000, 30000, kTimeoutMs );
	return true;
}

//POST of a JSON body. Returns false on network errors (*Error says why);
//otherwise *Status is the HTTP status and *Response the body.
static bool HttpPost( const std::string& Url, const std::string& Key, const std::string& Body,
	int* Status, std::string* Response, std::string* Error )
{
	if (!OpenSession())
	{
		*Error = WinHttpErrorText( GetLastError() );
		return false;
	}
	std::wstring WUrl = Widen( Url );
	URL_COMPONENTS UC;
	memset( &UC, 0, sizeof( UC ) );
	UC.dwStructSize = sizeof( UC );
	UC.dwSchemeLength = (DWORD) -1;
	UC.dwHostNameLength = (DWORD) -1;
	UC.dwUrlPathLength = (DWORD) -1;
	UC.dwExtraInfoLength = (DWORD) -1;
	if (WUrl.empty() || !WinHttpCrackUrl( WUrl.c_str(), 0, 0, &UC ))
	{
		*Error = WinHttpErrorText( ERROR_WINHTTP_INVALID_URL );
		return false;
	}
	std::wstring Host( UC.lpszHostName, UC.dwHostNameLength );
	std::wstring Path( UC.lpszUrlPath, UC.dwUrlPathLength );
	if (UC.lpszExtraInfo)
	{
		Path += std::wstring( UC.lpszExtraInfo, UC.dwExtraInfoLength );
	}
	bool Secure = ( UC.nScheme == INTERNET_SCHEME_HTTPS );

	bool Ok = false;
	HINTERNET Connect = WinHttpConnect( Session, Host.c_str(), UC.nPort, 0 );
	HINTERNET Request = Connect ? WinHttpOpenRequest( Connect, L"POST", Path.c_str(), NULL,
		WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, Secure ? WINHTTP_FLAG_SECURE : 0 ) : NULL;
	if (Request)
	{
		std::wstring Headers = L"Content-Type: application/json\r\n";
		if (!Key.empty())
		{
			Headers += L"Authorization: Bearer " + Widen( Key ) + L"\r\n";
		}
		if (WinHttpSendRequest( Request, Headers.c_str(), (DWORD) -1L, (LPVOID) Body.data(),
			(DWORD) Body.size(), (DWORD) Body.size(), 0 )
			&& WinHttpReceiveResponse( Request, NULL ))
		{
			DWORD Code = 0;
			DWORD Size = sizeof( Code );
			WinHttpQueryHeaders( Request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
				WINHTTP_HEADER_NAME_BY_INDEX, &Code, &Size, WINHTTP_NO_HEADER_INDEX );
			*Status = int( Code );
			Response->clear();
			Ok = true;
			while (true)
			{
				DWORD Avail = 0;
				if (!WinHttpQueryDataAvailable( Request, &Avail ))
				{
					Ok = false;
					break;
				}
				if (!Avail)
				{
					break;
				}
				std::string Chunk( Avail, '\0' );
				DWORD Read = 0;
				if (!WinHttpReadData( Request, &Chunk[0], Avail, &Read ))
				{
					Ok = false;
					break;
				}
				Response->append( Chunk.data(), Read );
				if (Response->size() > 4 * 1024 * 1024)
				{
					break;
				}
			}
		}
	}
	if (!Ok)
	{
		*Error = WinHttpErrorText( GetLastError() );
	}
	if (Request)
	{
		WinHttpCloseHandle( Request );
	}
	if (Connect)
	{
		WinHttpCloseHandle( Connect );
	}
	return Ok;
}

//Asks the model once. Returns false and fills *Error on any failure.
static std::string HttpErrorText( int Status, const std::string& Detail )
{
	char b[48];
	sprintf( b, "server answered HTTP %d", Status );
	std::string Error = b;
	if (Status == 401 || Status == 403)
	{
		Error += " (API key missing or not valid)";
	}
	else if (Status == 404)
	{
		Error += " (check server URL and model name)";
	}
	else if (Status == 429)
	{
		Error += " (rate limit or no credit left)";
	}
	if (!Detail.empty())
	{
		Error += ": " + Detail;
	}
	return Error;
}

static bool Contains( const std::string& Text, const char* Part )
{
	std::string L = Text;
	for (size_t i = 0; i < L.size(); i++)
	{
		L[i] = char( tolower( (unsigned char) L[i] ) );
	}
	return L.find( Part ) != std::string::npos;
}

//Asks the model once. Returns false and fills *Error on any failure.
//
//Local servers are first asked in the way that is fastest for them, and the
//game falls back step by step when a server does not understand it:
//  1. Ollama's own API /api/chat with "think": false (provider "Ollama" only)
//  2. /chat/completions with "think": false, "reasoning_effort": "none"
//     (providers "Ollama" and "Custom server")
//  3. /chat/completions as the OpenAI API defines it
//Each fallback is remembered until the server URL or the provider changes.
static bool AskModel( const LlmSettings& S, const std::string& System, const std::string& User,
	int MaxTokens, std::string* Content, double* Seconds, std::string* Error, int* Tokens = 0 )
{
	std::string Base = S.BaseUrl;
	while (!Base.empty() && Base[Base.size() - 1] == '/')
	{
		Base.erase( Base.size() - 1 );
	}
	if (Base.empty())
	{
		*Error = "no server URL";
		return false;
	}
	if (!S.Model[0])
	{
		*Error = "no model name";
		return false;
	}

	std::string Question = User;
	if (!strncmp( S.Model, "qwen3", 5 ))
	{//Qwen3 thinks at length before it answers; this asks it not to
		Question += " /no_think";
	}
	bool Local = ( S.Provider == 0 || S.Provider == LLM_PROVIDER_CUSTOM );
	DWORD Start = GetTickCount();

	//1. Ollama's own API
	if (S.Provider == 0 && !NoNativeOllama)
	{
		std::string Root = Base;
		if (Root.size() >= 3 && Root.compare( Root.size() - 3, 3, "/v1" ) == 0)
		{
			Root.erase( Root.size() - 3 );
		}
		std::string Body = LlmCore_BuildOllamaRequest( S.Model, System, Question, !NoJsonMode, MaxTokens, 0.2 );
		int Status = 0;
		std::string Response;
		if (!HttpPost( Root + "/api/chat", S.ApiKey, Body, &Status, &Response, Error ))
		{
			return false;
		}
		if (Status == 200)
		{
			*Seconds = ( GetTickCount() - Start ) / 1000.0;
			if (LlmCore_ExtractOllamaContent( Response, Content, Error, Tokens ))
			{
				if (!UsedNativeLogged)
				{
					UsedNativeLogged = true;
					Log( "using Ollama API /api/chat with thinking off" );
				}
				return true;
			}
			if (Contains( Response, "\"choices\"" ) || !Contains( Response, "\"message\"" ))
			{//Not Ollama behind this address: use the OpenAI API from now on
				NoNativeOllama = true;
				Log( "no Ollama API (/api/chat) at this address, using /chat/completions" );
			}
			else
			{
				return false;
			}
		}
		else
		{
			std::string Detail = LlmCore_ErrorText( Response );
			if (Status == 404 && Contains( Detail, "model" ) && Contains( Detail, "not found" ))
			{//Ollama itself: the model is not there
				*Error = HttpErrorText( Status, Detail );
				return false;
			}
			if (Status == 401 || Status == 403)
			{
				*Error = HttpErrorText( Status, Detail );
				return false;
			}
			//404, 405, 400 ...: no Ollama API behind this address (a proxy)
			NoNativeOllama = true;
			char b[64];
			sprintf( b, "no Ollama API (/api/chat, HTTP %d) at this address", Status );
			Log( std::string( b ) + ", using /chat/completions" );
		}
	}

	//2./3. OpenAI-compatible API
	std::string Url = Base + "/chat/completions";
	for (int Attempt = 0; Attempt < 3; Attempt++)
	{
		bool ThinkOff = Local && !NoThinkFields;
		std::string Body = LlmCore_BuildRequest( S.Model, System, Question, !NoJsonMode, MaxTokens, 0.2, ThinkOff );
		int Status = 0;
		std::string Response;
		if (!HttpPost( Url, S.ApiKey, Body, &Status, &Response, Error ))
		{
			return false;
		}
		if (Status == 200)
		{
			*Seconds = ( GetTickCount() - Start ) / 1000.0;
			return LlmCore_ExtractContent( Response, Content, Error, Tokens );
		}
		std::string Detail = LlmCore_ErrorText( Response );
		if (( Status == 400 || Status == 422 ) && !NoJsonMode && Contains( Detail, "response_format" ))
		{//The server does not know the JSON mode: ask again without it
			NoJsonMode = true;
			Log( "server refused response_format, asking without it" );
			continue;
		}
		if (( Status == 400 || Status == 422 ) && ThinkOff)
		{//The server refuses the extra fields: ask again without them
			NoThinkFields = true;
			Log( "server refused think/reasoning_effort, asking without them: " + Detail );
			continue;
		}
		*Error = HttpErrorText( Status, Detail );
		return false;
	}
	*Error = "server refused the request";
	return false;
}

//-------------------------------------------------------------------------//

static void RunTest( const LlmSettings& S )
{
	SetStatus( "Testing the connection...", false );
	std::string Content, Error;
	double Seconds = 0;
	if (AskModel( S, "You check a connection. Reply with the JSON object {\"ok\": true} and nothing else.",
		"Are you there?", 200, &Content, &Seconds, &Error ))
	{
		char b[64];
		sprintf( b, " answered in %.1f s.", Seconds );
		SetStatus( std::string( "Test OK: " ) + LlmCore_Printable( S.Model, 60 ) + b, true );
	}
	else
	{
		SetStatus( "Test failed: " + Error, true );
	}
}

static DWORD WINAPI ThreadMain( LPVOID )
{
	DWORD LastAsk = 0;
	bool Asked = false;
	unsigned int LastSession = 0;
	int LastPhase = 0;
	int LastPeace = 0;
	DWORD PauseSeen = 0;                 //begin of a pause that has no plan yet

	while (!StopThread)
	{
		EnterCriticalSection( &Lock );
		LlmSettings S = Shared;
		bool Test = TestWanted;
		LlmSettings T = TestSettings;
		TestWanted = false;
		LlmState St = State;
		unsigned int Sess = StateSession;
		bool Mission = StateMission;
		bool Paused = StatePaused;
		DWORD Age = StateTime ? GetTickCount() - StateTime : 0xFFFFFFFF;
		LeaveCriticalSection( &Lock );

		if (Test)
		{
			RunTest( T );
			TestDoneAt = GetTickCount();
			if (!TestDoneAt)
			{
				TestDoneAt = 1;
			}
			continue;
		}
		bool ShowTest = TestDoneAt && GetTickCount() - TestDoneAt < 30000;

		DWORD Wait = 2000;
		if (!S.Enabled)
		{
			if (!ShowTest)
			{
				SetStatus( "The adviser is switched off.", true );
			}
		}
		else if (Age > kStaleStateMs)
		{
			if (!ShowTest)
			{
				SetStatus( "Waiting for a game (random map with computer players).", true );
			}
		}
		else if (St.N == 0)
		{//Loading or leaving a game: no nations yet
			Wait = 1000;
		}
		else if (Sess != DiagSession)
		{//New game: write down what the adviser sees, once
			DiagSession = Sess;
			std::string D = "new or loaded game:";
			int With = -1;          //strongest computer player of each kind
			int Without = -1;
			for (int i = 0; i < St.N; i++)
			{
				char b[96];
				const LlmNation& N = St.Nations[i];
				sprintf( b, " nation %d %s", N.Nation, N.Computer ? "computer" : "human" );
				D += b;
				if (N.Computer)
				{
					static const char* Level[4] = { "easy", "normal", "hard", "very hard" };
					sprintf( b, " (%s)", N.Difficulty >= 0 && N.Difficulty < 4 ? Level[N.Difficulty] : "?" );
					D += b;
				}
				D += N.Computer ? ( N.Advised ? " with adviser" : " without adviser" ) : "";
				if (N.Computer)
				{
					sprintf( b, ", army %d", N.Power );
					D += b;
					int* P = N.Advised ? &With : &Without;
					*P = N.Power > *P ? N.Power : *P;
				}
				D += i + 1 < St.N ? "," : "";
			}
			D += Mission ? "; mission: not advised" : "; random map";
			if (Paused)
			{
				D += ", paused";
			}
			Log( D );
			if (With >= 0 && Without >= 0 && ( With > 2 * Without + 500 || Without > 2 * With + 500 ))
			{
				Log( "This comparison says nothing about the adviser: the computer players are not equally strong. Start a new map for it." );
			}
			continue;
		}
		else if (Mission)
		{
			SetStatus( "A mission is running: the adviser works on random maps only.", true );
		}
		else if (Paused)
		{
			SetStatus( "Game paused.", true );
		}
		else
		{
			int NAdvise = 0;
			std::string Question = LlmCore_BuildQuestion( St, &NAdvise );
			DWORD Interval = LLM_IntervalSeconds[S.Interval] * 1000;
			//A new pause: the results of the last wave are in soon, and the
			//plan for the next one should not wait
			if (Sess == LastSession && St.Phase == 2 && LastPhase != 2)
			{
				PauseSeen = GetTickCount();
				PauseSeen = PauseSeen ? PauseSeen : 1;
			}
			LastPhase = St.Phase;
			//Peace time: nobody can attack yet, so ask seldom, and once more
			//shortly before it ends
			const int kLastSeconds = 150;
			const bool PeaceEnds = Sess == LastSession && LastPeace > kLastSeconds && St.PeaceTimeLeft <= kLastSeconds;
			LastPeace = St.PeaceTimeLeft;
			if (St.PeaceTimeLeft > kLastSeconds && Interval < 600000)
			{
				Interval = 600000;
			}
			const bool ForWave = PauseSeen && GetTickCount() - PauseSeen > 20000;
			if (!NAdvise)
			{
				bool Any = false;
				for (int i = 0; i < St.N; i++)
				{
					Any = Any || ( St.Nations[i].Computer && St.Nations[i].Advised );
				}
				SetStatus( Any ? "Waiting until the advised computer player has an army." : "No computer players to advise (only human players).", true );
			}
			else if (!Asked || Sess != LastSession || GetTickCount() - LastAsk >= Interval || ForWave || PeaceEnds)
			{
				Asked = true;
				PauseSeen = 0;
				LastSession = Sess;
				LastAsk = GetTickCount();
				SetStatus( "Asking the model...", false );
				EnterCriticalSection( &Lock );
				if (StatsSession != Sess)
				{//New game: counters start at zero
					memset( &Stats, 0, sizeof( Stats ) );
					StatsSession = Sess;
				}
				Stats.Busy = true;
				LeaveCriticalSection( &Lock );

				std::string Content, Error, Reasons;
				double Seconds = 0;
				int Tokens = -1;
				bool Ok = AskModel( S, LlmCore_SystemPrompt(), Question, kMaxTokens, &Content, &Seconds, &Error, &Tokens );
				EnterCriticalSection( &Lock );
				Stats.Busy = false;
				if (Tokens > 0)
				{//Tokens cost money even when the answer is unusable
					Stats.Tokens += Tokens;
					Stats.TokensKnown = true;
				}
				LeaveCriticalSection( &Lock );
				char TokenText[48] = "";
				if (Tokens > 0)
				{
					sprintf( TokenText, ", %d tokens", Tokens );
				}
				if (!Ok)
				{
					EnterCriticalSection( &Lock );
					Stats.Failures++;
					Stats.LastFailed = true;
					LeaveCriticalSection( &Lock );
					SetStatus( Error, true );
				}
				else
				{
					LlmDecision D[LLM_MAX_NATIONS];
					int N = LlmCore_ParseOrders( Content, St, D, LLM_MAX_NATIONS, &Reasons, &Error );
					EnterCriticalSection( &Lock );
					if (N < 0)
					{
						Stats.Failures++;
						Stats.LastFailed = true;
					}
					else
					{
						Stats.Answers++;
						Stats.LastFailed = false;
					}
					LeaveCriticalSection( &Lock );
					if (N < 0)
					{
						SetStatus( "unusable answer from the model: " + Error + TokenText, true );
						Log( "answer was: " + LlmCore_Printable( Content, 300 ) );
					}
					else
					{
						EnterCriticalSection( &Lock );
						memcpy( Decisions, D, sizeof( D[0] ) * N );
						NDecisions = N;
						DecisionSession = Sess;
						LeaveCriticalSection( &Lock );
						Log( Reasons );
						SavePlan( S.Model, Sess, St.Tick, Question, Content );
						char b[160];
						sprintf( b, "Model answered in %.1f s with plans for %d computer player(s)%s.", Seconds, N, TokenText );
						SetStatus( b, true );
					}
				}
				continue;
			}
			else
			{
				Wait = 1000;
			}
		}
		WaitForSingleObject( WakeEvent, Wait );
	}
	return 0;
}

//-------------------------------------------------------------------------//

void LlmSettings_Startup()
{
	LoadSettings( &LLMSET );
	InitializeCriticalSection( &Lock );
	LockReady = true;
	Shared = LLMSET;
	StatusLine.clear();
	Log( std::string( "game started; adviser " ) + ( LLMSET.Enabled > 1 ? "in comparison" : ( LLMSET.Enabled ? "on" : "off" ) )
		+ ", server " + LLMSET.BaseUrl + ", model " + LLMSET.Model
		+ ", API key " + ( LLMSET.ApiKey[0] ? "set" : "empty" ) );
	WakeEvent = CreateEvent( NULL, FALSE, FALSE, NULL );
	DWORD Id;
	Thread = CreateThread( NULL, 0, &ThreadMain, NULL, 0, &Id );
	if (Thread)
	{//Keep the game smooth
		SetThreadPriority( Thread, THREAD_PRIORITY_BELOW_NORMAL );
	}
}

void LlmSettings_Shutdown()
{
	if (!Thread)
	{
		return;
	}
	InterlockedExchange( &StopThread, 1 );
	SetEvent( WakeEvent );
	//Closing the session aborts a request that is still waiting for the model
	if (Session)
	{
		WinHttpCloseHandle( Session );
	}
	WaitForSingleObject( Thread, 3000 );
	//If it is still busy, the process ends it on exit
}

void LlmSettings_Apply( const LlmSettings* S )
{
	LLMSET = *S;
	Trim( LLMSET.BaseUrl );
	Trim( LLMSET.Model );
	Trim( LLMSET.ApiKey );
	SaveSettings( &LLMSET );
	Log( std::string( "settings applied; adviser " ) + ( LLMSET.Enabled > 1 ? "in comparison" : ( LLMSET.Enabled ? "on" : "off" ) )
		+ ", server " + LLMSET.BaseUrl + ", model " + LLMSET.Model
		+ ", API key " + ( LLMSET.ApiKey[0] ? "set" : "empty" ) );
	if (LockReady)
	{
		EnterCriticalSection( &Lock );
		bool ServerChanged = strcmp( Shared.BaseUrl, LLMSET.BaseUrl ) != 0 || Shared.Provider != LLMSET.Provider;
		Shared = LLMSET;
		LeaveCriticalSection( &Lock );
		if (ServerChanged)
		{//Learn again what the server understands
			NoJsonMode = false;
			NoNativeOllama = false;
			NoThinkFields = false;
			UsedNativeLogged = false;
		}
		SetEvent( WakeEvent );
	}
}

void LlmAdvisor_Test( const LlmSettings* S )
{
	if (!LockReady)
	{
		return;
	}
	LlmSettings T = *S;
	Trim( T.BaseUrl );
	Trim( T.Model );
	Trim( T.ApiKey );
	EnterCriticalSection( &Lock );
	TestSettings = T;
	TestWanted = true;
	StatusLine = "Testing the connection...";
	LeaveCriticalSection( &Lock );
	SetEvent( WakeEvent );
}

void LlmAdvisor_StatusText( char* Dest, int Len )
{
	std::string S;
	if (LockReady)
	{
		EnterCriticalSection( &Lock );
		S = StatusLine;
		LeaveCriticalSection( &Lock );
	}
	CopyLimited( Dest, LlmCore_Printable( S, Len - 1 ).c_str(), Len );
}

bool LlmAdvisor_Enabled()
{
	return LLMSET.Enabled != 0;
}

void LlmAdvisor_PostState( const LlmState& S, unsigned int Sess, bool Mission, bool Paused )
{
	if (!LockReady)
	{
		return;
	}
	EnterCriticalSection( &Lock );
	State = S;
	StateSession = Sess;
	StateMission = Mission;
	StatePaused = Paused;
	StateTime = GetTickCount();
	if (!StateTime)
	{
		StateTime = 1;
	}
	LeaveCriticalSection( &Lock );
}

int LlmAdvisor_TakeDecisions( unsigned int Sess, LlmDecision* Out, int MaxOut )
{
	if (!LockReady)
	{
		return 0;
	}
	int N = 0;
	EnterCriticalSection( &Lock );
	if (DecisionSession == Sess)
	{
		N = NDecisions < MaxOut ? NDecisions : MaxOut;
		memcpy( Out, Decisions, sizeof( Out[0] ) * N );
	}
	NDecisions = 0;
	LeaveCriticalSection( &Lock );
	return N;
}

void LlmAdvisor_GetStats( unsigned int Sess, LlmStats* Out )
{
	memset( Out, 0, sizeof( *Out ) );
	if (!LockReady)
	{
		return;
	}
	EnterCriticalSection( &Lock );
	if (StatsSession == Sess)
	{
		*Out = Stats;
	}
	LeaveCriticalSection( &Lock );
}
