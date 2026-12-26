# Bessere Computergegner und -verbündete

Dieser Fork ändert an *Cossacks: Back to War 1.42* (cossacks-revamp-2017) nur
eines: das Verhalten der Computerspieler. Grafik, Netzwerk, Regeln und Bedienung
sind unverändert.

> **Stand:** Der Spielcode ist nur syntaktisch geprüft (keine neuen
> Compilerfehler gegenüber dem Original), aber noch **nicht in Visual Studio
> gebaut und nicht im Spiel getestet**. Das Begleitprogramm für die
> LLM-Anbindung ist gegen einen nachgebauten Modellserver getestet, nicht
> gegen das laufende Spiel. Schwellenwerte sind Schätzungen.

## Warum

Die Computerspieler bestehen aus zwei Teilen:

1. **Volk-Skripte** (`AI\*.dll`, nicht in diesem Repository). Sie enthalten eine
   feste Bauliste: „baue X bis höchstens N Stück, wenn der Preis höchstens P %
   des Vorrats ist, mit Wahrscheinlichkeit W %“. 16 der 20 Völker benutzen
   dasselbe Skript mit getauschten Einheitennamen. Die Skripte fragen nur
   eigene Bestände ab und reagieren nicht auf den Gegner.
2. **Engine** (dieses Repository): Armeeführung, Überfälle, Bauernverteilung,
   Handel, Zielwahl.

Daraus entstehen die bekannten Schwächen:

| Beobachtung im Spiel | Ursache |
|---|---|
| Die KI sitzt auf riesigen Vorräten | Die Skripte bauen höchstens ein bis zwei Kasernen und Ställe und handeln nur an festen, sehr hohen Schwellen (z. B. Stein erst über 120.000). |
| Armeen laufen einzeln in den Tod | Eine Gefahrenprüfung lieferte wegen einer verdrehten Abfrage immer 0. |
| Reiter-Überfälle erobern nichts | Eine Bedingung war wegen eines Klammerfehlers immer falsch. |
| Türme und Überfälle richten sich gegen den falschen Spieler | Mehrere Stellen nahmen fest „Spieler 0 ist der Feind“ an. |
| Verbündete helfen nicht mit Ressourcen | Dafür gab es schlicht keinen Code. |

## Was geändert wurde

### 1. Fehlerkorrekturen (`Megapolis.cpp`)

- Überfalltrupps finden wieder Ziele zum Erobern und greifen echte Feinde an
  statt nur Spieler 0.
- Türme werden in Richtung der tatsächlichen Feinde gebaut.
- Die eigene Armeestärke zählt alle Brigaden statt die erste mehrfach.
- Die Bauernverteilung erreicht die Stufe „über 75.000 Nahrung“ wieder.
- `GetTopDanger()` funktioniert: Kleine Armeen halten vor einer deutlich
  stärkeren Stellung an und schließen sich größeren an. Das ändert das
  Verhalten am stärksten. Wird die KI dadurch zu passiv, diesen einen Commit
  zurücknehmen.

### 2. Wirtschaft (`Economy.cpp`, nur Zufallskarten)

- Eine KI mit fertigem Markt tauscht Überschuss gegen eine fast leere
  Ressource. Nicht auf „Leicht“ und nicht mit der Option „kein Handel“.
- Eine KI gibt Überschuss an Verbündete ab (Mensch oder Computer), denen eine
  Ressource fast ausgegangen ist, mit den üblichen 30 % Abzug.

### 3. KI-Direktor (`AiDirector.cpp`, nur Zufallskarten, nicht auf „Leicht“)

Zwischen Skript und Engine liegen jetzt vier Stellschrauben pro Computerspieler:

| Nr. | Name | Werte | Wirkung |
|---|---|---|---|
| 0 | `military` | 0 = automatisch, 1 = wie im Skript, 2–4 = verstärkt | Armee-Einheiten dürfen einen größeren Anteil des Vorrats kosten und werden öfter versucht; zusätzliche Kasernen und Ställe sind erlaubt. Söldner und Artillerie bleiben unverändert. |
| 1 | `stance` | 0 = wie im Skript, 1 = verteidigen, 2 = angreifen | Bei 1 bleiben Armeen in Stadtnähe. |
| 2 | `target` | 0 = nächster Feind, 1–7 = Nation (Wert − 1) bevorzugen | Armeen suchen zuerst Ziele bei der Stadt dieser Nation. |
| 3 | `armysize` | 1–4 | Armeen sammeln das x-Fache der üblichen Größe, bevor sie losziehen. |

Ohne äußere Hilfe steht alles auf 0. Dann wirkt nur `military` nach einer festen
Regel: Der kleinste der sechs Vorräte entscheidet (ab 15.000 ×2, ab 40.000 ×3,
ab 100.000 ×4).

Die Stellschrauben gehören zum Spielstand und werden ausschließlich über den
neuen Spielbefehl 97 geändert. Der läuft wie jeder Spielerbefehl durch den
Befehlspuffer, wird also aufgezeichnet und an alle Mitspieler verteilt.

### 4. LLM-Anbindung (`tools/llm_bridge`)

Ein Sprachmodell kann die vier Stellschrauben etwa einmal pro Minute setzen. Es
steuert keine Einheiten.

