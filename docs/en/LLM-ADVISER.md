# LLM adviser: setup and how it works

*[Deutsche Fassung](../LLM-ANBINDUNG.md)*

A language model can advise the computer players. It runs locally (Ollama) or at a
provider (Claude, Gemini, Grok) and is reached through an OpenAI-compatible interface
with a bearer token. This is **optional**: the computer players have all their abilities
without it.

The adviser is **built into the patched `dmcr.exe`**. No other program and no Python is
needed. Installing the patch: [INSTALLATION.md](INSTALLATION.md).

> **Status:** Questions and answers are checked with test cases (`tools/llm_core_test.cpp`,
> runs with every build). In real games it has been used with `qwen3:14b` and
> `qwen2.5:7b-instruct` on Ollama, not yet with the online providers.

## What to expect

Up to 1.42-ai20, not much: the model could only set four dials, and `qwen3:14b` nearly always chose the
same values. **Since 1.42-ai21 it makes campaign plans** (part 2). Whether it plans better than the general
alone is an open question. That is what the comparison is for.

## Comparing: with and without the adviser

1. Start a **new** random map with two computer players of the same level, preferably not in one team.
2. As `Adviser` choose **Compare: only the 1st, 3rd ...**. Only the first computer player gets plans.
3. After the game look at the lines with `compare:` in `ai_general.log`: score, strength, soldiers lost,
   places taken and attacks beaten, each marked "with adviser" or "without adviser".
4. Repeat with **Compare: only the 2nd, 4th ...**, so that the better starting place does not decide.

A single game proves little; it takes several to show a direction.

## Part 1: Setup

### The settings page

In the main menu open **Options** and click **AI Adviser (LLM)…** in the line above "Save
Replay".

| Field | Meaning |
|---|---|
| Adviser | `Off`, `On` or one of the two comparisons (see above). |
| Provider | Ollama (local), Anthropic Claude, Google Gemini, xAI Grok or your own server. The choice fills in suggestions for URL and model. |
| Server URL | Address of the interface without `/chat/completions`. |
| Model | Model name as the provider spells it. |
| API Key | Bearer token of the provider, shown as `*`. **Ctrl+V pastes it from the clipboard.** Leave empty for a local Ollama. |
| New Plan | Time between two plans (2 to 15 minutes, default 5). There is always a new one when a pause between two waves begins. During peace time at most every 10 minutes, and once more shortly before it ends. |
| Connection | **Test connection** asks the model a short test question with the values on the page, even if they are not applied yet. |

**Apply** saves and uses the changes, **Cancel** discards them. A status line below the
fields shows the latest message, such as `Test OK: qwen3:14b answered in 2.3 s.`

The settings are stored in `llm_adviser.cfg` in the game folder, **including the API key in
plain text**. Do not pass this file on.

### A) A local model with Ollama

```
ollama pull qwen3:14b
```

Choose the provider **Ollama (local)**. The URL `http://localhost:11434/v1` and the model
`qwen3:14b` are filled in, the API key stays empty.

- **Ollama on another computer:** server URL `http://<address>:11434/v1`. Ollama has to
  accept connections from the network (environment variable `OLLAMA_HOST=0.0.0.0`), and
  the firewall has to let port 11434 through.
- **A proxy with a token in front of Ollama:** provider **Custom server**, the proxy's
  address as server URL, the token as API key.
- **Thinking switched off:** With the provider **Ollama (local)** the game first uses
  Ollama's own interface (`/api/chat`) with `think: false` and forced JSON, so that thinking
  models answer in seconds instead of minutes. If a proxy does not know `/api/chat`, the
  game falls back to `/chat/completions`. The log says which way is used. With **Custom
  server** only the second way is tried.
- For models whose name starts with `qwen3` the game also adds `/no_think` to the question.
  Up to 4000 tokens and 3 minutes are allowed for an answer.

### B) An online provider with a bearer token

| Provider | Server URL (filled in) | Model (suggestion) |
|---|---|---|
| Anthropic Claude | `https://api.anthropic.com/v1` | `claude-haiku-5-5` |
| Google Gemini | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.5-flash` |
| xAI Grok | `https://api.x.ai/v1` | `grok-3-mini` |

The model names are only a starting point, as providers rename their models regularly. If the
test reports `HTTP 404`, look up the current name. A small, fast model is enough.

Create the API key at the provider, copy it and paste it into the field **API Key** with
**Ctrl+V**. The game sends it as `Authorization: Bearer <key>` and never writes it to the log.

Cost: one question per interval for all computer players together, with a few hundred to a few
thousand tokens each, depending on the number of nations.

### Checking that it works

1. Click **Test connection**. The status line has to say `Test OK`.
2. Set `Adviser` to `On`, then **Apply**.
3. Start a random map with computer players, or load such a game. Their level does not matter.
4. `llm_adviser.log` in the game folder shows every decision with its reason:

   ```
   21:40:12 nation 2: main attack against the mine of nation 0 in the east (197,94; defence 300, own army 4000), focus siege -- mine is weakly defended
   21:40:12 Model answered in 6.4 s with plans for 2 computer player(s), 1830 tokens.
   ```

