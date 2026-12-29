# Technical changes

*[Deutsche Fassung](../KI-VERBESSERUNGEN.md)*

For players there is the [manual](MANUAL.md). This page is about causes and structure.

Compared with *Cossacks: Back to War 1.42* (cossacks-revamp-2017) this fork mainly
changes the behaviour of the computer players. New in the interface are the alliance
window, the slider for the strength, the page for the LLM adviser and digit grouping in the resource bar. Graphics
and networking are unchanged.

> **Status:** GitHub Actions builds the game on every push. It has been tried out in some
> real games, mostly on island maps with `qwen3:14b` on Ollama. Thresholds are estimates.

## Why

Computer players consist of two parts:

1. **Nation scripts** (`AI\*.dll`, not in this repository). They contain a fixed build
   list: "build X up to N times, if the price is at most P % of the stock, with a chance
   of W %". 16 of the 20 nations use the same script with different unit names. The
   scripts only look at their own stocks and do not react to the enemy.
2. **The engine** (this repository): armies, raids, distribution of peasants, trade,
   choice of targets.

This explains the well-known weaknesses:

| Seen in the game | Cause |
|---|---|
| The computer sits on huge stocks | The scripts build one or two barracks and stables at most and only trade at fixed, very high thresholds (stone, for example, only above 120,000). |
| Armies die one by one | An inverted condition made a danger check always return 0. |
| Cavalry raids capture nothing | A misplaced bracket made a condition always false. |
| Towers and raids are aimed at the wrong player | Several places assumed that "player 0 is the enemy". |
| Allies do not help with resources | There simply was no code for it. |

## What was changed

### 1. Bug fixes (`Megapolis.cpp`)

- Raiding parties find targets to capture again and attack real enemies, not just
  player 0.
- Towers are built towards the actual enemies.
- The army strength counts all brigades instead of the first one several times.
- The distribution of peasants reaches the level "more than 75,000 food" again.
- `GetTopDanger()` works: small armies stop in front of a much stronger position and
  join larger ones.
- **Idle troops outside barracks:** Armies whose soldiers are all dead are released;
  before, no new army could be formed after 128 of them. Up to 10 armies are formed per
  pass instead of one, also from mixed troops. Orphaned and duplicate entries are
  removed, and very large crowds no longer overwrite memory.
- **Defence under attack:** With enemies in the town, or after recent losses of buildings,
  a computer player always switches to defence and trains more troops.
- **Naval programme:** If enemy warships threaten the coast or the enemy has a sizeable
  fleet, the game adds a port, warships, naval research, towers and guns to the wishes of
  the script, within cost limits.
- **Fleets instead of single ships:** Warships wait in the port until at least 5 are
  together.

- **Crash with many trees (`NewAI.cpp`, since 1.42-ai25):** The map of trees and stones cut the
  number of an object to 16 bits. With more than 65,536 of them it read a wrong or empty entry when a
  building was placed. The same mistake was in `Mine.cpp`; there it only affected the display.

- **Soldiers as a fleet (`Megapolis.cpp`, since 1.42-ai26):** When a squadron was sunk, its number stayed in
  the list of the fleet. If a troop of soldiers got that number, it counted as a squadron and was mixed with
  real ships. One computer player had "256 ships" and no usable fleet.

### 2. The general and its helpers

| File | Task |
|---|---|
| `GeneralCore.cpp` | Decisions: targets, retreat, defence, waves. No engine headers, so it can be tested on its own. |
| `AiGeneral.cpp` | Collects the situation, moves the armies, landings, sieges. |
| `AiEconomy.cpp` | Work for everybody, parallel building, artillery, ports, towers. |
| `AiOutpost.cpp` | Forward bases. |
| `AiRefuge.cpp` | Flight and a new town. |
| `AiAlliance.cpp` | Alliances. |
| `AiHelp.cpp` | Troops for an ally who has called for help. |
| `AiBalance.cpp` | Strength of the computer players: slider and adjustment. |

The rules are described in [GENERAL.md](GENERAL.md). All of this belongs to the
synchronized simulation: it uses only game state, the game's random numbers and
integers, so that all machines in a network game reach the same result.

### 3. Economy (`Economy.cpp`, random maps only)

- A computer player with a market trades surpluses for a resource that is almost used
  up. Not on "Easy" and not with the option "no trade".
- It gives surpluses to allies, human or computer, who have almost run out of a resource,
  with the usual 30 % fee.

### 4. AI director (`AiDirector.cpp`, random maps only)

Four settings per computer player sit between script and engine:

| No. | Name | Values | Effect |
|---|---|---|---|
| 0 | `military` | 0 = automatic, 1 = as scripted, 2–4 = stronger | Army units may cost a larger share of the stock and are tried more often; more barracks and stables are allowed. |
| 1 | `stance` | 0 = as scripted, 1 = defend, 2 = attack | With 1 armies stay near the town. |
| 2 | `target` | 0 = nearest enemy, 1–7 = prefer nation (value − 1) | Preferred enemy. |
| 3 | `armysize` | 1–4 | Armies gather this many times the usual size before marching. |

Without help from outside all are 0. Then only `military` has an effect, by a fixed
rule: the smallest of the six stocks decides (from 15,000 ×2, from 40,000 ×3, from
100,000 ×4).

The settings are only changed through game command 97, alliances through game command
98. Both pass through the command buffer like any player command, so they are recorded
and sent to all players.

### 5. LLM adviser (built in)

Since 1.42-ai21 the model no longer sets the four values but makes a campaign plan every few minutes. Four more
directives carry it, also through game command 97: place (4), role (5), focus (6) and alliance proposal (7). The
old values stay on "automatic". The request runs in a background thread, so the game never waits for the network.
If the model does not answer or answers nonsense, the general plans alone. Every value is checked. See
[LLM-ADVISER.md](LLM-ADVISER.md).

## Limits

- The build order of the nations stays in the script DLLs. The engine adds to their
  wishes or restrains them, it does not replace them.
- Missions and campaigns are deliberately excluded.