```
Spiel ──schreibt──▶ llm_state.json ──▶ Begleitprogramm ──HTTP + Bearer-Token──▶ Modell
Spiel ◀──liest──── llm_orders.txt ◀── Begleitprogramm ◀──────── JSON-Antwort ──┘
```

- Das Spiel tauscht nur Dateien aus und wartet nie auf das Netzwerk.
- Antwortet das Modell nicht oder unsinnig, spielt die KI einfach weiter wie
  ohne Anbindung. Jeder Wert wird im Begleitprogramm und noch einmal im Spiel
  auf den erlaubten Bereich begrenzt.
- Menschliche Spieler werden nie gesteuert.

## Bauen

Wie im Original: Projektmappe in Visual Studio 2015 unter Windows öffnen und
bauen. Neu sind nur `AiDirector.cpp` und `AiDirector.h`, beide sind im Projekt
eingetragen. Die fertige `dmcr.exe` ersetzt die im Spielordner. Die
`AI\*.dll` bleiben, wie sie sind.

Im Mehrspieler brauchen alle Spieler dieselbe `dmcr.exe`. Alte Aufzeichnungen
laufen mit der neuen Version nicht mehr synchron.

## LLM-Anbindung einrichten

Voraussetzung: Python 3 (keine Zusatzpakete).

1. `tools/llm_bridge/config.example.json` nach `config.json` kopieren und
   `game_dir` auf den Spielordner setzen (dort liegt `dmcr.exe`).
2. Anbieter eintragen:

   | Anbieter | `base_url` | `model` |
   |---|---|---|
   | Ollama lokal | `http://localhost:11434/v1` | z. B. `qwen3:14b` |
   | Anthropic (Claude) | `https://api.anthropic.com/v1` | Modellname laut Anbieter |
   | Google (Gemini) | `https://generativelanguage.googleapis.com/v1beta/openai` | Modellname laut Anbieter |
   | xAI (Grok) | `https://api.x.ai/v1` | Modellname laut Anbieter |

   Alle vier werden über dieselbe OpenAI-kompatible Schnittstelle
   (`/chat/completions`) mit `Authorization: Bearer <Token>` angesprochen.
3. Token **lokal** hinterlegen, nie im Repository:
   - Umgebungsvariable: `setx COSSACKS_LLM_API_KEY "dein-token"` (danach neue
     Eingabeaufforderung öffnen), oder
   - eine Textdatei außerhalb des Repositorys und deren Pfad in `api_key_file`.

   Ein lokales Ollama braucht keinen Token. Hängt ein Proxy mit Token davor,
   gilt dasselbe wie bei den Cloud-Anbietern.
4. Starten: `python cossacks_llm_bridge.py --config config.json`
   Das Programm legt im Spielordner `llm_bridge.on` an. Diese Datei schaltet
   die Anbindung im Spiel ein; löschen schaltet sie aus.
5. Spiel starten, Zufallskarte mit Computerspielern (nicht „Leicht“).
   Entscheidungen samt Begründung stehen im Fenster des Begleitprogramms und
   in `llm_bridge.log` im Spielordner.

Zum Ausprobieren ohne Spiel und ohne Modell: `python selftest.py`.

Hinweise:

- **Lokale Modelle:** Wenn das Modell lange „nachdenkt“, dauert jede Antwort
  entsprechend. Über `extra_body` lassen sich anbieterspezifische Felder
  mitschicken, etwa zum Abschalten des Denkmodus. Unterstützt der Server
  `response_format` nicht, `json_mode` auf `false` setzen.
- **Kosten bei Cloud-Anbietern:** eine Anfrage pro `interval_seconds` für alle
  Computerspieler zusammen.
- **Mehrspieler:** Nur ein Spieler (am besten der Host) sollte die Anbindung
  einschalten. Seine Befehle gelten für alle. Das ist ungetestet.
- **Spielstände:** Die Stellschrauben werden nicht gespeichert. Nach dem Laden
  stehen sie auf 0, bis das Begleitprogramm sie neu setzt.

### Dateiformate

`llm_state.json` (vom Spiel): pro Nation Ressourcen, Einheiten nach Art,
Gebäude, Stadtmitte, bekannte Feindarmeen und die aktuellen Stellschrauben,
dazu `session` (Kennung der laufenden Partie) und `last_seq`.

`llm_orders.txt` (vom Begleitprogramm):

```
session 123456
1 2 0 3      <- laufende Nummer, Nation, Stellschraube, Wert
2 2 2 1
```

Das Spiel führt jede Zeile genau einmal aus, in aufsteigender Reihenfolge der
laufenden Nummer, und nur wenn `session` zur laufenden Partie passt.

## Grenzen

- Die Baureihenfolge der Völker bleibt in den Skript-DLLs. Der Direktor
  verstärkt oder bremst deren Wünsche, er ersetzt sie nicht.
- Das Modell verbessert, **was** die KI tut (wann angreifen, wen, mit wie
  vielen), nicht wie gut die Einheiten im Gefecht geführt werden.
- Seelandungen der KI berücksichtigen weiterhin nur Spieler 0.
- Missionen und Kampagnen sind bewusst ausgenommen.
