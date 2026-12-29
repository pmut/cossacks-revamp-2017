//Unit test of the platform independent LLM adviser code (LlmCore.cpp).
//Needs no game, no Windows and no network.
//
//  g++ -std=c++11 -Wall -I "src/Main executable" tools/llm_core_test.cpp "src/Main executable/LlmCore.cpp" -o llm_core_test && ./llm_core_test
//  cl /nologo /EHsc /I "src\Main executable" tools\llm_core_test.cpp "src\Main executable\LlmCore.cpp" && llm_core_test.exe

#include "LlmCore.h"

#include <stdio.h>
#include <string.h>
#include <string>

static int Failed = 0;

static void Check( const char* Name, bool Ok )
{
	printf( "%s  %s\n", Ok ? "ok  " : "FAIL", Name );
	if (!Ok)
	{
		Failed++;
	}
}

static LlmNation MakeNation( int Id, bool Computer, int Mask, int Gold, int Near )
{
	LlmNation N;
	memset( &N, 0, sizeof( N ) );
	N.Nation = Id;
	N.Computer = Computer;
	N.TeamMask = Mask;
	N.Difficulty = 2;
	int Res[6] = { 50000, Gold, 60000, 90000, 45000, 41000 };
	int Units[5] = { 60, 80, 10, 2, 0 };
	memcpy( N.Res, Res, sizeof( Res ) );
	memcpy( N.Units, Units, sizeof( Units ) );
	N.Buildings = 20;
	N.Towers = 1;
	N.ArmyProducers = 2;
	N.Market = true;
	N.EnemyNearTown = Near;
	N.Advised = Computer ? 1 : 0;
	N.Power = 4000;
	return N;
}

