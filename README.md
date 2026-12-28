# Cossacks: Back to War 1.42 – better computer players

*[Deutsche Fassung](README.de.md)*

A fork of [ereb-thanatos/cossacks-revamp-2017](https://github.com/ereb-thanatos/cossacks-revamp-2017)
that turns the computer players on random maps into serious opponents. It is a
patch for the original 1.42 release: **one file is replaced, `dmcr.exe`.**

**[Download the latest version](https://github.com/pmut/cossacks-revamp-2017/releases)**
· **[Manual](docs/en/MANUAL.md)** · **[Installation](docs/en/INSTALLATION.md)**

## What is different?

| Original | This fork |
|---|---|
| The computer hoards resources and builds little at a time. | It builds and trains in many places at once and trades on the market. |
| Troops march to their death one group at a time, sorted by type. | A "general" gathers mixed armies, picks targets, retreats and remembers defeats. |
| Little happens on island maps. | It lands with ferries and warships and sets up a forward base outside your town. |
| Towers stop almost everything. | It brings mortars, howitzers and cannons and lays siege. |
| An overrun town is the end. | It flees with some peasants and founds a new town elsewhere. |
| Attacks have no rhythm. | Large waves, with 15 minutes of rest for you in between. |
| Teams are fixed before the game. | Alliances with computer players during the game (key `L`). |
| – | A language model can advise the computer players if you like. **Everything works without it.** |

Missions and campaigns keep their old behaviour, apart from bug fixes.

## Documentation

- **[Manual](docs/en/MANUAL.md)**: why this fork exists, what it changes, what that means for solo players
- [Installation](docs/en/INSTALLATION.md): install, go back to the original, build it yourself
- [The general](docs/en/GENERAL.md): the rules the computer players follow, in detail
- [Technical changes](docs/en/TECHNICAL-CHANGES.md): bug fixes and structure
- [Connecting a language model](docs/en/LLM-ADVISER.md): Ollama or an online provider
- [README of the original project](docs/ORIGINAL-README.md) (English, Russian)

## Status

Work in progress. Versions are built automatically and tried out in real games,
mostly on island maps against two "very hard" opponents. The newest features have
often seen little testing, so all versions are marked as pre-releases.
