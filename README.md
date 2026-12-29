# Cossacks: Back to War 1.42 – better computer players

*[Deutsche Fassung](README.de.md)*

A fork of [ereb-thanatos/cossacks-revamp-2017](https://github.com/ereb-thanatos/cossacks-revamp-2017)
that turns the computer players on random maps into serious opponents. It is a
patch for the original 1.42 release: **one file is replaced, `dmcr.exe`.**

**[Download the latest version](https://github.com/pmut/cossacks-revamp-2017/releases)**
· **[Installation](docs/en/INSTALLATION.md)** · **[Manual](docs/en/MANUAL.md)**
· **[AI adviser setup](#optional-a-language-model-as-adviser)**

## In short

| Original | This fork |
|---|---|
| Troops march to their death one group at a time. | A **general** plans the attacks: gather, choose a target, strike, retreat, learn. |
| Little happens on island maps, and ships get stuck. | Joint landings with an escort, and **ships no longer jam**. |
| The computer hoards resources. | It builds and trains in many places at once. |
| Towers stop almost everything. | It brings mortars and lays siege. |
| An overrun town is the end. | It flees and founds a new town. |
| Attacks have no rhythm, teams are fixed. | Large waves with pauses, alliances during the game. |

## All improvements

Unless noted otherwise, they apply to random maps.

### The general: planned attacks

- Gathers new troops of all kinds into **mixed armies** at a rally point
- Assesses the enemy: troops, towers, worthwhile targets, distance
- Attacks only with superior strength and prefers weakly guarded places
- **Retreats** when a battle is lost and remembers the place
- Never sends a second army to the same target while the first is on its way
- Marches in battle order: pikemen in front, shooters behind, guns in the rear, cavalry on the wings
- Chooses targets in battle by unit type, for example cavalry against guns
- Trains what is missing and what works against your army
- Calls in the nearest armies when its own land is attacked
- Cavalry raids during the whole game

### Forward bases and sieges

- Sets up a **base outside your town** with towers, a stable, an artillery depot and barracks
- Trains soldiers right there and upgrades its towers at once
- Builds several things in parallel; peasants no longer stand around at building sites
- Produces **mortars, howitzers and cannons** to match the size of the army
- Armies with guns keep out of reach and shell towers before they storm

### Sea and islands

- **Ships no longer get stuck:** the computer's ships slip past their own and allied ships
- Builds ports, ferries and warships on its own when no enemy can be reached on foot
- Up to 14 ferries load and land together, with peasants on board, and bring reinforcements within the same wave
- Squadrons that get nowhere receive new orders
- Warships sail ahead, in fleets instead of one by one
- Ferries look for another beach when one is blocked
- Defends its coast with towers and ships, and researches frigates and ships of the line

### Economy

- Every peasant has work, and new storehouses appear where there still is wood and stone
- Up to eight building sites at once, plus houses
- Every idle barracks, stable and town hall gets an order, also in a newly founded town
- Trades surpluses on the market, even at bad rates if gold is missing, and helps allies with resources
- Protects ports, mines and the town hall with towers, and upgrades them

### Course of the game

- **Waves with pauses:** 15 minutes of rest for human players after a large attack, adjustable; computer players go on fighting each other
- **Adjustable strength:** a slider in the game (key `Y`), plus an adjustment to you: weaker if you are far behind, stronger if you are far ahead
- **Flight and a new town** when the old one cannot be held, by ferry if need be
- **Alliances** with computer players during the game, for gold or other resources (key `L`), only if the balance is kept; an overview shows who is allied with whom, and a **call for help** makes your allies send soldiers
- Weak computer players unite against one who is much stronger

### Bug fixes and interface

- Danger check, raids and army strength work again; towers and raids are aimed at the real enemies (also in missions)
- Crash on large maps fixed: with more than 65,536 trees and stones the game mixed up its list when a building was placed
- Dead armies no longer block new ones, so crowds of idle troops outside barracks are gone
- Resource bar with digit grouping (1.234.567), readable up to 100 million and more
- `ai_general.log` shows what the computer players decide, and why

## Optional: a language model as adviser

The game can ask a language model for advice: **locally and free of charge with Ollama**, or
online (Claude, Gemini, Grok or any OpenAI-compatible server). It is built in, no other
program and no Python is needed.

**Setup in three steps**

1. Install [Ollama](https://ollama.com) and load a model:

   ```
   ollama pull qwen3:14b
   ```

2. In the game open **Options → AI Adviser (LLM)…**, choose the provider **Ollama (local)** and
   click **Test connection**.
3. Set `Adviser` to **On**, then **Apply**, and start a random map.

A line below the resource bar shows that it is working. For Ollama on another computer, online
providers and all messages see the **[full guide](docs/en/LLM-ADVISER.md)**.

**What it does (since 1.42-ai21):** Every few minutes the model makes a **campaign plan** for each computer
player: which place to attack next, who creates a diversion, what to train more of, and whom to offer an alliance.
It knows the situation and how the last attacks ended. The general refuses hopeless plans.

**Whether it helps is an open question.** Earlier the model could only set four dials, which made little difference
in our games. You can find out yourself whether the plans do better: with **Compare** only every second computer
player gets plans, and `ai_general.log` compares them. The computer owes its strength to the general, which works
**without any model**.

## Documentation

- **[Manual](docs/en/MANUAL.md)**: why this fork exists, what it changes, what that means for solo players
- [Installation](docs/en/INSTALLATION.md): install, go back to the original, build it yourself
- [The general](docs/en/GENERAL.md): the rules the computer players follow, in detail
- [Technical changes](docs/en/TECHNICAL-CHANGES.md): bug fixes and structure
- **[Connecting a language model](docs/en/LLM-ADVISER.md)**: Ollama or an online provider, step by step
- [README of the original project](docs/ORIGINAL-README.md) (English, Russian)

## Status

Work in progress. Versions are built automatically and tried out in real games,
mostly on island maps against two "very hard" opponents. The newest features have
often seen little testing, so all versions are marked as pre-releases.

Missions and campaigns keep their old behaviour, apart from bug fixes.
