# Technische Änderungen

*[English version](en/TECHNICAL-CHANGES.md)*

Für Spieler gibt es das [Handbuch](HANDBUCH.md). Hier geht es um Ursachen und
Aufbau.

Dieser Fork ändert an *Cossacks: Back to War 1.42* (cossacks-revamp-2017) vor
allem das Verhalten der Computerspieler. Neu in der Bedienung sind das
Bündnis-Fenster, der Regler für die Stärke, die Seite für den LLM-Berater und Tausenderpunkte in der
Rohstoffleiste. Grafik und Netzwerk sind unverändert.

> **Stand:** Der Spielcode wird bei jedem Push von GitHub Actions gebaut,
> und in einzelnen echten Partien ausprobiert, meist auf Inselkarten mit
> `qwen3:14b` über Ollama. Schwellenwerte sind Schätzungen.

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
- **Untätige Truppen vor Kasernen** (ab 1.42-ai8):
  - Armeen, deren Soldaten alle gefallen sind, werden freigegeben. Vorher
    belegten sie ihren Platz für immer; nach 128 solcher Armeen entstand im
    ganzen Spiel keine neue mehr, und alles Neue blieb vor den Kasernen stehen.
  - Pro Durchlauf entstehen bis zu 10 Armeen statt höchstens einer.
  - Erreicht keine einzelne Truppenart ihre Mindestzahl (z. B. 36 Pikeniere),
    die Gesamtzahl aber schon, wird aus dem gemischten Haufen eine Armee.
  - Verwaiste und doppelte Einträge in der Armeeliste werden entfernt;
    Zusammenführungen übergehen aufgelöste Armeen.
  - Sehr große Haufen (über 1024 bzw. 2048 Einheiten) überschreiben keinen
    Speicher mehr.
- **Verteidigung bei Angriff** (ab 1.42-ai9): Stehen Feinde in der Stadt oder
  hat ein Computerspieler kürzlich Gebäude verloren, schaltet er zwingend in
  den Verteidigungsmodus und baut (bei automatischem Militärwert) verstärkt
  Truppen nach. Vorher konnte die Haltung „angreifen“ die Verteidigung auch
  während eines Angriffs abschalten.
- **Marineprogramm** (ab 1.42-ai10): Kommt ein feindliches Kriegsschiff in
  Schussweite eines Gebäudes (etwa einer Küstenmine) oder hat der Gegner eine
  nennenswerte Flotte, wechselt der Computerspieler für eine Weile in den
  Marinemodus. Dann fügt das Spiel zu den Wünschen des Volk-Skripts hinzu:
  einen Hafen vor allen anderen Gebäuden (später einen zweiten),
  Kriegsschiffe, die Forschungen des Hafens (ohne Fischerei), Türme und
  Kanonen/Mörser (sofern auf der Karte erlaubt). Jeweils nur, was gerade
  baubar und bezahlbar ist, mit Kostengrenzen. Die Hafenplatzsuche meidet von
  sich aus Küsten direkt neben feindlichen Schiffen.
- **Flotten statt Einzelschiffe** (ab 1.42-ai10): Kriegsschiffe warten am
  Hafen, bis mindestens 5 zusammen sind, und laufen dann gemeinsam aus; eine
  Flotte wird nicht mehr in Dreiergruppen zerteilt. Wartende Schiffe
  bekämpfen weiterhin Feinde in Reichweite. Kann sich ein Computerspieler nie
  5 Schiffe leisten, bleiben seine Schiffe zur Verteidigung am Hafen.

- **Absturz bei vielen Bäumen** (`NewAI.cpp`, ab 1.42-ai25): Die Karte der Bäume und Steine kürzte die
  Nummer eines Objekts auf 16 Bit. Bei mehr als 65.536 Objekten las sie beim Setzen eines Gebäudes einen
  falschen oder leeren Eintrag. Derselbe Fehler steckte in `Mine.cpp`, dort nur in der Anzeige.

- **Soldaten als Flotte** (`Megapolis.cpp`, ab 1.42-ai26): Wurde ein Geschwader versenkt, blieb seine Nummer
  in der Flottenliste. Bekam danach ein Soldatentrupp diese Nummer, galt er als Geschwader und wurde mit
  echten Schiffen vermischt. Ein Computerspieler hatte so „256 Schiffe“ und keine brauchbare Flotte.

