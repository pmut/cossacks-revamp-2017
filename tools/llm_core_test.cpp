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

	//--- question ---
	int NAdvise = 0;
	std::string Q = LlmCore_BuildQuestion( S, &NAdvise );
	printf( "%s\n", Q.c_str() );
	Check( "two computer players to advise", NAdvise == 2 );
	Check( "advise list in the question", Q.find( "\"computer_players_to_advise\":[2,3]" ) != std::string::npos );
	Check( "resources in the question", Q.find( "\"gold\":45000" ) != std::string::npos );
	Check( "threat in the question", Q.find( "\"enemy_ships_near_town\":3,\"buildings_lost_recently\":2,\"under_attack\":true" ) != std::string::npos );
	Check( "prompt: ships are no reason to stay at home", std::string( LlmCore_SystemPrompt() ).find( "NO reason for stance 1" ) != std::string::npos );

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
		"{\\\"orders\\\": [\\n"
		"  {\\\"nation\\\": 2, \\\"military\\\": 9, \\\"stance\\\": 1, \\\"target\\\": 0, \\\"armysize\\\": 3, \\\"reason\\\": \\\"rich, enemy near town \\u00fcber\\\"},\\n"
		"  {\\\"nation\\\": 3, \\\"military\\\": 2, \\\"stance\\\": 0, \\\"target\\\": 2, \\\"armysize\\\": \\\"x\\\", \\\"reason\\\": \\\"target is an ally\\\"},\\n"
		"  {\\\"nation\\\": 0, \\\"military\\\": 4, \\\"stance\\\": 2, \\\"target\\\": 2, \\\"armysize\\\": 4, \\\"reason\\\": \\\"human player\\\"},\\n"
		"  {\\\"nation\\\": 2, \\\"military\\\": 1, \\\"stance\\\": 0, \\\"target\\\": null, \\\"armysize\\\": 1, \\\"reason\\\": \\\"duplicate\\\"}\\n"
		"]}\\n```\"},\"finish_reason\":\"stop\"}]}";
	std::string Content, Error, Log;
	bool Got = LlmCore_ExtractContent( Body, &Content, &Error );
	Check( "message text is found", Got && Content.find( "<think>" ) == 0 );

	LlmDecision D[8];
	int N = LlmCore_ParseOrders( Content, S, D, 8, &Log, &Error );
	printf( "%s", Log.c_str() );
	Check( "two decisions (human and duplicate dropped)", N == 2 );
	//nation 2: military 9 cut to 4, stance 1, target nation 0 -> 1, armysize 3
	Check( "nation 2 values", N >= 1 && D[0].Nation == 2 && D[0].Value[0] == 4 && D[0].Value[1] == 1
		&& D[0].Value[2] == 1 && D[0].Value[3] == 3 );
	//nation 3: the ally is refused as a target, the broken armysize falls back to 1
	Check( "nation 3 values", N >= 2 && D[1].Nation == 3 && D[1].Value[0] == 2 && D[1].Value[1] == 0
		&& D[1].Value[2] == 0 && D[1].Value[3] == 1 );
	Check( "log is plain ASCII", Log.find( "near town ?ber" ) != std::string::npos );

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
	Check( "prompt asks computers to team up against humans", std::string( LlmCore_SystemPrompt() ).find( "against the human players" ) != std::string::npos );

	//--- broken answers ---
	Check( "no JSON in the text", LlmCore_ParseOrders( "I think they should attack.", S, D, 8, 0, &Error ) == -1 );
	Check( "no orders list", LlmCore_ParseOrders( "{\"answer\": 1}", S, D, 8, 0, &Error ) == -1 );
	Check( "truncated JSON", LlmCore_ParseOrders( "{\"orders\": [{\"nation\": 2, }", S, D, 8, 0, &Error ) == -1 );
	Check( "body is not JSON", !LlmCore_ExtractContent( "<html>Bad gateway</html>", &Content, &Error ) );

	//--- error texts of failed requests ---
	Check( "OpenAI style error", LlmCore_ErrorText( "{\"error\":{\"message\":\"model 'x' not found\",\"type\":\"api_error\"}}" ) == "model 'x' not found" );
	Check( "Ollama style error", LlmCore_ErrorText( "{\"error\":\"model \\\"qwen9\\\" not found\"}" ) == "model \"qwen9\" not found" );
	Check( "Gemini style error", LlmCore_ErrorText( "[{\"error\":{\"code\":400,\"message\":\"API key not valid.\"}}]" ) == "API key not valid." );
	Check( "plain text error", LlmCore_ErrorText( "Unauthorized\n" ) == "Unauthorized " );

	printf( "%s\n", Failed ? "SOME TESTS FAILED" : "all tests passed" );
	return Failed ? 1 : 0;
}
