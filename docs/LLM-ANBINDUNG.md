# LLM-Anbindung: Einrichtung und Funktionsweise

*[English version](en/LLM-ADVISER.md)*

Mit der Anbindung berät ein Sprachmodell die Computerspieler. Es läuft
entweder lokal (Ollama) oder bei einem Anbieter (Claude, Gemini, Grok) und wird
über eine OpenAI-kompatible Schnittstelle mit Bearer-Token angesprochen.

Die Anbindung ist **in die gepatchte `dmcr.exe` eingebaut**. Es wird kein
weiteres Programm und kein Python gebraucht. Installation des Patches:
[INSTALLATION.md](INSTALLATION.md).

> **Stand:** Die Verarbeitung von Fragen und Antworten ist mit Testfällen
> geprüft (`tools/llm_core_test.cpp`, läuft bei jedem Build). In echten
> Partien lief sie mit `qwen3:14b` und `qwen2.5:7b-instruct` über Ollama, mit
> den Online-Anbietern noch nicht.

## Was es bringt

Nicht zu viel erwarten. In den letzten beiden Testpartien mit `qwen3:14b` wollte das Modell in 98 %
seiner Anweisungen den höchsten Militärwert und änderte die Armeegröße nie; meist bekamen alle
Computerspieler dieselben Anweisungen. Über Ziele, Rückzüge und Landungen entscheidet ohnehin der
General, der ohne Modell arbeitet. Einen direkten Vergleich mit und ohne Berater gibt es bisher
nicht. Größere Modelle könnten mehr bringen, das ist nicht getestet.

## Teil 1: Einrichtung

### Die Einstellungsseite

Im Hauptmenü **Options** öffnen und in der Zeile über „Save Replay“ auf
**AI Adviser (LLM)…** klicken.

| Feld | Bedeutung |
|---|---|
| Adviser | `Off` oder `On`. |
| Provider | Ollama (lokal), Anthropic Claude, Google Gemini, xAI Grok oder eigener Server. Die Auswahl füllt Server-URL und Modell mit Vorschlägen. |
| Server URL | Adresse der Schnittstelle ohne `/chat/completions`. |
| Model | Modellname, wie der Anbieter ihn schreibt. |
| API Key | Bearer-Token des Anbieters. Wird als `*` angezeigt. **Strg+V fügt ihn aus der Zwischenablage ein.** Für ein lokales Ollama leer lassen. |
| Ask Every | Abstand zwischen zwei Anfragen (20 bis 120 Sekunden). |
| Connection | **Test connection** stellt dem Modell sofort eine kurze Testfrage mit den Werten auf der Seite, auch wenn sie noch nicht übernommen sind. |

**Apply** speichert und übernimmt, **Cancel** verwirft die Änderungen.

Unter den Feldern steht eine Statuszeile, die sich jede Sekunde aktualisiert,
zum Beispiel `Test OK: qwen3:14b answered in 2.3 s.` oder während einer
Partie `Model answered in 6.4 s with orders for 3 computer player(s).` Die
Meldungen sind unten erklärt.

Die Einstellungen stehen in `llm_adviser.cfg` im Spielordner, **samt API-Key
im Klartext**. Die Datei nicht weitergeben.

### A) Lokales Modell mit Ollama

```
ollama pull qwen3:14b
```

Provider **Ollama (local)** wählen. Server-URL `http://localhost:11434/v1`
und Modell `qwen3:14b` sind voreingestellt, API Key bleibt leer.

- **Ollama auf einem anderen Rechner** (z. B. dem mit der Grafikkarte):
  Server-URL `http://<Adresse>:11434/v1`. Ollama muss dort so gestartet sein,
  dass es Verbindungen aus dem Netz annimmt (Umgebungsvariable
  `OLLAMA_HOST=0.0.0.0`), und die Firewall muss Port 11434 durchlassen.
- **Proxy mit Token vor Ollama:** Provider **Custom server**, Adresse des
  Proxys als Server-URL, Token als API Key.
