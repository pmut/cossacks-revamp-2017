# Der General: militärische Führung der Computerspieler

*[English version](en/GENERAL.md)*

Ab 1.42-ai11 führt auf Zufallskarten ein „General“ die Truppen jedes
Computerspielers. Vorher lief jede Armee, meist nach Truppenart getrennt, zum
nächsten Feind, und niemand merkte sich, wo die letzte gestorben war.

Der General arbeitet **ohne LLM**. Missionen und Kampagnen behalten die alte
Logik.

> **Stand:** Die Entscheidungen sind mit nachgestellten Gefechten geprüft
> (`tools/general_core_test.cpp`, läuft bei jedem Build) und in einzelnen echten
> Partien ausprobiert. Einstieg für Spieler: [Handbuch](HANDBUCH.md).

## Was er tut

- **Lagebild** (alle 64 Spieltakte): Wo stehen feindliche Truppen, Türme und
  lohnende Ziele? Er bewertet Einheiten nach Art und Lebenspunkten. Die
  Kampfwerte der Spieldaten sind dafür unbrauchbar: Eine Kanone zählt dort so
  viel wie ein Bauer.
- **Sammeln:** Neue Truppen aller Arten gehen zu einem Sammelpunkt vor der
  Stadt und werden dort zu einer Armee.
- **Angriff:** Erst ab 40 Mann (im Lauf der Partie bis 120) und nur, wenn die
  Armee dem Ziel überlegen ist. Er wägt Wert, Verteidigung und Entfernung ab,
  nimmt also eher die schwach bewachte Mine als die befestigte Stadt. Wartet
  er lange, begnügt er sich mit weniger Übermacht.
- **Keine Kolonnen hintereinander:** Zum selben Ziel geht keine zweite Armee,
  solange die erste unterwegs ist. Eine zweite Front braucht anderthalbmal so
  viele Truppen.
- **Marschordnung:** Pikeniere vorn, Schützen dahinter, Geschütze hinten,
  Kavallerie an den Flügeln.
- **Im Gefecht:** Kavallerie bevorzugt Geschütze und Schützen und meidet
  Pikeniere, Schützen bevorzugen Kavallerie. Bauern und Gebäude kommen
  zuletzt.
- **Abbruch:** Ist der Feind vor Ort deutlich stärker, zieht sich die Armee
  zurück. Der Ort bleibt im Gedächtnis: Der nächste Angriff dort braucht
  entsprechend mehr Truppen oder geht woanders hin. Die Erinnerung verblasst.
- **Verteidigung:** Die nächsten Armeen laufen dorthin, wo der Feind steht,
  bis sie ihm klar überlegen sind. Angreifer kommen nur zurück, wenn es daheim
  nicht reicht.
- **Truppenmix:** Zu viele gleiche Einheiten werden nicht weiter ausgebildet,
  solange eine fehlende Art baubar ist. Der Mix richtet sich nach dem Gegner:
  gegen Reiter mehr Schützen, gegen Schützen mehr schwere Kavallerie.
- **Überfälle** leichter Kavallerie gibt es während der ganzen Partie, mit
  Pausen dazwischen.

Auf „Leicht“ greift er früher und mit weniger Übermacht an, lernt nicht aus
Niederlagen und achtet nicht auf den Mix.

## Inselkarten (ab 1.42-ai12)

Ist kein Gegner zu Fuß erreichbar, bereitet der General eine Landung vor:

1. Er baut, was ein Hafen voraussetzt (Markt), dann den Hafen, dann Schmiede
   und Artilleriedepot für die Fähren.
2. Je nach Heeresgröße entstehen drei bis acht Fähren, dazu Kriegsschiffe. Auf den
   beiden höchsten Stufen sind es bis zu 14 (ab 1.42-ai22).
3. Ab 60 wartenden Soldaten (im Lauf der Partie bis 120) beginnt die
   Einschiffung. Alle Fähren laden gleichzeitig und gemischt.
4. Sie fahren gemeinsam zu einem Strand mit schwacher Verteidigung und
   lohnenden Zielen dahinter. Dort entsteht der Stützpunkt (nächster
   Abschnitt), die Fähren holen Nachschub.

Wird die eigene Stadt ernsthaft angegriffen, unterbricht er die Einschiffung.
Ist die feindliche Flotte weit überlegen, warten beladene Fähren eine Weile
auf die eigenen Kriegsschiffe.

