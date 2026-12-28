# Cossacks: Back to War 1.42 – bessere Computergegner

Ein Fork von [ereb-thanatos/cossacks-revamp-2017](https://github.com/ereb-thanatos/cossacks-revamp-2017),
der die Computerspieler auf Zufallskarten zu ernsthaften Gegnern macht. Es ist
ein Patch für das Original 1.42: **Eine Datei wird ersetzt, `dmcr.exe`.**

**[Neueste Version herunterladen](https://github.com/pmut/cossacks-revamp-2017/releases)**
· **[Handbuch](docs/HANDBUCH.md)** · **[Installation](docs/INSTALLATION.md)**

## Was ist anders?

| Original | Dieser Fork |
|---|---|
| Der Computer hortet Rohstoffe und baut nur wenig gleichzeitig. | Er baut und bildet an vielen Stellen zugleich aus und handelt am Markt. |
| Truppen laufen einzeln, nach Art getrennt, in den Tod. | Ein „General“ sammelt gemischte Armeen, wählt Ziele, zieht sich zurück und merkt sich Niederlagen. |
| Auf Inselkarten passiert wenig. | Er landet mit Fähren und Kriegsschiffen und errichtet vor deiner Stadt einen Stützpunkt. |
| Türme halten fast alles auf. | Er bringt Mörser, Haubitzen und Kanonen mit und belagert. |
| Eine überrannte Stadt ist das Ende. | Er flieht mit Bauern und gründet woanders neu. |
| Angriffe kommen ohne Rhythmus. | Große Wellen, dazwischen 15 Minuten Pause für dich. |
| Teams stehen vor dem Spiel fest. | Bündnisse mit Computerspielern im laufenden Spiel (Taste `L`). |
| – | Auf Wunsch berät ein Sprachmodell die Computerspieler. **Alles funktioniert auch ohne.** |

Missionen und Kampagnen behalten bis auf Fehlerkorrekturen das alte Verhalten.

## Dokumentation

- **[Handbuch](docs/HANDBUCH.md)**: warum es den Fork gibt, was er ändert, was das für Solospieler heißt
- [Installation](docs/INSTALLATION.md): einspielen, zurück zum Original, selbst bauen
- [Der General](docs/GENERAL.md): die Regeln der Computerspieler im Einzelnen
- [Technische Änderungen](docs/KI-VERBESSERUNGEN.md): Fehlerkorrekturen und Aufbau
- [Sprachmodell anbinden](docs/LLM-ANBINDUNG.md): Ollama oder ein Online-Anbieter
- [Beschreibung des Originalprojekts](docs/ORIGINAL-README.md) (Englisch, Russisch)

## Stand

In Entwicklung. Die Versionen werden automatisch gebaut und in echten Partien
ausprobiert, vor allem auf Inselkarten gegen zwei „sehr schwere“ Gegner. Die
jüngsten Funktionen sind oft noch kaum erprobt; deshalb sind alle Versionen als
Vorabversion gekennzeichnet.

## In English

A patch for the original 1.42 release that replaces `dmcr.exe`. On random maps,
computer players now lead mixed armies, land from the sea, build forward bases,
use artillery, flee and rebuild, attack in waves with pauses in between, and can
become your allies during the game (key `L`). An optional language model can
advise them. [Downloads](https://github.com/pmut/cossacks-revamp-2017/releases);
the documentation is in German, the
[original README](docs/ORIGINAL-README.md) in English and Russian.