- **Denkmodus abgeschaltet:** Mit Provider **Ollama (local)** fragt das Spiel
  zuerst über Ollamas eigene Schnittstelle (`/api/chat`) mit `think: false`
  und erzwungenem JSON. Denkende Modelle wie `qwen3:14b` antworten so in
  Sekunden statt Minuten. Steht ein Proxy vor Ollama, der `/api/chat` nicht
  kennt, fällt das Spiel automatisch auf `/chat/completions` zurück und schickt
  dort `think: false` und `reasoning_effort: none` mit; lehnt der Server diese
  Felder ab, lässt es sie weg. Welcher Weg benutzt wird, steht im Protokoll
  („using Ollama API /api/chat with thinking off“). Mit Provider
  **Custom server** wird nur der zweite Weg versucht.
- Zusätzlich hängt das Spiel bei Modellen, deren Name mit `qwen3` beginnt,
  `/no_think` an die Frage an. Als Rückfall sind bis zu 4000 Token Antwort und
  3 Minuten Zeit erlaubt, und das JSON wird notfalls auch im Denktext gesucht.

### B) Externer Anbieter mit Bearer-Token

| Provider | Server-URL (voreingestellt) | Modell (Vorschlag) |
|---|---|---|
| Anthropic Claude | `https://api.anthropic.com/v1` | `claude-haiku-5-5` |
| Google Gemini | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.5-flash` |
| xAI Grok | `https://api.x.ai/v1` | `grok-3-mini` |

Die Modellnamen sind nur ein Startpunkt; die Anbieter benennen ihre Modelle
regelmäßig um. Meldet der Test `HTTP 404`, den aktuellen Namen beim Anbieter
nachsehen. Ein kleines, schnelles Modell reicht für diese Aufgabe.

Den API-Key beim Anbieter erzeugen, kopieren und im Feld **API Key** mit
**Strg+V** einfügen. Das Spiel schickt ihn als
`Authorization: Bearer <Key>` und schreibt ihn nie in das Protokoll.

Kosten: eine Anfrage pro Intervall für alle Computerspieler zusammen, mit
einigen hundert bis wenigen tausend Token je Anfrage, abhängig von der Zahl
der Nationen.

### Prüfen, ob es läuft

1. Auf der Einstellungsseite **Test connection** drücken. Die Statuszeile
   muss `Test OK` melden.
2. `Adviser` auf `On`, **Apply**.
3. Eine Zufallskarte mit Computerspielern beginnen oder einen solchen
   Spielstand laden. Die Stufe der Computerspieler ist egal.
4. `llm_adviser.log` im Spielordner zeigt jede Entscheidung mit Begründung:

   ```
   21:40:12 nation 2: military 3, stance 0, target 1, armysize 2 -- rich, weakest enemy is 1
   21:40:12 Model answered in 6.4 s with orders for 3 computer player(s), 1830 tokens.
   ```

   Die Einstellungsseite ist nur im Hauptmenü erreichbar. Nach der Partie
   zeigt ihre Statuszeile die letzte Meldung, alle früheren stehen im
   Protokoll.

### Anzeige im Spiel

Ist der Berater eingeschaltet, steht während einer Partie auf einer
Zufallskarte mittig unter der Ressourcenleiste eine Zeile wie

```
LLM: 12 answers | 31 changes | 18.4k tokens
```

| Teil | Bedeutung |
|---|---|
| answers | Brauchbare Antworten des Modells in dieser Partie |
| changes | Stellschrauben, die das Modell tatsächlich geändert hat (Spielbefehle) |
| tokens | Verbrauch laut Server (Frage + Antwort), Summe der Partie. `tokens: n/a`, wenn der Server keine Angabe macht |
| `asking...` | Eine Anfrage läuft gerade |
| `error` | Die letzte Anfrage ist fehlgeschlagen; Grund in `llm_adviser.log` |

Die Zähler beginnen mit jeder neuen oder geladenen Partie bei null. Wie viele
Token eine Partie kostet, steht zusätzlich nach jeder Antwort im Protokoll.

### Meldungen und ihre Bedeutung