## Stützpunkt vor dem Gegner (ab 1.42-ai14)

Statt Trupp für Trupp quer über die Karte zu schicken, setzt sich der General
vor dem Gegner fest und greift von dort an:

1. **Platz wählen:** auf dem Landweg die letzte sichere Stelle vor der
   feindlichen Stadt, auf Inselkarten ein Strand mit Raum dahinter. Orte, an
   denen er geschlagen wurde, meidet er eine Zeit lang.
2. **Gemeinsam hin:** Mehrere Fähren fahren zugleich.
   Fregatten und Linienschiffe fahren voraus und warten neben dem Strand. Alle Fähren landen am selben Ort.
   Zu Lande marschiert die Hauptarmee zuerst.
3. **Bauen:** Bis zu 20 Bauern kommen mit und fangen an, sobald die ersten an
   Land sind; auf verspätete Fähren wartet niemand (ab 1.42-ai15). Zwei von
   drei Bauern bauen Türme, der dritte gleichzeitig einen Stall. Danach folgen
   Artilleriedepot (ab 1.42-ai17 vor der Kaserne), Kaserne und weitere Türme. An jeder Baustelle arbeiten
   höchstens etwa sieben, die übrigen beginnen die nächste. Geht es irgendwo
   nicht voran, obwohl Bauern dort stehen, bekommen sie neue Befehle (ab
   1.42-ai16). Fertige Türme werden sofort
   ausgebaut, unter Beschuss immer nur einer, damit die anderen weiterfeuern.
4. **Dort ausbilden:** Ställe und Kasernen am Stützpunkt haben Vorrang bei Geld und
   Wohnraum. Neue Soldaten sammeln sich gleich dort.
5. **Angreifen:** erst wenn ein Turm und ein Stall oder eine Kaserne stehen und die Übermacht reicht.
   Geschlagene Truppen ziehen sich zum Stützpunkt zurück. Ab 1.42-ai22 bricht ein großer
   Angriff nicht mehr ab, nur weil ein paar Reiter am Stützpunkt auftauchen, und
   verstreute Verteidiger schließen sich zu einer Armee zusammen.
6. **Vorrücken:** Ist rundherum nichts mehr zu holen, zieht der Stützpunkt
   weiter.

Ziele in der Nähe der eigenen Stadt greift er weiter direkt an. Auf „Leicht“
gibt es keinen Stützpunkt.

## Wellen und Pausen (ab 1.42-ai18)

Damit neben der Abwehr Zeit zum Spielen bleibt, greifen die Computerspieler
Menschen in Wellen an. Die Pause gilt für alle gemeinsam.

- **Welle:** Sie beginnt mit dem ersten Angriff auf einen Menschen und endet,
  wenn eine Minute lang niemand mehr angreift und insgesamt mindestens 150 Mann
  beteiligt waren, spätestens nach 6 Minuten. Ab 1.42-ai22 zählen Truppen auf See und am
  Stützpunkt vor einem Menschen mit: Die Fähren bringen in derselben Welle Nachschub.
  Ab 1.42-ai24 beginnen die 6 Minuten erst, wenn jemand an Land ist.
- **Überfahrt (ab 1.42-ai24):** Ein Landeplatz wird nicht mehr aufgegeben, solange Truppen dafür an Bord
  sind (höchstens etwa 9 Minuten, Pausen nicht mitgezählt). Vorher verfiel er oft kurz vor der Ankunft.
  Beherrscht der Feind die See, gehen seltener Truppen an Bord.
- **Pause:** 15 Minuten. Die Armeen ziehen sich zurück, Landungen und Überfälle
  ruhen, die Flotte fährt heim. Die Computerspieler bauen, forschen und sammeln
  Truppen. Wer ihnen zu nahe kommt, wird weiterhin bekämpft.
- **Danach:** Zwei Minuten vor dem Ende gehen Truppen an Bord und die
  Kriegsschiffe laufen aus. Fähren warten aufeinander, damit die Welle groß ist.
- **Laden:** Nach dem Laden eines Spielstands sind es zunächst 5 Minuten.

Gezählt werden Spieltakte (3500 je Minute). Bei anderer Spielgeschwindigkeit
dauert es entsprechend länger oder kürzer. Gegen andere Computerspieler
kämpfen die Armeen auf dem Landweg auch in der Pause weiter. Die Länge lässt sich im Einzelspieler ändern: Datei
`ai_general.cfg` im Spielordner mit der Zeile `pause=20` (Minuten, 0 = aus).

