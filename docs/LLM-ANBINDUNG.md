# LLM-Anbindung: Einrichtung und Funktionsweise

Mit der Anbindung berät ein Sprachmodell die Computerspieler. Es läuft
entweder lokal (Ollama) oder bei einem Anbieter (Claude, Gemini, Grok) und wird
über eine OpenAI-kompatible Schnittstelle mit Bearer-Token angesprochen.

Voraussetzung ist die gepatchte `dmcr.exe`, siehe
[INSTALLATION.md](INSTALLATION.md).

> **Stand:** Das Begleitprogramm ist gegen einen nachgebauten Modellserver
> getestet. Das Zusammenspiel mit dem laufenden Spiel und mit echten Modellen
> ist noch nicht erprobt.

## Teil 1: Was die Anbindung tut

### Die Rollen

| Teil | Aufgabe |
|---|---|
| Volk-Skript (`AI\*.dll`) | Baut Stadt und Armee nach fester Liste. Unverändert. |
| Engine (`dmcr.exe`) | Führt Einheiten, Armeen, Handel. Enthält den KI-Direktor. |
| KI-Direktor | Vier Stellschrauben pro Computerspieler, die Skript und Engine beeinflussen. |
| Begleitprogramm (`cossacks_llm_bridge.py`) | Liest die Lage, fragt das Modell, prüft die Antwort, schreibt Anweisungen. |
| Sprachmodell | Wählt die Werte der vier Stellschrauben. Sonst nichts. |

Das Modell steuert **keine einzelnen Einheiten**, baut nichts und sieht kein
Bild. Es bekommt Zahlen und gibt Zahlen zurück.

### Der Ablauf

```
          alle 3 s                              alle 45 s (einstellbar)
Spiel ──────────────▶ llm_state.json ──▶ Begleitprogramm ──────────────▶ Modell
Spiel ◀────────────── llm_orders.txt ◀── Begleitprogramm ◀── JSON-Antwort ──┘
          alle 3 s
```

1. Liegt im Spielordner die Datei `llm_bridge.on`, schreibt das Spiel alle
   3 Sekunden `llm_state.json` und liest `llm_orders.txt`.
2. Das Begleitprogramm liest den Zustand und schickt **eine** Anfrage für alle
   Computerspieler zusammen an das Modell.
3. Es prüft die Antwort (siehe „Sicherungen“) und schreibt nur die Werte, die
   sich gegenüber dem aktuellen Stand ändern, in `llm_orders.txt`.
4. Das Spiel wandelt jede Zeile in einen Spielbefehl um. Der läuft durch
   denselben Befehlspuffer wie Mausklicks eines Spielers, wird also in
   Aufzeichnungen gespeichert und im Netzwerkspiel an alle verteilt.

Das Spiel wartet nie auf das Modell. Es tauscht nur kleine Dateien aus.

### Was das Modell über die Partie erfährt

Pro Nation mit Einheiten auf der Karte:

- Nummer, Mensch oder Computer, Team-Maske (zwei Nationen sind verbündet, wenn
  ihre Masken ein gemeinsames Bit haben)
- Vorräte: Holz, Gold, Stein, Nahrung, Eisen, Kohle
- Einheiten: Bauern, Infanterie, Kavallerie, Artillerie, Schiffe
- Gebäude: gesamt, Türme, Kasernen und Ställe, Markt vorhanden
- Zahl der feindlichen Einheiten in Armeen nahe der eigenen Stadt
- die aktuell gesetzten Stellschrauben

Dazu die verbleibende Friedenszeit und der Spieltakt. Das Modell sieht damit
auch die Zahlen der Gegner. Die eingebaute KI des Spiels kennt diese ebenfalls;
einen Nebel des Krieges gibt es für Computerspieler nicht.

Es werden ausschließlich diese Spielzahlen gesendet, keine Namen, keine
Chatnachrichten, keine Daten vom Rechner.

### Die vier Stellschrauben im Detail

