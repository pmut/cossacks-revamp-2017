# Manual

*[Deutsche Fassung](../HANDBUCH.md)*

For players, above all for games alone against the computer. Everything here
applies to **random maps**; missions and campaigns keep their old behaviour,
apart from bug fixes.

1. [Why this fork exists](#1-why-this-fork-exists)
2. [The essentials for solo players](#2-the-essentials-for-solo-players)
3. [What the computer does differently](#3-what-the-computer-does-differently)
4. [Alliances](#4-alliances)
5. [Tips](#5-tips)
6. [Settings](#6-settings)
7. [Logs](#7-logs)
8. [Limits](#8-limits)

## 1. Why this fork exists

Playing Cossacks against the computer soon became monotonous. It sat on huge
stocks, sent its troops out piecemeal and was hardly a threat on island maps.
There were two reasons:

- **Rigid build lists.** The scripts of the nations work through a fixed list and
  do not react to the opponent.
- **Bugs in the army logic.** The danger check always answered "no danger", for
  example, and raiding parties never captured anything.

The computer should be an opponent that plans like a human: build up, gather,
attack with a purpose, retreat, start again. The fork gives it **no extra
resources or units** for this. It only makes better use of what it has. The one exception:
above 100 % strength it trains faster ([Settings](#6-settings)).

## 2. The essentials for solo players

- **It gets much harder.** If you are used to "very hard", start one level lower.
  "Easy" stays closest to the original.
- **The strength adjusts.** If you are far behind, the computer holds back. If you are far
  ahead, it does more. The key **`Y`** opens the slider.
- **The game has a rhythm.** A large wave of attacks is followed by 15 minutes of
  rest in which you can build, research or strike back.
- **Islands no longer protect you.** The enemy lands, and brings peasants who
  build towers on your ground.
- **Towers alone are not enough.** Mortars outrange them.
- **A victory needs finishing.** An overrun opponent can start again elsewhere
  with a handful of peasants.
- **You can negotiate.** An alliance costs resources but may save you a front.

## 3. What the computer does differently

### Economy

Peasants without work are given some. Several building sites run at once, idle
barracks and stables train soldiers, and surpluses go to the market or to allies.

**What it means for you:** The enemy grows faster and replaces its losses. Raids on
peasants, mines and mills pay off more than before.

### Armies

Troops gather outside the town and form a mixed army. It attacks when it is
stronger than its target and prefers poorly guarded places. If things go badly,
it retreats and comes back stronger or somewhere else. The computer trains more
shooters against many riders and more heavy cavalry against shooters.

**What it means for you:** Outposts and mines need protection. If you rely on a
single type of unit, you will be countered.

### Landings and forward bases

If no opponent can be reached on foot, the computer builds ports, ferries and
warships. Several ferries land together, and peasants put up towers, a stable, an
artillery depot and barracks. The attacks start from there. It sets up such bases
on large land maps as well. On the two highest levels up to 14 ferries come, and they
fetch reinforcements within the same wave.

**What it means for you:** The best moment to step in is the landing itself, before
the first tower stands. Warships off your own coast pay for themselves.

### Artillery and sieges

An army with at least three guns keeps its distance and shells towers and buildings
for just under a minute. Then it storms.

**What it means for you:** Do not wait behind your towers. Guns are helpless in close
combat and a good target for cavalry.

### Waves and pauses

A wave ends when nobody has attacked for a minute and at least 150 men took part in
total, or after 6 minutes at the latest. Then **all** computer players leave you
alone for 15 minutes: armies withdraw, landings stop, the fleet sails home. After
loading a saved game you get 5 minutes at first.

**What it means for you:** Time for your own plans. If you come too close, the enemy
fights during the pause as well. A forward base outside your town stays where it
is, so this is the time to clear it.

### Flight and a new town

If its town cannot be held, the computer brings up to 60 peasants to safety, by
ferry if need be, and builds a new town hall elsewhere.

**What it means for you:** Chase fleeing peasants and sink ferries, or you will have
another opponent later.

### Ships

When the computer's ships get stuck, they slip past their own and allied ships, so
that ports no longer jam. They cannot pass yours: a blockade of warships works.

## 4. Alliances

Key **`L`**, or "Alliances (L)" in the menu at the top centre of the screen.

At the top every nation is listed with its colour, its relation to you (`ALLY` or `Enemy`), its allies
and its strength. A click on a line selects that computer player.

1. Choose a computer player. The coloured bar shows which one it is.
2. Choose the resource you want to pay with.
3. Click **Form alliance**. You pay at once.

- **Price:** It rises with the strength of the partner, plus a tenth of your stock of
  the chosen resource.
- **The computer refuses** if together you would be more than 1.6 times as strong as
  the strongest remaining enemy, or if no enemy would be left.
- **End alliance** ends it after one minute. That partner then accepts no offer from
  you for 15 minutes.
- **Call for help** calls all allied computer players. Whoever has soldiers to spare sends them to your
  most threatened building, on foot or by ferry. By sea this takes some minutes, so call early. Possible
  once a minute, not in peace time.
- **Computer players also unite against you**, when you have been much stronger for
  3 minutes than two of them who are enemies of each other.

Allies do not attack each other and win together. With the AI adviser a computer player may
offer you an alliance itself, at half price for 5 minutes.

## 5. Tips

- **Think of the coast early.** A few upgraded towers and some warships at the landing
  places are worth more than many towers around the town hall.
- **Keep cavalry ready** to reach landings and guns quickly.
- **Use the pause.** First clear bases outside your town, then repair and upgrade,
  then attack.
- **Too hard?** Move the slider (key `Y`) to the left, choose a lower level, a longer pause (`pause=25`) or an alliance.
- **Too easy?** Move the slider to the right, switch the adjustment off, use a shorter pause, or put the computer players into one team before the
  game.

## 6. Settings

**Strength of the computer players:** the key **`Y`**, or "Computer strength (Y)" in the menu
at the top centre, at any time during the game.

- **Slider:** 50 to 150 %; `Normal` sets 100 %.
- **Adjust on/off:** adjustment to the human players, on at first. Whoever is far behind gets
  weaker opponents: smaller armies, slower training, longer pauses. Whoever is far ahead gets
  stronger ones. This happens slowly, over several minutes.
- The bottom line shows the current strength of each computer player.

The setting is kept for the next games. In a network game the host decides.

Create a text file called `ai_general.cfg` in the game folder, with one setting per
line. It only works in single player, from the next time you start or load a game.

| Line | Meaning | Default |
|---|---|---|
| `pause=20` | Minutes between two waves, 0 to 120; `0` switches pauses off | 15 |
| `unite=0` | Computer players do not form alliances with each other | allowed |
| `strength=100` | Slider for the strength, 50 to 150; also written by the window | 100 |
| `adapt=0` | No adjustment to the human players; also written by the window | on |
| `old=2` | Nation 2 uses the old army logic, for comparison | none |

All minutes are counted in game ticks. At a different game speed they take longer or
shorter.

**Language model (optional):** Under **Options → AI Adviser (LLM)…** a model can make
campaign plans for the computer players: where to strike next, who creates a diversion,
what to train, whom to offer an alliance. It does not control units. Without a model the
computer has the same abilities. With **Compare** only every second computer player gets
plans. Setup:
[LLM-ADVISER.md](LLM-ADVISER.md).

## 7. Logs

- `ai_general.log`: what the computer players decide, and why
- `llm_adviser.log`: the plans of the language model and its reasons
- `llm_plans.jsonl`: situation and plan as raw data

They are in the game folder and can be deleted at any time. If something looks odd,
`ai_general.log` helps to find the reason. The file `llm_adviser.cfg` contains your
API key if you entered one: do not pass it on.

## 8. Limits

- **Work in progress.** Alliances, sieges and refounding are new and have seen little
  testing.
- **The nation scripts remain.** Research and basic development still follow the
  original scripts.
- **Not everything is saved.** After loading, armies gather anew, and a flight or a
  notice to end an alliance starts over.
- **Multiplayer:** Everybody needs exactly the same `dmcr.exe`. Humans can only ally
  with each other before the game.
- **Recordings** made with the original do not play back correctly.
