//=========================================================================//
//              LLM adviser: settings and bridge process                   //
//=========================================================================//
//The settings page (Options -> AI Adviser, see ProcessAiAdviserOptions() in
//Interface.cpp) edits LLMSET. They are kept in llm_bridge.cfg in the game
//folder, a plain "key=value" file that the bridge program
//(llm_bridge\cossacks_llm_bridge.py) reads as well:
//
//  enabled=1
//  provider=0
//  base_url=http://localhost:11434/v1
//  model=qwen3:14b
//  api_key=
//  interval_seconds=45
//  autostart=1
//  python=pyw
//
//"enabled" is mirrored by the file llm_bridge.on, which is what the game
//itself checks every few seconds (AiBridge_Process in AiDirector.cpp).
//
//With autostart the game runs the bridge as a hidden child process inside a
//job object, so that it ends together with the game, even after a crash.
//
//Nothing here touches the simulation: the bridge only proposes orders, which
//AiDirector.cpp turns into recorded game commands.

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "LlmSettings.h"

static const char* kCfgFile = "llm_bridge.cfg";
static const char* kSwitchFile = "llm_bridge.on";
static const char* kLogFile = "llm_bridge.log";
static const char* kScript = "llm_bridge\\cossacks_llm_bridge.py";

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

const int LLM_IntervalSeconds[LLM_NINTERVALS] = { 20, 30, 45, 60, 90, 120 };

LlmSettings LLMSET;

static HANDLE BridgeProcess = NULL;
static HANDLE BridgeJob = NULL;
static DWORD BridgeStartError = 0;   //GetLastError() of the last failed start
static bool BridgeScriptMissing = false;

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
	int Best = 2;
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

static void SetDefaults( LlmSettings* S )
{
	memset( S, 0, sizeof( *S ) );
	S->Enabled = 0;
	S->Provider = 0;
	LlmSettings_ApplyPreset( S, 0 );
	S->Interval = 2; //45 s
	S->AutoStart = 1;
	CopyLimited( S->Python, "pyw", sizeof( S->Python ) );
}

static void LoadSettings( LlmSettings* S )
{
	SetDefaults( S );
	//Older setups switched the bridge on by creating llm_bridge.on by hand
	S->Enabled = ( INVALID_FILE_ATTRIBUTES != GetFileAttributes( kSwitchFile ) );

	FILE* F = fopen( kCfgFile, "r" );
	if (!F)
	{
		//Without a settings file the user runs the bridge by hand, as before
		S->AutoStart = 0;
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
			S->Enabled = atoi( Val ) != 0;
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
		else if (!strcmp( Key, "interval_seconds" ))
		{
			S->Interval = IntervalIndex( atoi( Val ) );
		}
		else if (!strcmp( Key, "autostart" ))
		{
			S->AutoStart = atoi( Val ) != 0;
		}
		else if (!strcmp( Key, "python" ))
		{
			if (Val[0])
			{
				CopyLimited( S->Python, Val, sizeof( S->Python ) );
			}
		}
	}
	fclose( F );
}

static bool SaveSettings( const LlmSettings* S )
{
	FILE* F = fopen( kCfgFile, "w" );
	if (!F)
	{
		return false;
	}
	fprintf( F, "# Written by the game (Options -> AI Adviser). Read by llm_bridge\\cossacks_llm_bridge.py.\n" );
	fprintf( F, "# Contains your API key: do not share this file.\n" );
	fprintf( F, "enabled=%d\n", S->Enabled ? 1 : 0 );
	fprintf( F, "provider=%d\n", S->Provider );
	fprintf( F, "base_url=%s\n", S->BaseUrl );
	fprintf( F, "model=%s\n", S->Model );
	fprintf( F, "api_key=%s\n", S->ApiKey );
	fprintf( F, "interval_seconds=%d\n", LLM_IntervalSeconds[S->Interval] );
	fprintf( F, "autostart=%d\n", S->AutoStart ? 1 : 0 );
	fprintf( F, "python=%s\n", S->Python );
	fclose( F );
	return true;
}

static void SetSwitchFile( bool On )
{
	if (On)
	{
		FILE* F = fopen( kSwitchFile, "a" );
		if (F)
		{
			fclose( F );
		}
	}
	else
	{
		DeleteFile( kSwitchFile );
	}
}

//-------------------------------------------------------------------------//

static bool BridgeRunning()
{
	return BridgeProcess && WAIT_TIMEOUT == WaitForSingleObject( BridgeProcess, 0 );
}

static void StopBridge()
{
	if (BridgeJob)
	{//Ends the whole tree: the "pyw" launcher starts pythonw.exe as a child
		TerminateJobObject( BridgeJob, 0 );
	}
	else if (BridgeRunning())
	{
		TerminateProcess( BridgeProcess, 0 );
	}
	if (BridgeProcess)
	{
		WaitForSingleObject( BridgeProcess, 2000 );
		CloseHandle( BridgeProcess );
		BridgeProcess = NULL;
	}
}

