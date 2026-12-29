# The general: how computer players lead their war

*[Deutsche Fassung](../GENERAL.md)*

On random maps a "general" leads the troops of every computer player. Before, each
army, usually sorted by unit type, went for the nearest enemy, and nobody remembered
where the last one had died.

The general works **without a language model**. Missions and campaigns keep the old
logic.

> **Status:** The decisions are checked with simulated battles
> (`tools/general_core_test.cpp`, runs with every build) and tried out in some real
> games. Players should start with the [manual](MANUAL.md).

## What it does

- **Assessment** (every 64 game ticks): Where are enemy troops, towers and worthwhile
  targets? Units are rated by type and hit points. The force values in the game data
  are useless for this: they rate a cannon like a peasant.
- **Gathering:** New troops of all kinds go to a rally point outside the town and
  become one army there.
- **Attack:** Only with 40 men or more (rising to 120 in the course of the game) and
  only if the army is stronger than its target. It weighs value, defence and distance,
  so it prefers a poorly guarded mine to a fortified town. After waiting for a long
  time it accepts a smaller advantage.
- **No columns one after the other:** No second army goes to the same target while the
  first is on its way. A second front needs one and a half times as many troops.
- **Marching order:** Pikemen in front, shooters behind them, guns in the rear,
  cavalry on the wings.
- **In battle:** Cavalry prefers guns and shooters and avoids pikemen; shooters prefer
  cavalry. Peasants and buildings come last.
- **Breaking off:** If the enemy on the spot is much stronger, the army retreats. The
  place is remembered: the next attack there needs more troops or goes elsewhere. The
  memory fades.
- **Defence:** The nearest armies go where the enemy is until they are clearly
  stronger. Attackers only return if the troops at home are not enough.
- **Mix:** A type of unit there is too much of is not trained while a missing one is
  available. The mix depends on the enemy: more shooters against riders, more heavy
  cavalry against shooters.
- **Raids** of light cavalry happen during the whole game, with pauses in between.

On "Easy" it attacks earlier and with a smaller advantage, does not learn from defeats
and ignores the mix.

## Island maps (since 1.42-ai12)

If no opponent can be reached on foot, the general prepares a landing:

1. It builds what a port requires (market), then the port, then the blacksmith and the
   artillery depot for the ferries.
2. Depending on the size of the army it builds three to eight ferries, plus warships.
   On the two highest levels up to 14 (since 1.42-ai22).
3. Boarding starts with 60 waiting soldiers (rising to 120). All ferries load at the
   same time, with mixed troops.
4. They sail together to a weakly defended beach with worthwhile targets behind it.
   The forward base is set up there, and the ferries fetch reinforcements.

A serious attack on its own town interrupts the boarding. If the enemy fleet is far
stronger, loaded ferries wait for their warships for a while.

## Forward base (since 1.42-ai14)

Instead of sending one troop after the other across the map, the general settles in
front of the enemy and attacks from there:

1. **Choosing the place:** by land the last safe spot before the enemy town, on island
   maps a beach with room behind it. For a time it avoids places where it was beaten.
2. **Going together:** Several ferries sail at once and land in the same place.
   Frigates and ships of the line sail ahead and wait beside the beach. By land the
   main army marches first.
3. **Building:** Up to 20 peasants come along and start as soon as the first are
   ashore; nobody waits for late ferries. Two out of three build towers, the third a
   stable at the same time. Then follow an artillery depot, barracks and more towers.
   About seven work on one site at most, the others start the next. If a site makes no
   progress although peasants stand there, they get new orders. Finished towers are
   upgraded at once, under fire only one at a time so that the others keep shooting.
4. **Training there:** Stables and barracks at the base come first for money and
   housing. New soldiers gather on the spot.
5. **Attacking:** only when a tower and a stable or barracks stand and the advantage is
   large enough. Beaten troops retreat to the base. Since 1.42-ai22 a large attack no
   longer turns back because a few riders show up at the base, and scattered defenders
   join into one army.
6. **Moving on:** When there is nothing left to take around it, the base moves on.

Targets near its own town are still attacked directly. There is no base on "Easy".

## Waves and pauses (since 1.42-ai18)

So that you have time to play and not only to defend, the computer players attack
humans in waves. The pause applies to all of them together.

- **Wave:** It begins with the first attack on a human and ends when nobody has
  attacked for a minute and at least 150 men took part in total, or after 6 minutes at
  the latest. Since 1.42-ai22 troops at sea and at a base in front of a human count as
  well: the ferries bring reinforcements within the same wave. Since 1.42-ai24 the 6
  minutes only begin when somebody is ashore.