### Display in the game

While the adviser is on, a line like this appears below the resource bar on random maps:

```
LLM: 12 answers | 31 changes | 18.4k tokens
```

| Part | Meaning |
|---|---|
| answers | Usable answers of the model in this game |
| changes | How often something in the plans has changed |
| tokens | Usage reported by the server (question + answer) in this game, `n/a` if it reports none |
| `asking...` | A question is under way |
| `error` | The last question failed; the reason is in `llm_adviser.log` |

The counters start at zero with every new or loaded game.

### Messages and what they mean

| Message | Cause |
|---|---|
| `The adviser is switched off.` | `Adviser` is `Off`. |
| `Waiting for a game …` | No game is running. Normal in the menu. |
| `A mission is running …` | Missions and campaigns are excluded. |
| `Game paused.` | No questions are asked while the game is paused. |
| `No computer players to advise …` | There are no computer players in this game. |
| `cannot connect …` | The server is not running, wrong address or port, firewall. |
| `server name not found …` | Typing error in the server URL. |
| `no answer in time …` | The model is too slow (limit 3 minutes) or the server hangs. |
| `the model used up all tokens while thinking …` | A thinking model spent its 4000 tokens before answering. Choose an instruct model without a thinking phase. |
| `secure connection failed …` | https problem, for example a proxy with its own certificate. |
| `server answered HTTP 401` / `403` | The API key is missing or invalid. |
| `server answered HTTP 404` | Server URL or model name is wrong. |
| `server answered HTTP 429` | Too many requests, or no credit left at the provider. |
| `unusable answer from the model …` | No readable JSON. Choose another model; the answer is in the log. |

### Switching it off

Set `Adviser` to `Off`, then **Apply**. An existing plan expires after about 25 minutes.

## Part 2: What the adviser does

### The campaign plan

Every few minutes, and when a pause between two waves begins, the model decides for each computer player:

| Part of the plan | Choice | Effect in the game |
|---|---|---|
| Target | one of up to 6 places the general considers reachable | The general clearly prefers this place, also when choosing a beach. |
| Role | main attack or diversion | A diversion attacks earlier with fewer troops and breaks off sooner. The main attack waits up to two minutes for it. Allies only. |
| Focus | balanced, infantry, cavalry, siege, fleet | More of this is trained or built. |
| Alliance | a possible partner | Computer players ally at once; a human gets an offer at half price for 5 minutes. |

The model controls **no units**.

### What it is told

- For every nation: allies, strength of the army, infantry, cavalry, guns, fleet, peasants, towers,
  barracks, gold, iron, food
- For every advised computer player: its possible targets with kind, compass direction, worth, defence,
  towers, distance and way (land or sea), ferries and forward base
- **Its last four operations and how they ended**, so that it can learn from failures
- Whether attacks are possible or a pause is running, and for how long

The model therefore sees the numbers of its opponents, as the built-in AI does. Only these numbers are sent,
no names, no chat messages and no data from your computer.

### Safeguards

- It can only choose places the game offers. Everything else is dropped.
- **Since 1.42-ai22 the game works out the odds** (`odds`: good, fair, poor). Hopeless targets are no longer
  offered. The reason: `qwen3:14b` called 1130 defenders weak compared to an army of 104.
- A computer player with hardly any army (strength below 300) gets no advice. That saves tokens.
- In a comparison `llm_adviser.log` contains a warning if the computer players are not equally strong.
- **The general refuses hopeless plans:** he attacks a planned place only with enough superiority, too.
- After two defeats at the same place the plan no longer counts, otherwise after about 25 minutes.
- Alliances follow the same balance rule as in the alliance window.
- If the model does not answer or answers nonsense, the general chooses himself. The game never waits.
- If the server rejects the request for pure JSON, the game asks again without it.
- Answers from an earlier game, or while a recording is played, do not count.

### How it runs

1. Every 3 seconds the game loop hands the situation to a background thread.
2. The thread asks **one** question for all computer players together (WinHTTP).
3. It checks the answer and keeps the plans ready.
4. The game loop turns them into game commands. These pass through the same buffer as mouse clicks, so
   they are recorded and sent to everybody in a network game.

The instructions are in `LlmCore_SystemPrompt()` (`src/Main executable/LlmCore.cpp`), the easiest place to
change the behaviour. An answer looks like this:

```json
{"plans": [
  {"nation": 2, "target": 1, "role": "main", "focus": "siege", "ally": null,
   "reason": "town has 6 towers, our army of 8000 is twice its defence"}
]}
```

### Recording the plans

`llm_plans.jsonl` in the game folder contains the whole situation and the plan of the model, one per line; how
earlier operations ended is part of the next situation. A model could be trained on this game with it later. The
file stays on your computer and can be deleted at any time.

### Multiplayer and saved games

- In multiplayer only **one** player should switch the adviser on, preferably the host. The
  plans apply to everybody. This is untested.
- Plans are not stored in saved games. After loading the model makes new ones.