## Stärke und Anpassung (ab 1.42-ai23)

Taste `Y` oder „Computer strength“ im Menü oben in der Bildmitte.

- **Regler:** 50 bis 150 %, gilt für alle Computerspieler.
- **Anpassung an die Menschen** (eingeschaltet): Etwa alle 9 Sekunden wird die eigene Seite mit
  der stärksten feindlichen Seite verglichen, zu der ein Mensch gehört: Soldaten, Schiffe,
  Türme, Bauern, Gebäude und etwas Gold. Hat der Mensch weniger als 80 %, hält sich der
  Computer zurück, bis auf 40 % des Reglers. Hat er mehr als 120 %, steigt die Stärke auf
  höchstens 130 %. Sie ändert sich langsam, höchstens um etwa 7 Punkte je Minute.
- Computerspieler ohne menschliche Gegner werden nicht angepasst.

| Was sich ändert | schwächer | stärker |
|---|---|---|
| Ausbildungszeit aller Einheiten | länger | kürzer |
| Bauern, höchstens | weniger (mindestens 60) | mehr (bis 400) |
| Fähren, höchstens | weniger (mindestens 3) | mehr (bis 14) |
| Pause zwischen den Wellen | bis doppelt so lang | bis auf 65 % verkürzt |
| Armee | begrenzt im Verhältnis zum stärksten Gegner, bei 50 % auf rund 70 % | unbegrenzt |

Rund 150 Mann sind immer erlaubt, und wird seine Stadt angegriffen, gilt die Armeegrenze nicht.
Planung und Taktik bleiben gleich. Zusammen ergibt sich ein Wert zwischen 30 und 160 %.
Über 100 % bildet der Computer schneller aus als ein Mensch auf gleicher Stufe. Das ist der einzige
echte Vorteil, den er bekommt.

## Pausen, Fähren und Flotte (ab 1.42-ai26)

- **Pause nur für Menschen:** In der Pause zwischen den Wellen landen Computerspieler weiter bei anderen
  Computerspielern. Danach bevorzugen sie Menschen als Landeziel.
- **Eigene Insel zählt nicht als Welle:** Wer nur ein feindliches Gebäude oder einen Brückenkopf auf der
  eigenen Insel beseitigt, verbraucht damit keine Angriffswelle und stellt die Landungen nicht ein.
- **Geleitschutz:** Die Wartezeit im Hafen während der Pause zählt nicht mehr. Die Fähren warten danach auf
  ihre Kriegsschiffe und fahren nicht einzeln los.
- **Fähren:** Volle Fähren, die vom Anleger abgedrängt wurden, legen trotzdem ab. Wer nach 14.000 Ticks
  (rund 4 Minuten) keinen Landeplatz findet, bringt seine Leute nach Hause. Im Protokoll steht `ferries:`.

## Bündnisse (ab 1.42-ai20)

Taste `L` oder „Alliances“ im Menü oben in der Bildmitte öffnet das Fenster
(nur Zufallskarten, nicht in Missionen).

- **Angebot:** Computerspieler und Rohstoff wählen, „Form alliance“. Bezahlt
  wird sofort, der Partner bekommt alles. Der Preis steigt mit seiner Stärke
  und beträgt zusätzlich ein Zehntel des eigenen Vorrats an diesem Rohstoff.
- **Gleichgewicht:** Er lehnt ab, wenn das Bündnis mehr als 1,6-mal so stark
  wäre wie der stärkste verbleibende Gegner oder gar kein Gegner übrig bliebe.
  Es zählen Soldaten, Schiffe, Türme, Bauern, Gebäude und etwas Gold.
- **Kündigung:** „End alliance“, wirksam nach einer Minute. Danach nimmt er 15
  Minuten lang kein Angebot an. Seiten wechselt niemand öfter als alle 5 Minuten.
- **Computer untereinander:** Ist jemand 3 Minuten lang deutlich stärker als
  zwei verfeindete Computerspieler, verbünden sie sich, unter derselben Grenze
  und nicht in den ersten 12 Minuten. Abschaltbar im Einzelspieler mit
  `unite=0` in `ai_general.cfg`.

**Übersicht und Hilferuf (ab 1.42-ai25):** Das Fenster zeigt jede Nation mit Farbe, Verhältnis zu dir,
ihren Verbündeten und ihrer Stärke. „Call for help“ ruft alle verbündeten Computerspieler:

