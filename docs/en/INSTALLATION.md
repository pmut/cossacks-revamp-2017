# Installing the patch

*[Deutsche Fassung](../INSTALLATION.md)*

The patch is **not a complete game**. It replaces a single file in an existing
installation of *Cossacks: Back to War 1.42* (cossacks-revamp-2017).

## Requirements

1. **The original 1.42 release**: download
   [Cossacks142.zip](https://github.com/ereb-thanatos/cossacks-revamp-2017/releases/tag/1.42)
   and unpack it into a folder, for example `C:\Games\Cossacks142`. This is the
   **game folder** from here on. It contains `dmcr.exe`.
2. The
   [Microsoft Visual C++ 2015 Redistributable (x86)](https://www.microsoft.com/en-us/download/details.aspx?id=53587),
   as for the original.
3. Check that the unmodified game starts before you replace anything.

## Installing

1. In the game folder, rename `dmcr.exe` to `dmcr-original.exe` as a backup.
2. Download the [latest version](https://github.com/pmut/cossacks-revamp-2017/releases)
   and unpack it into the game folder. It adds the new `dmcr.exe` and a folder
   `docs\`.
3. Start the game as usual.

Everything else stays as it is: `resources.gsc`, `IChat.dll`, `IntExplorer.dll`,
the nation scripts in `AI\`, saved games and settings.

## Back to the original

Delete the patched `dmcr.exe` and rename `dmcr-original.exe` back to `dmcr.exe`.
If they exist, you can also delete `llm_adviser.cfg`, `llm_adviser.log`,
`ai_general.cfg` and `ai_general.log`. `llm_adviser.cfg` contains your API key if
you entered one.

## What changes

Without any further setup, on random maps:

- Computer players lead mixed armies, land, lay siege, flee and attack in waves.
- The key `L` lets you form alliances during the game.

On "Easy" the effect is weaker. Missions and campaigns only get the bug fixes. The
[manual](MANUAL.md) explains what this means for playing.

The language model is optional. It is off until you switch it on under
**Options → AI Adviser (LLM)…**.

## Important

- **Multiplayer:** All players need the same `dmcr.exe`. Patched and unpatched
  versions do not stay in sync.
- **Recordings:** Games recorded with the original do not play back correctly with
  the patched version, and vice versa.
- **Saved games** of the original can be loaded. From then on the computer players
  follow the new rules.

## Building it yourself

GitHub Actions builds the releases (`.github/workflows/build.yml`, Visual Studio
2022 with toolset v143). By hand:

1. Clone this repository, branch `ai-improvements`.
2. Open `src\Cossacks.sln` in Visual Studio 2015, or in a newer version and select
   the toolset you have (project properties → Platform Toolset, Windows SDK version
   10.0).
3. Build the configuration **Release**, platform **Win32**. The result is
   `src\Testing\dmcr.exe`.
4. Pack the archive (Python 3), with a version label of your choice:

   ```
   python tools\make_patch_zip.py --version my-build
   ```
