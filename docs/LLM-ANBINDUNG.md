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

Bis 1.42-ai20 wenig: Das Modell durfte nur vier Regler stellen und wählte mit `qwen3:14b` fast immer
dasselbe. **Seit 1.42-ai21 entwirft es Feldzugspläne** (Teil 2). Ob es damit besser plant als der
General allein, ist offen. Dafür gibt es den Vergleich.

## Vergleichen: mit und ohne Berater

1. Eine **neue** Zufallskarte mit zwei Computerspielern gleicher Stufe beginnen, am besten nicht im
   selben Team.
2. Als `Adviser` **Compare: only the 1st, 3rd ...** wählen. Nur der erste Computerspieler bekommt Pläne.
3. Nach der Partie in `ai_general.log` die Zeilen mit `compare:` ansehen: Punkte, Stärke, verlorene
   Soldaten, eroberte Orte und gescheiterte Angriffe, jeweils mit „with adviser“ oder „without adviser“.
4. Mit **Compare: only the 2nd, 4th ...** wiederholen, damit nicht der bessere Startplatz entscheidet.

Eine einzelne Partie beweist wenig, erst mehrere zeigen eine Richtung.

## Teil 1: Einrichtung

### Die Einstellungsseite

Im Hauptmenü **Options** öffnen und in der Zeile über „Save Replay“ auf
**AI Adviser (LLM)…** klicken.

| Feld | Bedeutung |
|---|---|
| Adviser | `Off`, `On` oder einer der beiden Vergleiche (siehe oben). |
| Provider | Ollama (lokal), Anthropic Claude, Google Gemini, xAI Grok oder eigener Server. Die Auswahl füllt Server-URL und Modell mit Vorschlägen. |
| Server URL | Adresse der Schnittstelle ohne `/chat/completions`. |
| Model | Modellname, wie der Anbieter ihn schreibt. |
| API Key | Bearer-Token des Anbieters. Wird als `*` angezeigt. **Strg+V fügt ihn aus der Zwischenablage ein.** Für ein lokales Ollama leer lassen. |
| New Plan | Abstand zwischen zwei Plänen (2 bis 15 Minuten, Vorgabe 5). Zu Beginn jeder Angriffspause kommt immer ein neuer. Während der Friedenszeit höchstens alle 10 Minuten und noch einmal kurz vor ihrem Ende. |
| Connection | **Test connection** stellt dem Modell sofort eine kurze Testfrage mit den Werten auf der Seite, auch wenn sie noch nicht übernommen sind. |

**Apply** speichert und übernimmt, **Cancel** verwirft die Änderungen.

Unter den Feldern steht eine Statuszeile, die sich jede Sekunde aktualisiert,
zum Beispiel `Test OK: qwen3:14b answered in 2.3 s.` oder während einer
Partie `Model answered in 6.4 s with plans for 3 computer player(s).` Die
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
   21:40:12 nation 2: main attack against the mine of nation 0 in the east (197,94; defence 300, own army 4000), focus siege -- mine is weakly defended
   21:40:12 Model answered in 6.4 s with plans for 2 computer player(s), 1830 tokens.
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
| changes | Wie oft sich an den Plänen etwas geändert hat |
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

`Adviser` auf `Off`, **Apply**. Ein bestehender Plan verfällt nach etwa 25 Minuten.

## Teil 2: Was der Berater tut

### Der Feldzugsplan

Alle paar Minuten und zu Beginn jeder Angriffspause entscheidet das Modell für jeden Computerspieler:

| Teil des Plans | Auswahl | Wirkung im Spiel |
|---|---|---|
| Ziel | einer von bis zu 6 Orten, die der General für erreichbar hält | Der General bevorzugt diesen Ort deutlich, auch bei der Wahl des Landestrands. |
| Rolle | Hauptangriff oder Ablenkung | Eine Ablenkung greift früher und mit weniger Truppen an und bricht eher ab. Der Hauptangriff wartet bis zu zwei Minuten auf sie. Nur bei Verbündeten. |
| Schwerpunkt | ausgewogen, Infanterie, Kavallerie, Belagerung, Flotte | Davon wird mehr ausgebildet oder gebaut. |
| Bündnis | ein möglicher Partner | Computerspieler verbünden sich sofort, ein Mensch bekommt 5 Minuten lang ein Angebot zum halben Preis. |

