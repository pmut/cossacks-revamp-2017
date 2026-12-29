# Cossacks: Back to War 1.42 – bessere Computergegner

*[English version](README.md)*

Ein Fork von [ereb-thanatos/cossacks-revamp-2017](https://github.com/ereb-thanatos/cossacks-revamp-2017),
der die Computerspieler auf Zufallskarten zu ernsthaften Gegnern macht. Es ist
ein Patch für das Original 1.42: **Eine Datei wird ersetzt, `dmcr.exe`.**

**[Neueste Version herunterladen](https://github.com/pmut/cossacks-revamp-2017/releases)**
· **[Installation](docs/INSTALLATION.md)** · **[Handbuch](docs/HANDBUCH.md)**
· **[KI-Berater einrichten](#freiwillig-ein-sprachmodell-als-berater)**

## Kurz gesagt

| Original | Dieser Fork |
|---|---|
| Truppen laufen einzeln in den Tod. | Ein **General** plant die Angriffe: sammeln, Ziel wählen, zuschlagen, zurückziehen, lernen. |
| Auf Inselkarten passiert wenig, Schiffe verkeilen sich. | Gemeinsame Landungen mit Geleitschutz, **Schiffe bleiben nicht mehr stecken**. |
| Der Computer hortet Rohstoffe. | Er baut und bildet an vielen Stellen zugleich aus. |
| Türme halten fast alles auf. | Er bringt Mörser mit und belagert. |
| Eine überrannte Stadt ist das Ende. | Er flieht und gründet eine neue. |
| Angriffe ohne Rhythmus, feste Teams. | Große Wellen mit Pausen, Bündnisse im laufenden Spiel. |

## Alle Verbesserungen

Wenn nicht anders angegeben, gelten sie auf Zufallskarten.

### Der General: geplante Angriffe

- Sammelt neue Truppen aller Arten zu **gemischten Armeen**
- Schätzt den Gegner ein: Truppen, Türme, lohnende Ziele, Entfernung
- Greift nur mit Übermacht an und bevorzugt schwach bewachte Orte
- **Zieht sich zurück**, wenn ein Gefecht verloren ist, und merkt sich den Ort
- Schickt keine zweite Armee zum selben Ziel, solange die erste unterwegs ist
- Marschiert geordnet: Pikeniere vorn, Schützen dahinter, Geschütze hinten, Kavallerie an den Flügeln
- Wählt im Gefecht passende Ziele, etwa Kavallerie gegen Geschütze
- Bildet aus, was fehlt und was gegen deine Armee wirkt
- Holt die nächsten Armeen zu Hilfe, wenn das eigene Land angegriffen wird
- Kavallerie-Überfälle während der ganzen Partie

### Stützpunkte und Belagerung

- Errichtet **vor deiner Stadt einen Stützpunkt** mit Türmen, Stall, Artilleriedepot und Kaserne
- Bildet gleich dort aus und rüstet seine Türme sofort auf
- Baut mehreres parallel; Bauern stehen nicht mehr untätig an Baustellen
- Produziert **Mörser, Haubitzen und Kanonen** passend zur Armeegröße
- Armeen mit Geschützen bleiben auf Abstand und beschießen Türme, bevor sie stürmen

### See und Inseln

- **Schiffe bleiben nicht mehr stecken:** Schiffe des Computers gleiten an eigenen und verbündeten vorbei
- Baut von sich aus Häfen, Fähren und Kriegsschiffe, wenn kein Gegner zu Fuß erreichbar ist
- Bis zu 14 Fähren laden und landen gemeinsam, mit Bauern an Bord, und holen in derselben Welle Nachschub
- Geschwader, die nicht vorankommen, bekommen neue Befehle
- Kriegsschiffe fahren voraus, in Flotten statt einzeln
- Fähren suchen einen anderen Strand, wenn einer versperrt ist
- Verteidigt die Küste mit Türmen und Schiffen und erforscht Fregatten und Linienschiffe

### Wirtschaft

- Jeder Bauer hat Arbeit; neue Lager entstehen dort, wo es noch Holz und Stein gibt
- Bis zu acht Baustellen gleichzeitig, Häuser zusätzlich
- Jede freie Kaserne, jeder Stall und jedes Rathaus bekommt einen Auftrag, auch in einer neu gegründeten Stadt
- Tauscht Überschüsse am Markt, bei Goldmangel auch zu schlechten Kursen, und hilft Verbündeten mit Rohstoffen
- Schützt Häfen, Minen und Rathaus mit Türmen und rüstet sie auf

### Spielverlauf

- **Wellen mit Pausen:** 15 Minuten Ruhe für Menschen nach einem großen Angriff, einstellbar; Computer kämpfen untereinander weiter
- **Einstellbare Stärke:** ein Regler im Spiel (Taste `Y`), dazu eine Anpassung an dich: schwächer, wenn du weit zurückliegst, stärker, wenn du weit voraus bist
- **Flucht und Neugründung**, wenn die Stadt nicht zu halten ist, notfalls per Fähre
- **Bündnisse** mit Computerspielern im laufenden Spiel, gegen Gold oder andere Rohstoffe (Taste `L`), nur bei gewahrtem Gleichgewicht; eine Übersicht zeigt, wer mit wem verbündet ist, und auf einen **Hilferuf** schicken Verbündete Soldaten
- Schwache Computerspieler verbünden sich gegen einen deutlich stärkeren

### Fehlerkorrekturen und Bedienung

- Gefahrenprüfung, Überfälle und Armeestärke funktionieren wieder; Türme und Überfälle richten sich gegen die echten Feinde (auch in Missionen)
- Absturz auf großen Karten behoben: Bei mehr als 65.536 Bäumen und Steinen geriet beim Setzen eines Gebäudes die Liste durcheinander
- Gefallene Armeen blockieren keine neuen mehr, die untätigen Haufen vor den Kasernen sind weg
- Rohstoffleiste mit Tausenderpunkten (1.234.567), lesbar auch über 100 Millionen
- `ai_general.log` zeigt, was die Computerspieler entscheiden und warum

## Freiwillig: ein Sprachmodell als Berater

Das Spiel kann ein Sprachmodell um Rat fragen: **lokal und kostenlos mit Ollama** oder online
(Claude, Gemini, Grok oder jeder OpenAI-kompatible Server). Alles ist eingebaut, ein weiteres
Programm oder Python ist nicht nötig.

**Einrichten in drei Schritten**

1. [Ollama](https://ollama.com) installieren und ein Modell laden:

   ```
   ollama pull qwen3:14b
   ```

2. Im Spiel **Options → AI Adviser (LLM)…** öffnen, den Anbieter **Ollama (local)** wählen und
   **Test connection** anklicken.
3. `Adviser` auf **On** stellen, **Apply**, und eine Zufallskarte starten.

Eine Zeile unter der Rohstoffleiste zeigt, dass es läuft. Ollama auf einem anderen Rechner,
Online-Anbieter und alle Meldungen erklärt die **[ausführliche Anleitung](docs/LLM-ANBINDUNG.md)**.

**Was er tut (ab 1.42-ai21):** Alle paar Minuten entwirft das Modell für jeden Computerspieler einen
**Feldzugsplan**: welcher Ort als Nächstes angegriffen wird, wer ablenkt, was verstärkt ausgebildet wird und
wem ein Bündnis angeboten wird. Es kennt die Lage und das Ergebnis der letzten Angriffe. Der General
lehnt aussichtslose Pläne ab.

**Was es bringt, ist offen.** Früher durfte das Modell nur vier Regler stellen, und das hat in unseren
Partien wenig ausgemacht. Ob die Pläne mehr bringen, kannst du selbst prüfen: Mit **Compare** bekommt
nur jeder zweite Computerspieler Pläne, und `ai_general.log` vergleicht beide. Seine Stärke verdankt der
Computer dem General, und der arbeitet **ganz ohne Modell**.

## Dokumentation

- **[Handbuch](docs/HANDBUCH.md)**: warum es den Fork gibt, was er ändert, was das für Solospieler heißt
- [Installation](docs/INSTALLATION.md): einspielen, zurück zum Original, selbst bauen
- [Der General](docs/GENERAL.md): die Regeln der Computerspieler im Einzelnen
- [Technische Änderungen](docs/KI-VERBESSERUNGEN.md): Fehlerkorrekturen und Aufbau
- **[Sprachmodell anbinden](docs/LLM-ANBINDUNG.md)**: Ollama oder ein Online-Anbieter, Schritt für Schritt
- [Beschreibung des Originalprojekts](docs/ORIGINAL-README.md) (Englisch, Russisch)

## Stand

In Entwicklung. Die Versionen werden automatisch gebaut und in echten Partien
ausprobiert, vor allem auf Inselkarten gegen zwei „sehr schwere“ Gegner. Die
jüngsten Funktionen sind oft noch kaum erprobt; deshalb sind alle Versionen als
Vorabversion gekennzeichnet.

Missionen und Kampagnen behalten bis auf Fehlerkorrekturen das alte Verhalten.