| Meldung | Ursache |
|---|---|
| `The adviser is switched off.` | `Adviser` steht auf `Off`. |
| `Waiting for a game …` | Keine Partie läuft. Normal im Menü. |
| `A mission is running …` | Missionen und Kampagnen sind ausgenommen. |
| `Game paused.` | Während der Pause wird nicht gefragt. |
| `No computer players to advise …` | In der Partie gibt es keine Computerspieler. |
| `cannot connect …` | Server läuft nicht, Adresse oder Port falsch, Firewall. |
| `server name not found …` | Tippfehler in der Server-URL. |
| `no answer in time …` | Modell zu langsam (Grenze 3 min) oder Server hängt. |
| `the model used up all tokens while thinking …` | Ein denkendes Modell hat seine 4000 Token verbraucht, bevor es geantwortet hat. Ein Instruct-Modell ohne Denkphase wählen. |
| `secure connection failed …` | https-Problem, z. B. Proxy mit eigenem Zertifikat. |
| `server answered HTTP 401` / `403` | API Key fehlt oder ist ungültig. |
| `server answered HTTP 404` | Server-URL oder Modellname stimmt nicht. |
| `server answered HTTP 429` | Zu viele Anfragen oder kein Guthaben mehr beim Anbieter. |
| `unusable answer from the model …` | Kein lesbares JSON. Anderes Modell wählen; die Antwort steht im Protokoll. |

Hinter einer HTTP-Meldung steht, soweit vorhanden, die Fehlermeldung des
Servers im Wortlaut.

### Abschalten

`Adviser` auf `Off`, **Apply**. Die zuletzt gesetzten Werte gelten bis zum
Ende der Partie weiter.

## Teil 2: Was die Anbindung tut

### Die Rollen

| Teil | Aufgabe |
|---|---|
| Volk-Skript (`AI\*.dll`) | Baut Stadt und Armee nach fester Liste. Unverändert. |
| Engine (`dmcr.exe`) | Führt Einheiten, Armeen, Handel. Enthält den KI-Direktor. |
| KI-Direktor | Vier Stellschrauben pro Computerspieler, die Skript und Engine beeinflussen. |
| KI-Berater (in `dmcr.exe`) | Fragt das Modell im Hintergrund, prüft die Antwort, gibt die Werte an den Direktor. |
| Sprachmodell | Wählt die Werte der vier Stellschrauben. Sonst nichts. |

Das Modell steuert **keine einzelnen Einheiten**, baut nichts und sieht kein
Bild. Es bekommt Zahlen und gibt Zahlen zurück.

### Der Ablauf

```
             alle 3 s                          alle 45 s (einstellbar)
Spielschleife ───────▶ Lage ───▶ Hintergrund-Thread ──── HTTP + Bearer ────▶ Modell
Spielschleife ◀─────── Werte ◀── Hintergrund-Thread ◀──── JSON-Antwort ─────┘
             alle 3 s
```

1. Ist der Berater eingeschaltet, übergibt die Spielschleife alle 3 Sekunden
   eine Zusammenfassung der Lage an einen Hintergrund-Thread.
2. Der Thread schickt im eingestellten Abstand **eine** Anfrage für alle
   Computerspieler zusammen an das Modell. Dafür nutzt er WinHTTP, die
   HTTP-Bibliothek von Windows.
3. Er prüft die Antwort (siehe „Sicherungen“) und legt die Entscheidungen
   bereit.
4. Die Spielschleife nimmt sie beim nächsten Durchlauf und erzeugt für jeden
   Wert, der sich ändert, einen Spielbefehl. Der läuft durch denselben
   Befehlspuffer wie Mausklicks eines Spielers, wird also in Aufzeichnungen
   gespeichert und im Netzwerkspiel an alle verteilt.

Das Spiel wartet nie auf das Modell; Netzwerk und Wartezeit liegen allein im
Hintergrund-Thread.

### Was das Modell über die Partie erfährt

Pro Nation mit Einheiten auf der Karte:

- Nummer, Mensch oder Computer, Team-Maske (zwei Nationen sind verbündet, wenn
  ihre Masken ein gemeinsames Bit haben)
- Vorräte: Holz, Gold, Stein, Nahrung, Eisen, Kohle
- Einheiten: Bauern, Infanterie, Kavallerie, Artillerie, Schiffe
- Gebäude: gesamt, Türme, Kasernen und Ställe, Markt vorhanden
- Zahl der feindlichen Einheiten in Armeen nahe der eigenen Stadt
- feindliche Schiffe vor der eigenen Stadt, kürzlich verlorene Gebäude und ob
  das Spiel die Stadt als angegriffen ansieht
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
abgeschaltet, auch wenn das Skript ihn setzt – **außer die Stadt wird
angegriffen** (ab 1.42-ai9): Stehen mindestens 8 feindliche Einheiten in
Stadtnähe oder hat der Computerspieler in den letzten 3000 Spieltakten ein
Gebäude verloren (auch Minen, auch durch Schiffe), verteidigt er immer,
gleich welche Haltung gesetzt ist. Diese Regel gilt auch ohne LLM.
Umgekehrt hält Wert 1 (ab 1.42-ai13) die Armee nur zu Hause, solange mindestens
8 feindliche Soldaten in Stadtnähe stehen. Schiffe allein sind kein Grund.