**`military` (Nr. 0), Werte 0–4.** Wirkt dort, wo das Skript einen Bauwunsch
äußert („baue X bis höchstens N, wenn der Preis höchstens P % des Vorrats ist,
mit Wahrscheinlichkeit W %“). Bei Faktor F (2, 3 oder 4):

- Landeinheiten der Armee: P und W werden mit F multipliziert, höchstens 100.
- Kasernen und Ställe: N wird um F − 1 erhöht.
- Forschung: P und W werden mit F multipliziert, höchstens 100.
- Söldner, Artillerie, Schiffe, Bauern und alle anderen Gebäude bleiben, wie
  das Skript sie will. Söldner sind ausgenommen, weil ihr laufender Sold die
  Goldkasse leeren und eine Meuterei auslösen kann.

Wert 1 heißt „genau wie im Skript“. Wert 0 heißt „automatisch“: Der kleinste
der sechs Vorräte bestimmt F (ab 15.000 → 2, ab 40.000 → 3, ab 100.000 → 4).
Das ist auch das Verhalten ohne LLM.

**`stance` (Nr. 1), Werte 0–2.** 0 = wie im Skript. 1 = verteidigen: Neue
Armeen entstehen schon aus kleinen Gruppen und bleiben in Stadtnähe, solange
der Feind weiter weg ist. 2 = angreifen: Der Verteidigungsmodus wird
abgeschaltet, auch wenn das Skript ihn setzt.

**`target` (Nr. 2), Werte 0–7.** 0 = nächstgelegener Feind (Original). 1–7 =
Nation mit der Nummer Wert − 1 bevorzugen: Armeen suchen zuerst feindliche
Armeen im Umkreis von 20 Kartenzellen um die Gebäude dieser Nation. Steht dort
keine, gilt die nächstgelegene feindliche Armee wie im Original. Gibt es gar
keine feindliche Armee mehr, werden zuerst einzelne Einheiten der bevorzugten
Nation gesucht. Verbündete und ausgeschiedene Nationen werden ignoriert. Im Begleitprogramm nennt das Modell
einfach die Nummer der Nation; die Umrechnung auf Wert + 1 geschieht dort.

**`armysize` (Nr. 3), Werte 1–4.** Die Mindestgröße, ab der aus gesammelten
Truppen eine Armee gebildet wird und losmarschiert, wird mit diesem Wert
multipliziert. Im Original sind das je nach Truppenart 16 bis 36 Einheiten.

Alle vier wirken nur auf Zufallskarten und nicht bei Computerspielern auf
„Leicht“.

### Was das Modell gesagt bekommt

Das Begleitprogramm schickt eine feste Einweisung (im Quelltext unter
`SYSTEM_PROMPT`, auf Englisch) und den Zustand als JSON. Die Einweisung
erklärt die vier Stellschrauben und gibt Faustregeln, etwa: verteidigen, wenn
viele Feinde nahe der Stadt stehen; schwächsten Gegner bevorzugen oder den,
den Verbündete schon angreifen; größere Armeen gegen starke Verteidiger.

Erwartete Antwort:

```json
{"orders": [
  {"nation": 2, "military": 3, "stance": 0, "target": 0, "armysize": 2,
   "reason": "reich, Gegner 0 ist am schwächsten"}
]}
```

Die Einweisung ist die Stelle, an der sich das Verhalten am leichtesten
anpassen lässt.

### Sicherungen

- Das Begleitprogramm schneidet Denkabschnitte (`<think>…</think>`) und
  Code-Rahmen ab und nimmt nur das JSON.
- Jeder Wert wird auf den erlaubten Bereich begrenzt; Unlesbares wird zum
  Standardwert.
- Anweisungen für menschliche Spieler, unbekannte Nationen oder doppelte
  Einträge werden verworfen. Ein Verbündeter als Ziel wird abgelehnt.
