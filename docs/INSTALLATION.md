# Installation des KI-Patches

Der Patch ist **kein vollständiges Spiel**. Er ersetzt eine einzige Datei in
einer vorhandenen Installation von *Cossacks: Back to War 1.42*
(cossacks-revamp-2017).

## Voraussetzungen

1. **Das Original-Release 1.42**:
   [Cossacks142.zip](https://github.com/ereb-thanatos/cossacks-revamp-2017/releases/tag/1.42)
   herunterladen und in einen Ordner entpacken, z. B. `C:\Games\Cossacks142`.
   Dieser Ordner heißt im Folgenden **Spielordner**. Darin liegt `dmcr.exe`.
2. Das
   [Microsoft Visual C++ 2015 Redistributable (x86)](https://www.microsoft.com/en-us/download/details.aspx?id=53587),
   wie beim Original.
3. Prüfen, dass das unveränderte Spiel startet, bevor etwas ausgetauscht wird.

## Dateien austauschen

| Datei im Patch | Ziel | Aktion |
|---|---|---|
| `dmcr.exe` | Spielordner | vorhandene Datei **ersetzen** |
| `llm_bridge\` | Spielordner | Begleitprogramm für die LLM-Anbindung, siehe [LLM-ANBINDUNG.md](LLM-ANBINDUNG.md) |
| `docs\` | Spielordner | diese Anleitungen |

Schritt für Schritt:

1. Im Spielordner die vorhandene `dmcr.exe` in `dmcr-original.exe` umbenennen
   (Sicherung).
2. Das ganze Patch-Archiv in den Spielordner entpacken. Danach liegen dort die
   neue `dmcr.exe` und die Ordner `llm_bridge\` und `docs\`.
3. Spiel wie gewohnt starten.

Alles andere bleibt unverändert: `resources.gsc`, `IChat.dll`,
`IntExplorer.dll`, die Volk-Skripte unter `AI\`, Spielstände und
Einstellungen.

## Zurück zum Original

Die gepatchte `dmcr.exe` löschen und `dmcr-original.exe` wieder in `dmcr.exe`
umbenennen. Falls die LLM-Anbindung benutzt wurde, zusätzlich im Spielordner
den Ordner `llm_bridge\` und die Dateien `llm_bridge.cfg`, `llm_bridge.on`,
`llm_state.json`, `llm_orders.txt` und `llm_bridge.log` löschen.
`llm_bridge.cfg` enthält einen eventuell eingegebenen API-Key.

## Was sich nach dem Patch ändert

Ohne weitere Einrichtung, auf Zufallskarten:

- Fehlerkorrekturen in der Armee- und Überfalllogik der Computerspieler.
- Computerspieler handeln am Markt und geben Überschuss an Verbündete ab.
- Reiche Computerspieler bauen mehr Kasernen, Ställe und Truppen.

Computerspieler auf „Leicht“ bekommen nur die Fehlerkorrekturen und das Teilen
mit Verbündeten. Missionen und Kampagnen bekommen nur die Fehlerkorrekturen.
Einzelheiten: [KI-VERBESSERUNGEN.md](KI-VERBESSERUNGEN.md).

Die LLM-Anbindung ist zusätzlich und freiwillig. Sie ist aus, bis sie im
Spiel unter **Options → AI Adviser (LLM)…** eingeschaltet wird.

## Wichtig

- **Mehrspieler:** Alle Spieler brauchen dieselbe `dmcr.exe`. Gepatchte und
  ungepatchte Versionen laufen gegeneinander nicht synchron.
- **Aufzeichnungen:** Mit dem Original aufgezeichnete Partien lassen sich mit
  der gepatchten Version nicht korrekt abspielen und umgekehrt.
- **Spielstände** des Originals lassen sich laden. Die Computerspieler
  verhalten sich ab dem Laden nach den neuen Regeln.

## Den Patch selbst bauen

1. Dieses Repository klonen und den Branch `ai-improvements` auschecken.
2. `src\Cossacks.sln` in Visual Studio 2015 öffnen (oder in einem neueren
   Visual Studio mit installiertem Toolset v140 und Windows-SDK 8.1).
3. Konfiguration **Release**, Plattform **Win32** bauen. Das Ergebnis liegt
   in `src\Testing\dmcr.exe`.
4. Patch-Archiv packen (Python 3):

   ```
   python tools\make_patch_zip.py --version 1.42-ai1
   ```

   Das erzeugt `Cossacks142-AI-Patch-1.42-ai1.zip` mit `dmcr.exe`,
   `llm_bridge\` und `docs\`. Dieses Archiv ist das, was auf GitHub unter
   „Releases“ hochgeladen wird.