- **Ziel** ist das Gebäude des Rufers mit den stärksten Feinden in der Nähe, sonst die Mitte seiner Stadt.
- **Zu Fuß** marschieren die Armeen los, die zu Hause warten. Sie schützen die fremden Gebäude wie eigene
  und gehen heim, wenn es dort 3 Minuten ruhig war, spätestens nach 20 Minuten.
- **Über See** gilt der Ruf vor eigenen Landungen und auch in der Pause zwischen den Wellen. Die Fähren
  warten höchstens kurz aufeinander, die Kriegsschiffe fahren mit. Die Gelandeten bleiben als Besatzung,
  solange das Bündnis besteht. Endet es, stehen sie als Feinde da.
- **Umfang:** etwa das Anderthalbfache der Angreifer, 80 bis 400 Mann. Wer gerade niemanden hat, schickt
  6 Minuten lang nach. Wer selbst bedroht ist, behält seine Truppen.
- Ein neuer Ruf ist nach einer Minute möglich, in der Friedenszeit gar nicht. Nach dem Laden eines
  Spielstands muss neu gerufen werden. Im Protokoll steht `help:`.

Verbündete greifen einander nicht an, Computer schicken Rohstoffe, und sie
gewinnen gemeinsam. Ab 1.42-ai24 plant nach einer Änderung nur neu, wer daran beteiligt ist; Wellen und
Pausen laufen weiter. Bündnisse bleiben im Spielstand erhalten, eine laufende Kündigung
nicht. Menschen untereinander können sich nur vor dem Spiel zusammentun.

## Artillerie und Belagerung (ab 1.42-ai17)

- **Depots:** Ab 60 Bauern und 40 Soldaten baut er ein Artilleriedepot, später
  ein zweites, dazu eines am Stützpunkt.
- **Geschütze:** Freie Depots gießen, was fehlt: etwa einen Mörser je 18
  Soldaten (höchstens 30), dazu je bis zu zehn Haubitzen und Kanonen. Kanonen
  nur, wenn genug Gold für ihren Unterhalt da ist. Ab 1.42-ai24 blockiert Forschung die Depots nicht
  mehr: Solange Mörser fehlen, wird abwechselnd gegossen und geforscht, auch wenn die Armee groß genug ist.
- **Belagerung:** Hat eine Armee mindestens drei Geschütze dabei, hält sie vor
  Türmen und Gebäuden Abstand, solange die Geschütze schießen, höchstens 3000
  Takte. Danach stürmt sie.

Ist Artillerie in den Spieloptionen abgeschaltet, entfällt das.

## Flucht und Neugründung (ab 1.42-ai17)

- **Wann:** wenn kein Rathaus mehr steht oder der Feind in der Stadt 2000 Takte
  lang mehr als doppelt so stark ist wie alle Soldaten und Türme dort.
- **Wohin:** an einen Ort weit weg vom Feind, möglichst mit Wald und Stein. Ist
  die eigene Insel nicht sicher, geht es per Fähre an eine andere Küste.
- **Wer:** bis zu 60 Bauern, auch die aus den Minen. Auf dem Landweg decken die
  Truppen sie, statt einzeln in die verlorene Stadt zu laufen.
- **Danach:** Sie bauen ein Rathaus. Sobald es steht, ist es der neue
  Mittelpunkt, und die Wirtschaft beginnt dort von vorn.
- **Abbruch:** Wird der Angriff vorher abgewehrt, kehren sie zurück.

## Türme und Flotte (ab 1.42-ai13)

- **Türme:** Er baut sie dort, wo sie am nötigsten sind: an Hafen, Rathaus und
  Minen, zuerst auf der Seite, vor der feindliche Schiffe liegen. Bei Gefahr
  bis zu 13, sonst bis zu 9; die am Stützpunkt zählen extra. Jeder
  Turm wird danach auf schnelleres Feuer ausgebaut.
- **Forschung:** Fregatten, Linienschiffe und schnellerer Schiffbau werden
  gezielt erforscht, sobald ein Hafen steht.
- **Schiffe:** Freie Häfen bauen zuerst zwei Fähren, dann Kriegsschiffe, dann
  weitere Fähren. Wird die Küste blockiert, kommen Kriegsschiffe zuerst. Die
  Flotte wächst mit der des Gegners.