**`target` (Nr. 2), Werte 0–7.** 0 = nächstgelegener Feind (Original). 1–7 =
Nation mit der Nummer Wert − 1 bevorzugen: Armeen suchen zuerst feindliche
Armeen im Umkreis von 20 Kartenzellen um die Gebäude dieser Nation. Steht dort
keine, gilt die nächstgelegene feindliche Armee wie im Original. Gibt es gar
keine feindliche Armee mehr, werden zuerst einzelne Einheiten der bevorzugten
Nation gesucht. Verbündete und ausgeschiedene Nationen werden ignoriert. Das Modell nennt
einfach die Nummer der Nation; die Umrechnung auf Wert + 1 macht das Spiel.

**`armysize` (Nr. 3), Werte 1–4.** Die Mindestgröße, ab der aus gesammelten
Truppen eine Armee gebildet wird und losmarschiert, wird mit diesem Wert
multipliziert. Im Original sind das je nach Truppenart 16 bis 36 Einheiten.

Alle vier wirken nur auf Zufallskarten. Bei Computerspielern auf „Leicht“
wirkt nur, was das Modell ausdrücklich setzt; die automatische Regel bei
`military` = 0 bleibt dort aus.

### Was das Modell gesagt bekommt

Das Spiel schickt eine feste Einweisung (im Quelltext
`LlmCore_SystemPrompt()` in `src/Main executable/LlmCore.cpp`, auf Englisch)
und den Zustand als JSON. Die Einweisung
erklärt die vier Stellschrauben und gibt Faustregeln, etwa: verteidigen, wenn
viele Feinde nahe der Stadt stehen; schwächsten Gegner bevorzugen oder den,
den Verbündete schon angreifen; größere Armeen gegen starke Verteidiger.

Die Einweisung legt fest, dass alle Computerspieler **eine Seite gegen die
menschlichen Spieler** bilden: Sie bekommen denselben menschlichen Gegner als
Ziel und sollen gleichzeitig angreifen. Einen anderen Computerspieler wählt
das Modell nur, wenn kein Mensch mehr auf der Karte ist. Die Bündnisse im
Spiel selbst ändert das nicht: Sind die Computer laut Spieleinstellung nicht
verbündet, kämpfen ihre Truppen weiter gegeneinander, wenn sie sich begegnen.
Wer sie wirklich als Team will, stellt sie im Spielmenü in dasselbe Team.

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

- Denkabschnitte (`<think>…</think>`) und Code-Rahmen in der Antwort werden
  abgeschnitten, nur das JSON zählt.
- Jeder Wert wird auf den erlaubten Bereich begrenzt; Unlesbares wird zum
  Standardwert.
- Anweisungen für menschliche Spieler, unbekannte Nationen oder doppelte
  Einträge werden verworfen. Ein Verbündeter als Ziel wird abgelehnt.
- Lehnt der Server die Anforderung von reinem JSON (`response_format`) ab,
  fragt das Spiel automatisch ohne sie erneut.
- Antwortet das Modell nicht, zu spät oder unbrauchbar, bleiben die letzten
  Werte stehen und die Computerspieler spielen weiter.
- Antworten, die zu einer früheren Partie gehören, werden verworfen.
- Während eine Aufzeichnung abgespielt wird, ist die Anbindung aus.

### Zeitverhalten

Zwischen Lage und Wirkung liegen: bis zu 3 s (Lage übergeben), die
Antwortzeit des Modells, bis zu 3 s (Werte übernehmen). Bei einer Anfrage
alle 45 s sind auch 10–20 s Antwortzeit unkritisch, weil es um Entscheidungen
für die nächsten Minuten geht.

### Mehrspieler und Spielstände

- Im Mehrspieler sollte nur **ein** Spieler den Berater einschalten, am
  besten der Host. Seine Anweisungen gelten für alle. Das ist ungetestet.
- Die Stellschrauben werden nicht im Spielstand gespeichert. Nach dem Laden
  stehen sie auf 0, bis das Modell sie neu setzt.