- **Crossing (since 1.42-ai24):** A landing place is no longer given up while troops for it
  are on board (about 9 minutes at most, not counting pauses). Before, it often expired
  shortly before they arrived. If the enemy rules the sea, troops go on board less often.
- **Pause:** 15 minutes. Armies withdraw, landings and raids stop, the fleet sails home.
  The computer players build, research and gather troops. Whoever comes too close is
  still fought.
- **Afterwards:** Two minutes before the end troops go on board and the warships put to
  sea. Ferries wait for each other so that the wave is large.
- **Loading:** After loading a saved game it is 5 minutes at first.

Time is counted in game ticks (3500 per minute). At a different game speed it takes
longer or shorter. Against other computer players the armies go on fighting on land
during the pause. In single player the length can be changed: a file `ai_general.cfg`
in the game folder with the line `pause=20` (minutes, 0 = off).

## Strength and adjustment (since 1.42-ai23)

The key `Y`, or "Computer strength (Y)" in the menu at the top centre.

- **Slider:** 50 to 150 %, for all computer players.
- **Adjustment to the human players** (on by default): About every 9 seconds the own side is
  compared with the strongest enemy side that includes a human: soldiers, ships, towers,
  peasants, buildings and a little gold. If the human has less than 80 %, the computer
  holds back, down to 40 % of the slider. If the human has more than 120 %, the strength
  rises to at most 130 %. It changes slowly, by about 7 points per minute at most.
- Computer players without human enemies are not adjusted.

| What changes | weaker | stronger |
|---|---|---|
| Training time of all units | longer | shorter |
| Peasants, at most | fewer (at least 60) | more (up to 400) |
| Ferries, at most | fewer (at least 3) | more (up to 14) |
| Pause between the waves | up to twice as long | down to 65 % |
| Army | limited compared to the strongest enemy, at 50 % to about 70 % | no limit |

About 150 men are always allowed, and the limit does not apply while its town is attacked.
Planning and tactics stay the same. Together this gives a value between 30 and 160 %. Above
100 % the computer trains faster than a human would at the same level. This is the only real
advantage it gets.

## Pauses, ferries and the fleet (since 1.42-ai26)

- **The pause is for humans only:** Between two waves computer players go on landing at other computer
  players. Afterwards they prefer humans as the target of a landing.
- **The own island is no wave:** Whoever only removes an enemy building or bridgehead on the own island does
  not use up a wave, and does not stop the landings.
- **Escort:** The time spent in the port during the pause no longer counts. The ferries then wait for their
  warships and do not set out one by one.
- **Ferries:** Full ferries that were pushed away from the pier sail nevertheless. Whoever finds no place to
  land for 14,000 ticks (about 4 minutes) brings the men home. The log says `ferries:`.

## Alliances (since 1.42-ai20)

The key `L` or "Alliances (L)" in the menu at the top centre opens the window (random
maps only, not in missions).

- **Offer:** Choose a computer player and a resource, then "Form alliance". You pay at
  once and the partner receives everything. The price rises with its strength, plus a
  tenth of your stock of that resource.
- **Balance:** It refuses if the alliance would be more than 1.6 times as strong as the
  strongest remaining enemy, or if no enemy would be left. Soldiers, ships, towers,
  peasants, buildings and a little gold count.
- **Notice:** "End alliance" takes effect after a minute. After that it accepts no offer
  for 15 minutes. Nobody changes sides more often than every 5 minutes.
- **Among computer players:** If somebody has been much stronger for 3 minutes than two
  computer players who are enemies, they unite, under the same limit and not in the
  first 12 minutes. `unite=0` in `ai_general.cfg` switches this off in single player.

**Overview and call for help (since 1.42-ai25):** The window shows every nation with its colour, its
relation to you, its allies and its strength. "Call for help" calls all allied computer players:

- **Destination:** the caller's building with the strongest enemies near by, otherwise the middle of the town.
- **On foot** the armies that wait at home set out. They protect the friend's buildings like their own and
  go home when it has been quiet for 3 minutes, after 20 minutes at the latest.
- **By sea** the call comes before landings of their own, and also during the pause between waves. The
  ferries hardly wait for each other, the warships come along. Those who have landed stay as a garrison as
  long as the alliance lasts. When it ends, they are enemies in your country.
- **Size:** about one and a half times the attackers, 80 to 400 men. Whoever has nobody at the moment keeps
  sending for 6 minutes. Whoever is in danger keeps the troops at home.
- You can call again after a minute, but not in peace time. After loading a game you have to call again. The
  log says `help:`.