- **Kein Verkeilen (ab 1.42-ai15):** Kommt ein Schiff der KI ein bis zwei
  Sekunden lang nicht voran, gleitet es an eigenen und verbündeten Schiffen vorbei.
  Feindliche Schiffe versperren weiterhin den Weg. Für Schiffe menschlicher
  Spieler ändert sich nichts.
- **Kein Stillstand (ab 1.42-ai22):** Kommt ein Geschwader etwa 35 Sekunden lang nicht ans
  Ziel, bekommt es neue Befehle. Neue Schiffe, die im Dock ohne Befehl lagen, laufen aus.

Auf „Leicht“ gilt das nicht; dort bleibt es bei der einfacheren Küstenabwehr.

## Wirtschaft: alles gleichzeitig (ab 1.42-ai12)

- **Bauern:** Wer keine Arbeit hat, bekommt binnen Sekunden welche, auch wenn
  das Feld nicht reif, der Wald abgeholzt oder die Mine voll ist. Fehlen Bäume
  oder Steine am Lager, entsteht ein neues Lager dort, wo es noch welche gibt.
- **Baustellen:** Bis zu acht gleichzeitig (eine je 15 Bauern), Häuser
  zusätzlich. Eine erfolglose Platzsuche hält nichts anderes mehr auf.
- **Ausbildung:** Jede freie Kaserne, jeder Stall und jedes Rathaus bekommt
  einen Auftrag, bei voller Schatzkammer auch in einer neuen Stadt mit wenigen Bauern (ab
  1.42-ai22). Sind alle ausgelastet und die Lager voll, kommt ein weiteres
  Gebäude dazu.
- **Handel (ab 1.42-ai24):** Zahlt der Markt für einen Rohstoff kaum noch etwas, verkauft er den
  nächsten; sehr große Vorräte auch zu schlechten Kursen, wenn etwa Gold fehlt.
- **Sparen:** Ist die Armee dem stärksten Gegner deutlich überlegen, gibt er
  weniger für Soldaten aus, damit Forschung und 18. Jahrhundert bezahlbar
  bleiben.

Auf „Leicht“ entfällt der Ausbau der Ausbildung.

## Mit LLM

Ist der KI-Berater eingeschaltet, entwirft das Modell alle paar Minuten einen Feldzugsplan: nächstes Ziel,
Hauptangriff oder Ablenkung, Schwerpunkt der Ausbildung, möglicher Bündnispartner (ab 1.42-ai21). Der
General bevorzugt das geplante Ziel, greift aber weiter nur mit genug Übermacht an. Nach zwei Niederlagen
dort verwirft er den Plan. Einzelheiten: [LLM-ANBINDUNG.md](LLM-ANBINDUNG.md).

## Protokoll

Der General schreibt seine Entscheidungen nach `ai_general.log` im
Spielordner:

```
   7680 nation 1: army 3 (1240) attacks 62,18, defence 480
   9984 nation 1: army 3 (610) breaks off at 62,18, enemy strength 1450
```

In Klammern steht die Stärke, danach der Ort in Kartenfeldern zu 256 Pixeln.
Alle 1500 Takte folgt eine Übersicht mit Truppen, Mix und Wirtschaft (Bauern
ohne Arbeit, Baustellen, untätige Kasernen, Vorräte) und Flotte (`navy:`,
Schiffe, Forschung, Türme; `fleet:`, größtes Geschwader mit Ort und Ziel), Artillerie (`guns:`, vorhanden und gewünscht) und zum Stützpunkt (`base:`), in Not auch zur Stadt (`town:`), dazu
Beginn und Ende der Wellen (`waves:`), der Plan des Beraters (`plan:`) und der Vergleich mit und ohne ihn
(`compare:`). Die Datei darf
jederzeit gelöscht werden.

## Alte und neue Logik vergleichen

Eine Datei `ai_general.cfg` im Spielordner mit der Zeile

```
old=2
```

gibt Nation 2 die alte Armeelogik, mehrere durch Komma getrennt. So spielen
beide in derselben Partie. Gilt nur im Einzelspieler.

## Grenzen

- Kriegsschiffe folgen der alten Logik, solange keine Landung läuft.
- Was sonst gebaut und erforscht wird, bestimmen weiter die Volk-Skripte.
- Nach dem Laden eines Spielstands sammeln sich alle Armeen zuerst neu.