static void StartBridge()
{
	StopBridge();
	BridgeStartError = 0;
	BridgeScriptMissing = ( INVALID_FILE_ATTRIBUTES == GetFileAttributes( kScript ) );
	if (BridgeScriptMissing)
	{
		return;
	}

	char Cmd[512];
	_snprintf( Cmd, sizeof( Cmd ) - 1, "%s \"%s\"", LLMSET.Python, kScript );
	Cmd[sizeof( Cmd ) - 1] = 0;

	if (!BridgeJob)
	{
		BridgeJob = CreateJobObject( NULL, NULL );
		if (BridgeJob)
		{
			JOBOBJECT_EXTENDED_LIMIT_INFORMATION Limits;
			memset( &Limits, 0, sizeof( Limits ) );
			Limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
			if (!SetInformationJobObject( BridgeJob, JobObjectExtendedLimitInformation, &Limits, sizeof( Limits ) ))
			{
				CloseHandle( BridgeJob );
				BridgeJob = NULL;
			}
		}
	}

	STARTUPINFO SI;
	memset( &SI, 0, sizeof( SI ) );
	SI.cb = sizeof( SI );
	PROCESS_INFORMATION PI;
	memset( &PI, 0, sizeof( PI ) );
	//Started suspended so that it is in the job before it can start children
	if (!CreateProcess( NULL, Cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
		NULL, NULL, &SI, &PI ))
	{
		BridgeStartError = GetLastError();
		if (!BridgeStartError)
		{
			BridgeStartError = 1;
		}
		return;
	}
	if (BridgeJob && !AssignProcessToJobObject( BridgeJob, PI.hProcess ))
	{//Not fatal; StopBridge() falls back to TerminateProcess
		CloseHandle( BridgeJob );
		BridgeJob = NULL;
	}
	ResumeThread( PI.hThread );
	CloseHandle( PI.hThread );
	BridgeProcess = PI.hProcess;
}

static void UpdateBridge()
{
	if (LLMSET.Enabled && LLMSET.AutoStart)
	{
		StartBridge(); //restarts, so that a changed Python command takes effect
	}
	else
	{
		StopBridge();
		BridgeStartError = 0;
		BridgeScriptMissing = false;
	}
}

void LlmSettings_Startup()
{
	LoadSettings( &LLMSET );
	if (LLMSET.Enabled && LLMSET.AutoStart)
	{
		StartBridge();
	}
}

void LlmSettings_Shutdown()
{
	StopBridge();
	if (BridgeJob)
	{
		CloseHandle( BridgeJob );
		BridgeJob = NULL;
	}
}

void LlmSettings_Apply( const LlmSettings* S )
{
	LLMSET = *S;
	Trim( LLMSET.BaseUrl );
	Trim( LLMSET.Model );
	Trim( LLMSET.ApiKey );
	Trim( LLMSET.Python );
	if (!LLMSET.Python[0])
	{
		CopyLimited( LLMSET.Python, "pyw", sizeof( LLMSET.Python ) );
	}
	SaveSettings( &LLMSET );
	SetSwitchFile( LLMSET.Enabled != 0 );
	UpdateBridge();
}

//-------------------------------------------------------------------------//

//Last non-empty line of llm_bridge.log
static void LastLogLine( char* Dest, int Len )
{
	Dest[0] = 0;
	FILE* F = fopen( kLogFile, "rb" );
	if (!F)
	{
		return;
	}
	char Buf[600];
	fseek( F, 0, SEEK_END );
	long Size = ftell( F );
	long Start = Size > (long) sizeof( Buf ) - 1 ? Size - (long) sizeof( Buf ) + 1 : 0;
	fseek( F, Start, SEEK_SET );
	size_t N = fread( Buf, 1, sizeof( Buf ) - 1, F );
	fclose( F );
	Buf[N] = 0;
	while (N > 0 && ( Buf[N - 1] == '\n' || Buf[N - 1] == '\r' || Buf[N - 1] == ' ' ))
	{
		Buf[--N] = 0;
	}
	char* Line = strrchr( Buf, '\n' );
	Line = Line ? Line + 1 : Buf;
	//The game fonts know only plain ASCII
	char* d = Dest;
	for (char* s = Line; *s && d - Dest < Len - 1; s++)
	{
		*d++ = ( *s >= 32 && *s < 127 ) ? *s : '?';
	}
	*d = 0;
}

void LlmBridge_StatusText( char* Dest, int Len )
{
	char Log[300];
	LastLogLine( Log, sizeof( Log ) );

	if (!LLMSET.Enabled)
	{
		_snprintf( Dest, Len - 1, "The adviser is switched off." );
	}
	else if (!LLMSET.AutoStart)
	{
		_snprintf( Dest, Len - 1, "Start the bridge yourself. %s", Log[0] ? Log : "No message from it yet." );
	}
	else if (BridgeScriptMissing)
	{
		_snprintf( Dest, Len - 1, "Missing: %s (unpack the whole patch into the game folder)", kScript );
	}
	else if (BridgeStartError == ERROR_FILE_NOT_FOUND || BridgeStartError == ERROR_PATH_NOT_FOUND)
	{
		_snprintf( Dest, Len - 1, "Python not found (\"%s\"). Install Python 3 or enter its path.", LLMSET.Python );
	}
	else if (BridgeStartError)
	{
		_snprintf( Dest, Len - 1, "Cannot start the bridge (Windows error %u).", (unsigned int) BridgeStartError );
	}
	else if (BridgeRunning())
	{
		_snprintf( Dest, Len - 1, "Running. %s", Log[0] ? Log : "Waiting for a game." );
	}
	else if (BridgeProcess)
	{
		DWORD Code = 0;
		GetExitCodeProcess( BridgeProcess, &Code );
		_snprintf( Dest, Len - 1, "Bridge ended (code %u). %s", (unsigned int) Code, Log );
	}
	else
	{
		_snprintf( Dest, Len - 1, "Bridge not started yet. Press Apply." );
	}
	Dest[Len - 1] = 0;
}