- Das Spiel prüft jede Zeile noch einmal selbst und begrenzt die Werte erneut.
- Pro Austausch nimmt das Spiel höchstens 16 Anweisungen an.
- Antwortet das Modell nicht, zu spät oder unbrauchbar, bleiben die letzten
  Werte stehen und die Computerspieler spielen weiter.
- Während eine Aufzeichnung abgespielt wird, ist die Anbindung aus.

### Zeitverhalten

Zwischen Lage und Wirkung liegen: bis zu 3 s (Zustand schreiben), die
Antwortzeit des Modells, bis zu 3 s (Anweisungen lesen). Bei einer Anfrage
alle 45 s sind auch 10–20 s Antwortzeit unkritisch, weil es um Entscheidungen
für die nächsten Minuten geht.

## Teil 2: Einrichtung

Benötigt wird Python 3 von [python.org](https://www.python.org/downloads/windows/).
Zusatzpakete sind nicht nötig. Der Ordner `llm_bridge\` aus dem Patch muss im
Spielordner liegen.

### Im Spiel einrichten (empfohlen)

Im Hauptmenü **Options** öffnen und in der leeren Zeile über „Save Replay“
auf **AI Adviser (LLM)…** klicken. Die Seite hat diese Felder:

| Feld | Bedeutung |
|---|---|
| Adviser | `Off` oder `On`. Nur mit `On` tauscht das Spiel Daten mit dem Begleitprogramm aus. |
| Provider | Ollama (lokal), Anthropic Claude, Google Gemini, xAI Grok oder eigener Server. Die Auswahl füllt Server-URL und Modell mit Vorschlägen. |
| Server URL | Adresse der Schnittstelle ohne `/chat/completions`. Für Ollama auf einem anderen Rechner hier dessen Adresse eintragen. |
| Model | Modellname, wie der Anbieter ihn schreibt. |
| API Key | Bearer-Token des Anbieters. Wird als `*` angezeigt. **Strg+V fügt ihn aus der Zwischenablage ein.** Für ein lokales Ollama leer lassen. |
| Ask Every | Abstand zwischen zwei Anfragen an das Modell (20 bis 120 Sekunden). |
| Auto-start | Kästchen an: Das Spiel startet das Begleitprogramm unsichtbar im Hintergrund und beendet es mit dem Spiel. Das Feld daneben ist der Befehl für Python, Standard `pyw` (der Python-Starter von python.org, ohne Konsolenfenster). Alternativ der volle Pfad, z. B. `C:\Python312\pythonw.exe`. |

**Apply** speichert und startet das Begleitprogramm neu, **Cancel** verwirft
die Änderungen. Unter den Feldern steht eine Statuszeile mit der letzten
Meldung des Begleitprogramms, z. B. `Running. 21:40:12 model answered in
6.4 s, …`. Sie wird jede Sekunde aktualisiert. Die Meldungen sind unten
erklärt.

Die Modellnamen der Vorschläge sind ein Startpunkt. Die Anbieter benennen
ihre Modelle regelmäßig um; meldet die Statuszeile `HTTP 404`, den aktuellen
Namen beim Anbieter nachsehen.

Die Einstellungen landen in `llm_bridge.cfg` im Spielordner, **samt API-Key im
Klartext**. Die Datei nicht weitergeben. Das Begleitprogramm liest sie bei
jeder Änderung neu, ein Neustart ist nicht nötig.

Meldungen, die nur die Einstellungsseite zeigt:

| Statuszeile | Ursache |
|---|---|
| `Python not found ("pyw")` | Python 3 ist nicht installiert, oder der Befehl stimmt nicht. Vollen Pfad zu `pythonw.exe` eintragen. |
| `Missing: llm_bridge\cossacks_llm_bridge.py` | Der Ordner `llm_bridge\` wurde nicht in den Spielordner entpackt. |
| `Bridge ended (code …)` | Das Begleitprogramm hat sich beendet. Der Text dahinter ist seine letzte Meldung. |
| `Start the bridge yourself.` | Auto-start ist aus. Das Begleitprogramm wie unten beschrieben von Hand starten. |

### Alternativ: Begleitprogramm von Hand starten

Das ist nur nötig, wenn Auto-start aus ist oder das Begleitprogramm auf einem
anderen Rechner laufen soll. Ist `llm_bridge.cfg` vorhanden, haben deren Werte
Vorrang vor `config.json`.

1. Im Ordner `llm_bridge` die Datei `config.example.json` nach `config.json`
   kopieren.
2. `game_dir` auf den Spielordner setzen. Schrägstriche vorwärts schreiben:
   `"C:/Games/Cossacks142"`.
3. `base_url` und `model` für den gewünschten Anbieter eintragen (unten).
4. Starten:

   ```
   python cossacks_llm_bridge.py --config config.json
   ```

   Ohne `llm_bridge.cfg` legt das Programm `llm_bridge.on` im Spielordner an
   und schaltet die Anbindung damit ein. Danach wartet es auf eine laufende
   Partie.
5. Spiel starten und eine Zufallskarte mit Computerspielern beginnen, deren
   Stufe nicht „Leicht“ ist.

Reihenfolge von Spiel und Begleitprogramm ist egal.

### A) Lokales Modell mit Ollama

```
ollama pull qwen3:14b
```

```json
"base_url": "http://localhost:11434/v1",
"model": "qwen3:14b"
```

Ein Token ist nicht nötig; Ollama ignoriert ihn.

- **Ollama auf einem anderen Rechner** (z. B. dem mit der Grafikkarte):
  `base_url` auf `http://<Adresse>:11434/v1` setzen. Ollama muss dort so
  gestartet sein, dass es Verbindungen aus dem Netz annimmt (Umgebungsvariable
  `OLLAMA_HOST=0.0.0.0`).
- **Proxy mit Token vor Ollama:** `base_url` auf die Adresse des Proxys setzen
  und den Token wie unter B) hinterlegen.