### Militärische Führung: der General (ab 1.42-ai11)

Auf Zufallskarten führt jetzt ein „General“ die Truppen jedes
Computerspielers: gemischte Verbände, Sammeln, Zielwahl, Rückzug, Gedächtnis
für Niederlagen. Er braucht kein LLM. Einzelheiten: [GENERAL.md](GENERAL.md).

### 2. Wirtschaft (`Economy.cpp`, nur Zufallskarten)

- Eine KI mit fertigem Markt tauscht Überschuss gegen eine fast leere
  Ressource. Nicht auf „Leicht“ und nicht mit der Option „kein Handel“.
- Eine KI gibt Überschuss an Verbündete ab (Mensch oder Computer), denen eine
  Ressource fast ausgegangen ist, mit den üblichen 30 % Abzug.

### 3. KI-Direktor (`AiDirector.cpp`, nur Zufallskarten; auf „Leicht“ nur mit LLM)

Zwischen Skript und Engine liegen jetzt vier Stellschrauben pro Computerspieler:

| Nr. | Name | Werte | Wirkung |
|---|---|---|---|
| 0 | `military` | 0 = automatisch, 1 = wie im Skript, 2–4 = verstärkt | Armee-Einheiten dürfen einen größeren Anteil des Vorrats kosten und werden öfter versucht; zusätzliche Kasernen und Ställe sind erlaubt. Söldner und Artillerie bleiben unverändert. |
| 1 | `stance` | 0 = wie im Skript, 1 = verteidigen, 2 = angreifen | Bei 1 bleiben Armeen in Stadtnähe. |
| 2 | `target` | 0 = nächster Feind, 1–7 = Nation (Wert − 1) bevorzugen | Armeen suchen zuerst Ziele bei der Stadt dieser Nation. |
| 3 | `armysize` | 1–4 | Armeen sammeln das x-Fache der üblichen Größe, bevor sie losziehen. |

Die Stärke der Computerspieler (Regler und Anpassung) liegt in einem eigenen Modul, `AiBalance.cpp`, die Hilfe für Verbündete in `AiHelp.cpp`.

Ohne äußere Hilfe steht alles auf 0. Dann wirkt nur `military` nach einer festen
Regel: Der kleinste der sechs Vorräte entscheidet (ab 15.000 ×2, ab 40.000 ×3,
ab 100.000 ×4).

Die Stellschrauben gehören zum Spielstand und werden ausschließlich über den
neuen Spielbefehl 97 geändert. Der läuft wie jeder Spielerbefehl durch den
Befehlspuffer, wird also aufgezeichnet und an alle Mitspieler verteilt.

### 4. LLM-Anbindung (eingebaut)

Seit 1.42-ai21 stellt das Modell nicht mehr die vier Regler, sondern entwirft alle paar Minuten einen
Feldzugsplan. Dafür gibt es vier weitere Direktiven, ebenfalls über Spielbefehl 97: Ort (4), Rolle (5),
Schwerpunkt (6) und Bündnisangebot (7). Die alten Regler bleiben auf „automatisch“.

Die Anfrage läuft in einem Hintergrund-Thread; das Spiel wartet nie auf das Netzwerk. Antwortet das Modell
nicht oder unsinnig, plant der General allein. Jeder Wert wird geprüft. Einzelheiten:
[LLM-ANBINDUNG.md](LLM-ANBINDUNG.md).

## Installieren und einrichten

- **Patch einspielen** (Original 1.42 nötig, eine Datei wird ersetzt) und
  selbst bauen: [INSTALLATION.md](INSTALLATION.md)
- **Lokales oder externes Sprachmodell anbinden** und was die Anbindung im
  Einzelnen tut: [LLM-ANBINDUNG.md](LLM-ANBINDUNG.md)

## Grenzen

- Die Baureihenfolge der Völker bleibt in den Skript-DLLs. Der Direktor
  verstärkt oder bremst deren Wünsche, er ersetzt sie nicht.
- Das Modell verbessert, **was** die KI tut (wann angreifen, wen, mit wie
  vielen), nicht wie gut die Einheiten im Gefecht geführt werden.
- Missionen und Kampagnen sind bewusst ausgenommen.
