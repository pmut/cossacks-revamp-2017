# Handbuch

*[English version](en/MANUAL.md)*

Für Spieler, vor allem für Partien allein gegen den Computer. Alles gilt für
**Zufallskarten**; Missionen und Kampagnen behalten bis auf Fehlerkorrekturen
ihr altes Verhalten.

1. [Warum es diesen Fork gibt](#1-warum-es-diesen-fork-gibt)
2. [Das Wichtigste für Solospieler](#2-das-wichtigste-für-solospieler)
3. [Was der Computer jetzt anders macht](#3-was-der-computer-jetzt-anders-macht)
4. [Bündnisse](#4-bündnisse)
5. [Tipps](#5-tipps)
6. [Einstellungen](#6-einstellungen)
7. [Protokolle](#7-protokolle)
8. [Grenzen](#8-grenzen)

## 1. Warum es diesen Fork gibt

Gegen den Computer wurde Cossacks schnell eintönig. Er saß auf riesigen
Vorräten, schickte Truppen einzeln los und war auf Inselkarten kaum eine Gefahr.
Das hatte zwei Gründe:

- **Starre Baulisten.** Die Skripte der Völker arbeiten eine feste Liste ab und
  reagieren nicht auf den Gegner.
- **Fehler in der Armeeführung.** Zum Beispiel lieferte die Gefahrenprüfung
  immer „keine Gefahr“, und Überfalltrupps eroberten nie etwas.

Der Computer soll ein Gegner sein, der wie ein Mensch plant: aufbauen,
sammeln, gezielt angreifen, sich zurückziehen, neu anfangen. Der Fork
schenkt ihm dafür **keine zusätzlichen Rohstoffe oder Einheiten**. Er nutzt nur
besser, was er hat. Einzige Ausnahme: Über 100 % Stärke bildet er schneller aus
([Einstellungen](#6-einstellungen)).

## 2. Das Wichtigste für Solospieler

- **Es wird deutlich schwerer.** Wer „sehr schwer“ gewohnt war, fängt am besten
  eine Stufe tiefer an. „Leicht“ bleibt am nächsten am Original.
- **Die Stärke passt sich an.** Liegst du weit zurück, hält sich der Computer zurück.
  Bist du weit voraus, legt er zu. Taste **`Y`** öffnet den Regler dafür.
- **Das Spiel hat einen Rhythmus.** Auf eine große Angriffswelle folgen 15
  Minuten Pause zum Aufbauen, Forschen oder Gegenangriff.
- **Inseln schützen nicht mehr.** Der Gegner landet, und zwar mit Bauern, die
  bei dir Türme bauen.
- **Türme allein reichen nicht.** Mörser schießen weiter als sie.
- **Ein Sieg braucht Nacharbeit.** Ein überrannter Gegner kann mit wenigen
  Bauern an anderer Stelle neu anfangen.
- **Du kannst verhandeln.** Ein Bündnis kostet Rohstoffe, spart dir aber
  womöglich eine Front.

## 3. Was der Computer jetzt anders macht

### Wirtschaft

Bauern ohne Arbeit bekommen welche. Mehrere Baustellen laufen gleichzeitig, freie
Kasernen und Ställe bilden aus, Überschüsse gehen auf den Markt oder an Verbündete.

**Für dich heißt das:** Der Gegner wächst schneller und ersetzt Verluste. Überfälle
auf Bauern, Minen und Mühlen lohnen sich mehr als früher.

### Armeen

Truppen sammeln sich vor der Stadt zu einer gemischten Armee. Sie greift an, wenn
sie dem Ziel überlegen ist, und bevorzugt schwach bewachte Orte. Läuft es
schlecht, zieht sie sich zurück und kommt stärker oder anderswo wieder. Gegen
viele Reiter baut der Computer mehr Schützen, gegen Schützen mehr schwere
Kavallerie.

**Für dich heißt das:** Außenposten und Minen brauchen Schutz. Wer nur eine
Truppenart baut, wird gekontert.

### Landung und Stützpunkt

Ist kein Gegner zu Fuß erreichbar, baut der Computer Häfen, Fähren und
Kriegsschiffe. Mehrere Fähren landen zusammen, Bauern errichten Türme, Stall,
Artilleriedepot und Kaserne. Von dort greift er an. Auch auf großen Landkarten
setzt er solche Stützpunkte. Auf den beiden höchsten Stufen kommen bis zu 14 Fähren, die
in derselben Welle Nachschub holen.

**Für dich heißt das:** Die beste Zeit zum Eingreifen ist die Landung, solange noch
kein Turm steht. Kriegsschiffe vor der eigenen Küste zahlen sich aus.

### Artillerie und Belagerung

Mit mindestens drei Geschützen bleibt eine Armee auf Abstand und beschießt Türme
und Gebäude, knapp eine Minute lang. Danach stürmt sie.

**Für dich heißt das:** Warte nicht hinter den Türmen. Geschütze sind im Nahkampf
wehrlos und ein gutes Ziel für Kavallerie.

### Wellen und Pausen

Eine Welle endet, wenn eine Minute lang niemand mehr angreift und insgesamt
mindestens 150 Mann dabei waren, spätestens nach 6 Minuten. Dann lassen dich
**alle** Computerspieler 15 Minuten in Ruhe: Armeen ziehen sich zurück, Landungen
ruhen, die Flotte fährt heim. Nach dem Laden eines Spielstands sind es zunächst 5
Minuten.

**Für dich heißt das:** Zeit für den eigenen Plan. Kommst du dem Gegner zu nahe,
kämpft er aber auch in der Pause. Ein Stützpunkt vor deiner Stadt bleibt stehen;
räume ihn jetzt ab.

### Flucht und Neugründung

Ist seine Stadt nicht zu halten, bringt der Computer bis zu 60 Bauern in Sicherheit,
notfalls per Fähre, und baut woanders ein neues Rathaus.

**Für dich heißt das:** Verfolge fliehende Bauern und versenke Fähren, sonst hast du
später wieder einen Gegner.

### Schiffe

Festgefahrene Schiffe des Computers gleiten an eigenen und verbündeten vorbei,
damit sich Häfen nicht mehr verstopfen. An deinen Schiffen kommen sie nicht
vorbei: Eine Sperre aus Kriegsschiffen wirkt.

## 4. Bündnisse

Taste **`L`** oder „Alliances (L)“ im Menü oben in der Bildmitte.

Oben steht jede Nation mit Farbe, Verhältnis zu dir (`ALLY` oder `Enemy`), ihren Verbündeten und
ihrer Stärke. Ein Klick auf eine Zeile wählt den Computerspieler aus.

1. Computerspieler auswählen. Der Farbbalken zeigt, wer gemeint ist.
2. Rohstoff wählen, mit dem du bezahlst.
3. **Form alliance** klicken. Bezahlt wird sofort.

- **Preis:** Er steigt mit der Stärke des Partners. Dazu kommt ein Zehntel deines
  Vorrats am gewählten Rohstoff.
- **Er lehnt ab**, wenn ihr zusammen mehr als 1,6-mal so stark wärt wie der
  stärkste übrige Gegner, oder wenn kein Gegner übrig bliebe.
- **End alliance** beendet das Bündnis nach einer Minute. Dieser Partner nimmt
  dann 15 Minuten kein Angebot von dir an.
- **Call for help** ruft alle verbündeten Computerspieler. Wer Soldaten übrig hat, schickt sie zu
  deinem am stärksten bedrohten Gebäude, zu Fuß oder mit Fähren. Über See dauert das einige Minuten:
  rufe früh. Einmal pro Minute möglich, nicht in der Friedenszeit.
- **Computer verbünden sich auch gegen dich:** wenn du 3 Minuten lang deutlich
  stärker bist als zwei von ihnen, die miteinander verfeindet sind.

Verbündete greifen sich nicht an und gewinnen gemeinsam. Mit dem KI-Berater kann dir
ein Computerspieler auch selbst ein Bündnis anbieten, 5 Minuten lang zum halben Preis.

## 5. Tipps

- **Früh an die Küste denken.** Wenige aufgerüstete Türme und einige Kriegsschiffe
  an den Landestellen sind mehr wert als viele Türme um das Rathaus.
- **Reiter bereithalten,** um Landungen und Geschütze schnell zu erreichen.
- **Die Pause nutzen.** Erst Stützpunkte vor der Stadt räumen, dann reparieren und
  aufrüsten, dann selbst angreifen.
- **Zu schwer?** Den Regler (Taste `Y`) nach links, niedrigere Stufe, längere Pause (`pause=25`) oder ein Bündnis.
- **Zu leicht?** Den Regler nach rechts, die Anpassung ausschalten, kürzere Pause, oder die Computerspieler vor dem Spiel in ein Team
  setzen.

## 6. Einstellungen

**Stärke der Computerspieler:** Taste **`Y`** oder „Computer strength (Y)“ im Menü oben in
der Bildmitte, jederzeit im Spiel.

- **Regler:** 50 bis 150 %, `Normal` stellt 100 % ein.
- **Adjust on/off:** Anpassung an die Menschen, anfangs eingeschaltet. Wer weit zurückliegt,
  bekommt schwächere Gegner: kleinere Armeen, langsamere Ausbildung, längere Pausen. Wer weit
  voraus ist, bekommt stärkere. Das geschieht langsam, über mehrere Minuten.
- Unten steht, welche Stärke jeder Computerspieler gerade hat.

Die Einstellung bleibt für die nächsten Partien erhalten. Im Netzwerk bestimmt sie der Host.

Lege im Spielordner die Textdatei `ai_general.cfg` an, eine Einstellung je Zeile.
Sie wirkt nur im Einzelspieler, ab dem nächsten Start oder Laden einer Partie.

| Zeile | Bedeutung | Ohne Angabe |
|---|---|---|
| `pause=20` | Minuten zwischen zwei Wellen, 0 bis 120; `0` schaltet Pausen ab | 15 |
| `unite=0` | Computer verbünden sich nicht untereinander | erlaubt |
| `strength=100` | Regler für die Stärke, 50 bis 150; schreibt auch das Fenster | 100 |
| `adapt=0` | keine Anpassung an die Menschen; schreibt auch das Fenster | an |
| `old=2` | Nation 2 benutzt die alte Armeelogik, zum Vergleichen | keine |

Alle Minuten werden in Spieltakten gezählt. Bei anderer Spielgeschwindigkeit
dauern sie länger oder kürzer.

**Sprachmodell (freiwillig):** Unter **Options → AI Adviser (LLM)…** kann ein
Modell Feldzugspläne für die Computerspieler entwerfen: wo als Nächstes
angegriffen wird, wer ablenkt, was ausgebildet wird, wem ein Bündnis angeboten
wird. Es steuert keine Einheiten. Ohne Modell spielt der Computer mit denselben
Fähigkeiten. Mit **Compare** bekommt nur jeder zweite Computerspieler Pläne, zum
Vergleichen. Einrichtung: [LLM-ANBINDUNG.md](LLM-ANBINDUNG.md).

## 7. Protokolle

- `ai_general.log`: was die Computerspieler entscheiden und warum
- `llm_adviser.log`: Pläne des Sprachmodells mit Begründung
- `llm_plans.jsonl`: Lage und Plan im Rohformat

Sie liegen im Spielordner und dürfen jederzeit gelöscht werden. Fällt dir etwas
Seltsames auf, hilft `ai_general.log` bei der Suche nach dem Grund. Die Datei
`llm_adviser.cfg` enthält einen eventuell eingegebenen API-Key: nicht weitergeben.

## 8. Grenzen

- **In Entwicklung.** Bündnisse, Belagerung und Neugründung sind neu und noch
  wenig erprobt.
- **Volk-Skripte bleiben.** Forschung und Grundaufbau bestimmen weiter die
  Original-Skripte.
- **Nicht alles steht im Spielstand.** Nach dem Laden sammeln sich die Armeen
  neu, eine Kündigung oder Flucht beginnt von vorn.
- **Mehrspieler:** Alle brauchen genau dieselbe `dmcr.exe`. Menschen können sich
  untereinander nur vor dem Spiel verbünden.
- **Aufzeichnungen** des Originals laufen mit dieser Version nicht richtig ab.
