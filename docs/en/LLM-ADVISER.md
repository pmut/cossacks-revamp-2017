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

Do not expect too much. In the last two test games with `qwen3:14b` the model wanted the highest
military setting in 98 % of its orders and never changed the size of the armies; in most answers all
computer players got the same orders. The general, which works without a model, decides about
targets, retreats and landings anyway. There has been no direct comparison with and without the
adviser. Larger models may do better; this has not been tested.

## Part 1: Setup

### The settings page

In the main menu open **Options** and click **AI Adviser (LLM)…** in the line above "Save
Replay".

| Field | Meaning |
|---|---|
| Adviser | `Off` or `On`. |
| Provider | Ollama (local), Anthropic Claude, Google Gemini, xAI Grok or your own server. The choice fills in suggestions for URL and model. |
| Server URL | Address of the interface without `/chat/completions`. |
| Model | Model name as the provider spells it. |
| API Key | Bearer token of the provider, shown as `*`. **Ctrl+V pastes it from the clipboard.** Leave empty for a local Ollama. |
| Ask Every | Time between two questions (20 to 120 seconds). |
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
   21:40:12 nation 2: military 3, stance 0, target 1, armysize 2 -- rich, weakest enemy is 1
   21:40:12 Model answered in 6.4 s with orders for 3 computer player(s), 1830 tokens.
   ```

### Display in the game

While the adviser is on, a line like this appears below the resource bar on random maps:

```
LLM: 12 answers | 31 changes | 18.4k tokens
```

| Part | Meaning |
|---|---|
| answers | Usable answers of the model in this game |
| changes | Settings the model has actually changed |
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

Set `Adviser` to `Off`, then **Apply**. The last values stay in effect until the end of the
game.

## Part 2: What the adviser does

### Who does what

| Part | Task |
|---|---|
| Nation script (`AI\*.dll`) | Builds town and army from a fixed list. Unchanged. |
| Engine (`dmcr.exe`) | Leads units and armies, builds in parallel, trades. |
| AI director | Four settings per computer player that influence script and engine. |
| AI adviser (in `dmcr.exe`) | Asks the model in the background, checks the answer, passes the values on. |
| Language model | Chooses the four values. Nothing else. |

The model controls **no units**, builds nothing and sees no picture. It gets numbers and
returns numbers.

### How it runs

1. Every 3 seconds the game loop hands a summary of the situation to a background thread.
2. At the chosen interval the thread sends **one** question for all computer players
   together, using WinHTTP, the HTTP library of Windows.
3. It checks the answer and keeps the decisions ready.
4. The game loop turns every changed value into a game command. This passes through the same
   buffer as a player's mouse clicks, so it is recorded and sent to everybody in a network
   game.

The game never waits for the model.

### What the model learns about the game

For each nation with units on the map: number, human or computer, team, stocks of the six
resources, numbers of peasants, infantry, cavalry, artillery, ships and buildings, enemies and
enemy ships near the town, buildings lost recently, and the current settings. In addition the
remaining peace time and the game tick.

The model therefore sees the numbers of its opponents. So does the built-in AI: there is no
fog of war for computer players. Only these numbers are sent, no names, no chat messages and
no data from your computer.

### The four settings

- **`military` (0–4):** how strongly army units, barracks, stables and research are pushed.
  1 = as scripted. 0 = automatic: the smallest of the six stocks decides (from 15,000 → 2,
  from 40,000 → 3, from 100,000 → 4). Mercenaries are left out, because their pay can empty
  the treasury and cause a mutiny.
- **`stance` (0–2):** 0 = as scripted, 1 = defend, 2 = attack. While the town is under attack
  it is always defended, whatever is set. "Defend" only keeps the army at home while at least
  8 enemy soldiers are near the town.
- **`target` (0–7):** 0 = nearest enemy, otherwise prefer the nation with the number value − 1.
  Allies and defeated nations are ignored.
- **`armysize` (1–4):** multiplies the minimum size of an army before it marches.

They only apply on random maps. For computer players on "Easy" only what the model sets
explicitly has an effect. The [general](GENERAL.md) treats them as wishes: he does not start a
hopeless attack because the model wants one.

### What the model is told

The game sends fixed instructions (`LlmCore_SystemPrompt()` in
`src/Main executable/LlmCore.cpp`) and the situation as JSON. The instructions explain the
settings and give rules of thumb. They ask all computer players to act as **one side against
the humans** and to attack the same human at the same time. This does not change the alliances
in the game: if the computer players are not allied, their troops still fight each other when
they meet.

Expected answer:

```json
{"orders": [
  {"nation": 2, "military": 3, "stance": 0, "target": 0, "armysize": 2,
   "reason": "rich, enemy 0 is the weakest"}
]}
```

### Safeguards

- Thinking sections (`<think>…</think>`) and code fences are removed, only the JSON counts.
- Every value is limited to its range; unreadable ones become the default.
- Orders for human players, unknown nations or duplicates are dropped. An ally as a target is
  refused.
- If the server rejects the request for pure JSON, the game asks again without it.
- If there is no usable answer, the last values stay in effect.
- Answers that belong to an earlier game are dropped.
- The adviser is off while a recording is played.

### Multiplayer and saved games

- In multiplayer only **one** player should switch the adviser on, preferably the host. The
  settings apply to everybody. This is untested.
- The settings are not stored in saved games. After loading they are 0 until the model sets
  them again.