Allies do not attack each other, computer players send resources, and they win together.
Since 1.42-ai24 only those involved in a change plan anew; waves and pauses go on. Alliances are stored in saved
games, a running notice is not. Humans can only ally with each other before the game.

## Artillery and sieges (since 1.42-ai17)

- **Depots:** With 60 peasants and 40 soldiers it builds an artillery depot, later a
  second one, and one at the forward base.
- **Guns:** Idle depots cast what is missing: about one mortar per 18 soldiers (30 at
  most) and up to ten howitzers and ten cannons. Cannons only if there is enough gold
  for their upkeep. Since 1.42-ai24 research no longer blocks the depots: while mortars
  are missing they cast and research by turns, even if the army is large enough.
- **Siege:** An army with at least three guns keeps its distance from towers and
  buildings while the guns shoot, for 3000 ticks at most. Then it storms.

None of this happens if artillery is disabled in the game options.

## Flight and a new town (since 1.42-ai17)

- **When:** no town hall is left, or the enemy in the town has been more than twice as
  strong as all soldiers and towers there for 2000 ticks.
- **Where:** a place far from the enemy, if possible with wood and stone. If its own
  island is not safe, a ferry takes them to another shore.
- **Who:** up to 60 peasants, including those in the mines. On land the troops cover them
  instead of running into the lost town one by one.
- **Afterwards:** They build a town hall. Once it stands, it is the new centre and the
  economy starts again from there.
- **Cancelled:** If the attack is beaten off first, they return.

## Towers and fleet (since 1.42-ai13)

- **Towers:** It builds them where they are needed most: at the port, the town hall and
  the mines, first on the side where enemy ships lie. Up to 13 in danger, otherwise up
  to 9; those at the forward base are extra. Each tower is then upgraded to fire faster.
- **Research:** Frigates, ships of the line and faster shipbuilding are researched once
  a port stands.
- **Ships:** Idle ports first build two ferries, then warships, then more ferries. If the
  coast is blockaded, warships come first. The fleet grows with that of the enemy.
- **No jams (since 1.42-ai15):** If a computer player's ship makes no headway for a second
  or two, it slips past its own and allied ships. Enemy ships still block the way.
  Nothing changes for the ships of human players.
- **No standstill (since 1.42-ai22):** A squadron that gets nowhere for about 35 seconds
  receives new orders. New ships that lay in the dock without an order put to sea.

None of this applies on "Easy", which keeps the simpler coastal defence.

## Economy: everything at once (since 1.42-ai12)

- **Peasants:** Whoever has no work gets some within seconds, even if the field is not
  ripe, the wood is cut down or the mine is full. If there are no trees or stones near a
  storehouse, a new one is built where there still are some.
- **Building sites:** Up to eight at once (one per 15 peasants), plus houses. A failed
  search for a place no longer holds up anything else.
- **Training:** Every idle barracks, stable and town hall gets an order; with a full
  treasury also in a new town with few peasants (since 1.42-ai22). If all are busy
  and the stocks are full, another building is added.
- **Trade (since 1.42-ai24):** If the market hardly pays for one resource any more, the
  next one is sold; very large stocks also at bad rates, for example when gold is missing.
- **Saving:** If the army is much stronger than the strongest enemy, it spends less on
  soldiers so that research and the 18th century remain affordable.

The extended training does not apply on "Easy".

## With a language model

If the AI adviser is on, the model makes a campaign plan every few minutes: next target, main attack or
diversion, what to train more of, a possible ally (since 1.42-ai21). The general prefers the planned target but
still attacks only with enough superiority. After two defeats there he drops the plan. See
[LLM-ADVISER.md](LLM-ADVISER.md).

## Log

The general writes its decisions to `ai_general.log` in the game folder:

```
   7680 nation 1: army 3 (1240) attacks 62,18, defence 480
   9984 nation 1: army 3 (610) breaks off at 62,18, enemy strength 1450
```

The number in brackets is the strength, followed by the place in map cells of 256
pixels. Every 1500 ticks there is an overview of troops, mix, economy, fleet (`navy:`),
artillery (`guns:`, existing and wanted) and forward base (`base:`), in an emergency also
of the town (`town:`). Beginnings and ends of waves are marked `waves:`, alliances
`alliance:`, the plan of the adviser `plan:` and the comparison with and without it `compare:`. The file can be deleted at any time.

## Comparing old and new logic

A file `ai_general.cfg` in the game folder with the line

```
old=2
```

gives nation 2 the old army logic; separate several with commas. Both then play in the
same game. Single player only.

## Limits

- Warships follow the old logic while no landing is in progress.
- The nation scripts still decide what else is built and researched.
- After loading a saved game all armies gather anew first.