- **Denkmodus:** Modelle wie Qwen3 denken vor der Antwort. Das kostet Zeit und
  bringt hier wenig. Abschalten lässt es sich je nach Ollama-Version über ein
  Zusatzfeld, z. B. `"extra_body": {"reasoning_effort": "none"}`. Wenn die
  Antworten trotzdem lange dauern, `timeout_seconds` erhöhen.
- **`json_mode`:** Meldet der Server einen Fehler zu `response_format`, auf
  `false` setzen.

### B) Externer Anbieter mit Bearer-Token

| Anbieter | `base_url` |
|---|---|
| Anthropic (Claude) | `https://api.anthropic.com/v1` |
| Google (Gemini) | `https://generativelanguage.googleapis.com/v1beta/openai` |
| xAI (Grok) | `https://api.x.ai/v1` |

`model` ist der Modellname, wie ihn der Anbieter aktuell nennt. Ein kleines,
schnelles Modell reicht für diese Aufgabe.

Der Token wird **lokal** hinterlegt und gehört nicht in `config.json`:

- Im Spiel im Feld **API Key** (siehe oben). Er landet dann in
  `llm_bridge.cfg` und hat Vorrang vor den beiden folgenden Wegen.
- Umgebungsvariable (empfohlen), in einer Eingabeaufforderung:

  ```
  setx COSSACKS_LLM_API_KEY "dein-token"
  ```

  Danach eine neue Eingabeaufforderung öffnen und das Begleitprogramm dort
  starten.
- Oder eine Textdatei, die nur den Token enthält, außerhalb des Repositorys;
  ihren Pfad in `api_key_file` eintragen.

Das Programm schickt den Token als `Authorization: Bearer <Token>` und
schreibt ihn nie in das Protokoll. Beim Start steht dort nur „token set“ oder
„token not set“.

Kosten: eine Anfrage pro `interval_seconds` für alle Computerspieler zusammen,
mit einigen hundert bis wenigen tausend Token je Anfrage, abhängig von der
Zahl der Nationen.