Das Modell steuert **keine Einheiten**.

### Was es dafür erfährt

- Je Nation: Verbündete, Armeestärke, Infanterie, Kavallerie, Geschütze, Flotte, Bauern, Türme,
  Kasernen, Gold, Eisen, Nahrung
- Je beratenem Computerspieler: seine möglichen Ziele mit Art, Himmelsrichtung, Wert, Verteidigung,
  Türmen, Entfernung und Weg (Land oder See), Fähren und Stützpunkt
- **Seine letzten vier Unternehmungen und wie sie ausgingen**, damit es aus Fehlschlägen lernen kann
- Angriffsphase oder Pause, und wie lange sie noch dauert

Das Modell sieht damit auch die Zahlen der Gegner, wie die eingebaute KI. Gesendet werden nur diese
Spielzahlen, keine Namen, keine Chatnachrichten, keine Daten vom Rechner.

### Feste Grenzen

- Es kann nur Orte wählen, die das Spiel ihm anbietet. Alles andere wird verworfen.
- **Ab 1.42-ai22 rechnet das Spiel die Aussichten aus** (`odds`: gut, mittel, schlecht). Aussichtslose
  Ziele werden nicht mehr angeboten. Anlass: `qwen3:14b` hielt 1130 Verteidiger für schwach gegen
  eine eigene Armee von 104.
- Ein Computerspieler fast ohne Armee (Stärke unter 300) wird nicht beraten. Das spart Tokens.
- Im Vergleich steht eine Warnung in `llm_adviser.log`, wenn die Computerspieler ungleich stark sind.
- **Der General lehnt Aussichtsloses ab:** Er greift auch einen geplanten Ort nur mit genug Übermacht an.
- Nach zwei Niederlagen am selben Ort gilt der Plan nicht mehr, sonst nach etwa 25 Minuten.
- Bündnisse unterliegen derselben Gleichgewichtsregel wie im Bündnis-Fenster.
- Antwortet das Modell nicht oder unbrauchbar, wählt der General selbst. Das Spiel wartet nie darauf.
- Lehnt der Server reines JSON ab, fragt das Spiel ohne diese Vorgabe erneut.
- Antworten aus einer früheren Partie und während einer Aufzeichnung zählen nicht.

### Der Ablauf

1. Die Spielschleife übergibt die Lage alle 3 Sekunden an einen Hintergrund-Thread.
2. Der Thread stellt **eine** Frage für alle Computerspieler zusammen (WinHTTP).
3. Er prüft die Antwort und legt die Pläne bereit.
4. Die Spielschleife macht daraus Spielbefehle. Sie laufen durch denselben Puffer wie Mausklicks,
   werden also aufgezeichnet und im Netzwerk verteilt.

Die Einweisung steht im Quelltext in `LlmCore_SystemPrompt()` (`src/Main executable/LlmCore.cpp`). Dort
lässt sich das Verhalten am leichtesten anpassen. Eine Antwort sieht so aus:

```json
{"plans": [
  {"nation": 2, "target": 1, "role": "main", "focus": "siege", "ally": null,
   "reason": "town has 6 towers, our army of 8000 is twice its defence"}
]}
```

### Aufzeichnung der Pläne

`llm_plans.jsonl` im Spielordner enthält je Zeile die ganze Lage und den Plan des Modells; wie frühere
Unternehmungen ausgingen, steht in der nächsten Lage. Damit ließe sich später ein Modell auf dieses Spiel
nachtrainieren. Die Datei bleibt auf dem Rechner und darf jederzeit gelöscht werden.

### Mehrspieler und Spielstände

- Im Mehrspieler sollte nur **ein** Spieler den Berater einschalten, am
  besten der Host. Seine Anweisungen gelten für alle. Das ist ungetestet.
- Pläne werden nicht im Spielstand gespeichert. Nach dem Laden macht das Modell neue.