int main()
{
	LlmState S;
	memset( &S, 0, sizeof( S ) );
	S.Tick = 9000;
	S.N = 3;
	S.Nations[0] = MakeNation( 0, false, 1, 3000, 0 );    //human, alone
	S.Nations[1] = MakeNation( 2, true, 12, 45000, 120 ); //computer, allied with 3
	S.Nations[2] = MakeNation( 3, true, 12, 800, 0 );     //computer, allied with 2
	S.Nations[2].Difficulty = 0;                          //on easy: advised as well
	S.Nations[1].EnemyShipsNearTown = 3;
	S.Nations[1].BuildingsLost = 2;
	S.Nations[1].UnderAttack = true;

	S.MapSize = 240;
	S.Phase = 2;
	S.PauseMinutes = 13;
	{//places nation 2 can attack, and what it has tried
		LlmNation& N2 = S.Nations[1];
		N2.NOptions = 2;
		LlmOption A = { 220, 115, 0, 0, 480, 2300, 6, 60, 1, 1200 };
		LlmOption B = { 197, 94, 0, 1, 90, 300, 0, 45, 1, 0 };
		N2.Options[0] = A;
		N2.Options[1] = B;
		N2.NOps = 1;
		LlmOp O = { 9, 219, 116, 0, 3968, 1379, 2 };
		N2.Ops[0] = O;
		N2.AllyMask = 1 << 0;
		S.Nations[2].NOptions = 1;
		S.Nations[2].Options[0] = B;
	}

	//--- question ---
	int NAdvise = 0;
	std::string Q = LlmCore_BuildQuestion( S, &NAdvise );
	printf( "%s\n", Q.c_str() );
	Check( "two computer players to advise", NAdvise == 2 );
	Check( "advise list in the question", Q.find( "\"make_plans_for\":[2,3]" ) != std::string::npos );
	Check( "resources in the question", Q.find( "\"gold\":45000" ) != std::string::npos );
	Check( "threat in the question", Q.find( "\"town_under_attack\":true" ) != std::string::npos );
	Check( "options in the question", Q.find( "{\"id\":1,\"odds\":\"poor\",\"enemy\":0,\"what\":\"town\",\"where\":\"east\",\"worth\":480,\"defence\":2300,\"towers\":6,\"distance\":60,\"way\":\"sea\",\"beaten_there_by\":1200}" ) != std::string::npos );
	Check( "earlier attacks in the question", Q.find( "\"last_operations\":[{\"minutes_ago\":9,\"enemy\":0,\"where\":\"east\",\"option\":1,\"sent\":3968,\"left\":1379,\"result\":\"beaten\"}]" ) != std::string::npos );
	Check( "pause and allies in the question", Q.find( "\"phase\":\"pause\",\"next_wave_in_minutes\":13" ) != std::string::npos
		&& Q.find( "\"possible_allies\":[0]" ) != std::string::npos && Q.find( "\"allies\":[3]" ) != std::string::npos );
	Check( "not too long for a small context", ( Q.size() + strlen( LlmCore_SystemPrompt() ) ) / 3 < 3500 );

	{//what cannot succeed is not offered, and nobody plans without an army
		LlmState S3 = S;
		S3.Nations[1].Power = 1000;
		std::string Q3 = LlmCore_BuildQuestion( S3, &NAdvise );
		Check( "hopeless places are left out", Q3.find( "\"options\":[{\"id\":2,\"odds\":\"good\"" ) != std::string::npos && NAdvise == 2 );
		LlmDecision D3[8];
		std::string E3;
		Check( "hopeless places are refused", LlmCore_ParseOrders( "{\"plans\":[{\"nation\":2,\"target\":1}]}", S3, D3, 8, 0, &E3 ) == 1
			&& !D3[0].Value[LLM_PLACE] );
		S3.Nations[1].Power = 104;
		LlmCore_BuildQuestion( S3, &NAdvise );
		Check( "no plan without an army", NAdvise == 1 );
	}

	//--- request body ---
	std::string R = LlmCore_BuildRequest( "qwen3:14b", "line 1\n\"quoted\"", Q, true, 1000, 0.2 );
	Check( "request escapes text", R.find( "\"content\":\"line 1\\n\\\"quoted\\\"\"" ) != std::string::npos );
	Check( "request asks for JSON", R.find( "\"response_format\":{\"type\":\"json_object\"}" ) != std::string::npos );
	Check( "request has model and limits", R.find( "\"model\":\"qwen3:14b\"" ) != std::string::npos
		&& R.find( "\"temperature\":0.20,\"max_tokens\":1000" ) != std::string::npos );

	//--- answer of the server, as a small local model often writes it:
	//reasoning in front, a code fence, several mistakes in the orders ---
	const char* Body =
		"{\"id\":\"x\",\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":"
		"\"<think>Nation 2 is rich, nation 0 is the human.</think>\\n```json\\n"
		"{\\\"plans\\\": [\\n"
		"  {\\\"nation\\\": 2, \\\"target\\\": 2, \\\"role\\\": \\\"diversion\\\", \\\"focus\\\": \\\"siege\\\", \\\"ally\\\": 0, \\\"reason\\\": \\\"mine is weak \\u00fcber\\\"},\\n"
		"  {\\\"nation\\\": 3, \\\"target\\\": 7, \\\"role\\\": \\\"main\\\", \\\"focus\\\": \\\"tanks\\\", \\\"ally\\\": 4, \\\"reason\\\": \\\"no such option\\\"},\\n"
		"  {\\\"nation\\\": 0, \\\"target\\\": 1, \\\"role\\\": \\\"main\\\", \\\"focus\\\": \\\"siege\\\", \\\"ally\\\": null, \\\"reason\\\": \\\"human player\\\"},\\n"
		"  {\\\"nation\\\": 2, \\\"target\\\": 1, \\\"role\\\": \\\"main\\\", \\\"focus\\\": \\\"fleet\\\", \\\"ally\\\": null, \\\"reason\\\": \\\"duplicate\\\"}\\n"
		"]}\\n```\"},\"finish_reason\":\"stop\"}]}";
	std::string Content, Error, Log;
	bool Got = LlmCore_ExtractContent( Body, &Content, &Error );
	Check( "message text is found", Got && Content.find( "<think>" ) == 0 );

	LlmDecision D[8];
	int N = LlmCore_ParseOrders( Content, S, D, 8, &Log, &Error );
	printf( "%s", Log.c_str() );
	Check( "two decisions (human and duplicate dropped)", N == 2 );
	Check( "nation 2: place, role, focus, ally", N >= 1 && D[0].Nation == 2 && D[0].Value[LLM_PLACE] == 1 + 197 + 94 * 1024
		&& D[0].Value[LLM_TARGET] == 1 && D[0].Value[LLM_ROLE] == 1 && D[0].Value[LLM_FOCUS] == 3 && D[0].Value[LLM_ALLY] == 1 );
	Check( "nation 2: the old dials stay automatic", N >= 1 && !D[0].Value[0] && !D[0].Value[1] && !D[0].Value[3] );
	//nation 3: only places, words and allies that were offered
	Check( "nation 3: what does not exist is refused", N >= 2 && D[1].Nation == 3 && !D[1].Value[LLM_PLACE]
		&& !D[1].Value[LLM_TARGET] && !D[1].Value[LLM_FOCUS] && !D[1].Value[LLM_ALLY] );
	Check( "log is plain ASCII", Log.find( "weak ?ber" ) != std::string::npos );
	{//in a comparison one of them gets no plan
		LlmState S2 = S;
		S2.Nations[2].Advised = 0;
		std::string Q2 = LlmCore_BuildQuestion( S2, &NAdvise );
		Check( "comparison: only one asked about", NAdvise == 1 && Q2.find( "\"make_plans_for\":[2]" ) != std::string::npos );
		Check( "comparison: only one planned for", LlmCore_ParseOrders( Content, S2, D, 8, 0, &Error ) == 1 && D[0].Nation == 2 );
	}

	//--- token usage ---
	int Tokens = 0;
	LlmCore_ExtractContent( "{\"choices\":[{\"message\":{\"content\":\"x\"}}],\"usage\":{\"prompt_tokens\":1200,\"completion_tokens\":80,\"total_tokens\":1280}}",
		&Content, &Error, &Tokens );
	Check( "tokens from total_tokens", Tokens == 1280 );
	LlmCore_ExtractContent( "{\"choices\":[{\"message\":{\"content\":\"x\"}}],\"usage\":{\"prompt_tokens\":1200,\"completion_tokens\":80}}",
		&Content, &Error, &Tokens );
	Check( "tokens from prompt + completion", Tokens == 1280 );
	LlmCore_ExtractContent( Body, &Content, &Error, &Tokens );
	Check( "no usage: tokens unknown", Tokens == -1 );

	//--- thinking models ---
	Check( "JSON in the reasoning field is used",
		LlmCore_ExtractContent( "{\"choices\":[{\"message\":{\"content\":\"\",\"reasoning\":\"I think... {\\\"orders\\\": []}\"},\"finish_reason\":\"stop\"}]}",
			&Content, &Error, &Tokens ) && Content.find( "orders" ) != std::string::npos );
	Check( "out of tokens while thinking is reported",
		!LlmCore_ExtractContent( "{\"choices\":[{\"message\":{\"content\":\"\",\"reasoning\":\"hmm, let me think\"},\"finish_reason\":\"length\"}],\"usage\":{\"total_tokens\":1978}}",
			&Content, &Error, &Tokens ) && Error.find( "thinking" ) != std::string::npos && Tokens == 1978 );
	Check( "empty answer is reported",
		!LlmCore_ExtractContent( "{\"choices\":[{\"message\":{\"content\":\"\"},\"finish_reason\":\"stop\"}]}",
			&Content, &Error, &Tokens ) && Error == "no JSON object in the model's answer" );

	//--- Ollama's own API ---
	std::string OR = LlmCore_BuildOllamaRequest( "qwen3:14b", "sys", "user", true, 4000, 0.2 );
	Check( "ollama request: thinking off, JSON format, limits", OR.find( "\"think\":false" ) != std::string::npos
		&& OR.find( "\"format\":\"json\"" ) != std::string::npos && OR.find( "\"num_predict\":4000" ) != std::string::npos );
	Check( "openai request with think off", LlmCore_BuildRequest( "m", "s", "u", false, 10, 0.2, true ).find( "\"think\":false" ) != std::string::npos );
	Check( "ollama answer is read", LlmCore_ExtractOllamaContent(
		"{\"model\":\"qwen3:14b\",\"message\":{\"role\":\"assistant\",\"content\":\"{\\\"orders\\\": []}\"},\"done\":true,\"done_reason\":\"stop\",\"prompt_eval_count\":1000,\"eval_count\":120}",
		&Content, &Error, &Tokens ) && Content == "{\"orders\": []}" && Tokens == 1120 );
	Check( "ollama: out of tokens reported", !LlmCore_ExtractOllamaContent(
		"{\"message\":{\"content\":\"\",\"thinking\":\"hmm\"},\"done_reason\":\"length\",\"prompt_eval_count\":1000,\"eval_count\":4000}",
		&Content, &Error, &Tokens ) && Error.find( "thinking" ) != std::string::npos && Tokens == 5000 );
	Check( "prompt: learn from beaten attacks", std::string( LlmCore_SystemPrompt() ).find( "do not simply repeat it" ) != std::string::npos );

	//--- broken answers ---
	Check( "no JSON in the text", LlmCore_ParseOrders( "I think they should attack.", S, D, 8, 0, &Error ) == -1 );
	Check( "no plans list", LlmCore_ParseOrders( "{\"answer\": 1}", S, D, 8, 0, &Error ) == -1 );
	Check( "truncated JSON", LlmCore_ParseOrders( "{\"plans\": [{\"nation\": 2, }", S, D, 8, 0, &Error ) == -1 );
	Check( "body is not JSON", !LlmCore_ExtractContent( "<html>Bad gateway</html>", &Content, &Error ) );

	//--- error texts of failed requests ---
	Check( "OpenAI style error", LlmCore_ErrorText( "{\"error\":{\"message\":\"model 'x' not found\",\"type\":\"api_error\"}}" ) == "model 'x' not found" );
	Check( "Ollama style error", LlmCore_ErrorText( "{\"error\":\"model \\\"qwen9\\\" not found\"}" ) == "model \"qwen9\" not found" );
	Check( "Gemini style error", LlmCore_ErrorText( "[{\"error\":{\"code\":400,\"message\":\"API key not valid.\"}}]" ) == "API key not valid." );
	Check( "plain text error", LlmCore_ErrorText( "Unauthorized\n" ) == "Unauthorized " );

	printf( "%s\n", Failed ? "SOME TESTS FAILED" : "all tests passed" );
	return Failed ? 1 : 0;
}