### Alle Einstellungen in `config.json`

| Feld | Standard | Bedeutung |
|---|---|---|
| `game_dir` | `.` | Spielordner (dort liegt `dmcr.exe`) |
| `base_url` | `http://localhost:11434/v1` | Adresse der Schnittstelle, ohne `/chat/completions` |
| `model` | `qwen3:14b` | Modellname beim Anbieter |
| `api_key_env` | `COSSACKS_LLM_API_KEY` | Name der Umgebungsvariable mit dem Token |
| `api_key_file` | leer | Alternativ: Pfad zu einer Datei mit dem Token |
| `interval_seconds` | 45 | Abstand zwischen zwei Anfragen |
| `timeout_seconds` | 90 | Wie lange auf eine Antwort gewartet wird |
| `temperature` | 0.2 | Niedrig halten, damit die Entscheidungen nicht springen |
| `max_tokens` | 700 | Obergrenze für die Antwort |
| `json_mode` | `true` | Fordert reines JSON an (`response_format`) |
| `extra_body` | `{}` | Zusätzliche Felder für die Anfrage, anbieterspezifisch |
| `stale_state_seconds` | 20 | Ab diesem Alter gilt der Zustand als veraltet (kein Spiel läuft) |

### Prüfen, ob es läuft

- **Ohne Spiel und ohne Modell:** `python selftest.py` muss zwölf Zeilen mit
  „ok“ ausgeben.
- **Ohne Anweisungen zu schreiben:**
  `python cossacks_llm_bridge.py --config config.json --once --dry-run`
  fragt bei laufender Partie das Modell einmal und zeigt die Entscheidung.
- **Im Betrieb:** Das Fenster des Begleitprogramms und `llm_bridge.log` im
  Spielordner zeigen jede Entscheidung mit Begründung, zum Beispiel:

  ```
  21:40:12 nation 2: {'military': 3, 'stance': 0, 'target': 1, 'armysize': 2} -- rich, weakest enemy is 0
  21:40:12 model answered in 6.4 s, 3 new order(s), 3 waiting for the game
  ```

  In `llm_state.json` steht unter `directives`, was im Spiel tatsächlich gilt.

### Meldungen und ihre Bedeutung

| Meldung | Ursache |
|---|---|
| `no state file from the game yet` | Kein Spiel läuft, `game_dir` ist falsch, oder die `dmcr.exe` ist nicht die gepatchte. |
| `state file is … s old` | Die Partie ist beendet oder das Spiel steht im Menü. |
| `a mission is running` | Missionen und Kampagnen sind ausgenommen. |
| `game is paused` | Während der Pause wird nicht gefragt. |
| `no computer players to advise` | Nur Menschen oder nur Computerspieler auf „Leicht“. |
| `cannot reach the model server` | Adresse falsch, Ollama läuft nicht, keine Verbindung. |
| `the model server answered HTTP 401/403` | Token fehlt oder ist ungültig. |
| `the model server answered HTTP 404` | `base_url` oder Modellname stimmt nicht. |
| `unusable answer from the model` | Kein lesbares JSON. `max_tokens` erhöhen, Denkmodus abschalten oder ein anderes Modell wählen. |

### Abschalten

Im Spiel unter **Options → AI Adviser (LLM)…** auf `Off` stellen und
**Apply** drücken. Das beendet auch ein automatisch gestartetes
Begleitprogramm. Von Hand: Begleitprogramm beenden und `llm_bridge.on` im
Spielordner löschen. Die zuletzt gesetzten Werte gelten bis zum Ende der
Partie weiter.

### Mehrspieler und Spielstände

- Im Mehrspieler sollte nur **ein** Spieler die Anbindung einschalten, am
  besten der Host. Seine Anweisungen gelten für alle. Das ist ungetestet.
- Die Stellschrauben werden nicht im Spielstand gespeichert. Nach dem Laden
  stehen sie auf 0, bis das Begleitprogramm sie neu setzt.
