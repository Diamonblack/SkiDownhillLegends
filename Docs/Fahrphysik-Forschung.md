# Was macht eine schnelle Abfahrt erlernbar?

**Ski Downhill Legends · Bormio, Stelvio · Modern SC7 · Geometrie geo1 · 19. Dezember 2026**

[Umsetzung und Messungen mit SC8](Modern-Fahrphysik.md) · [Historische SC7-Fahrtests](Modern-Fahrphysik-SC7.md) · [Spielertest](SC8-Spielertest.html) · [Zeitgewinne mit SC7 im Bild](SC7-Timing.png)

Die folgenden Ergebnisse und Empfehlungen dokumentieren den Forschungsstand vor SC8. Das [Messprogramm](../Tools/SkillStudy.cpp) schreibt inzwischen eigene SC8-Dateien. Die Werte der beiden Versionen gehören zu getrennten Wertungen.

## Empfehlung für die nächste Version

Zuerst die Eingaben unabhängig von der Bildrate den richtigen Physikschritten zuordnen. Danach dem Fahrer zeigen, wie sich eine Entscheidung über die nächsten beiden Tore auszahlt. Die größte offene Frage bei den Kräften ist, wie viel Kantengriff man mit kurzem Aufrichten zurückgewinnen kann, bevor die offene Haltung zu viel Tempo kostet.

Ein Beispiel aus der Simulation zeigt, warum sich das lohnt. Der Testfahrer löste die Hocke für eine Zehntelsekunde. Er lag an Tor 12 um **3,1 ms zurück**, an Tor 14 um **25,3 ms vorn** und gewann im Ziel **53,4 ms**. Wer nur das nächste Tor betrachtet, würde die schnellere Technik verwerfen.

## 1 · Was Spieler im Wettkampf lernen können sollen

| Entscheidung | Rückmeldung im Spiel | Woran wir eine Verbesserung erkennen |
|---|---|---|
| Früh aufkanten oder den Ski länger laufen lassen | Sauberer Kantenzug geht bei Überlastung hörbar in Rutschen über. | Eine dosierte Linie erhält Austrittstempo. Nach zu viel Lenkeinschlag lässt sich der Ski durch Lösen wieder fangen. |
| Eng schneiden oder Platz für den Folgeschwung lassen | Die Wiederholung zeigt Zeitdifferenz am Tor, Austrittstempo und die Differenz zwei Tore später. | Unterschiedliche Linien können gewinnen. Ein ausgelassenes Tor bleibt ein Fehler. |
| Tief bleiben oder kurz aufrichten | Der Fahrer spürt über Lenkwirkung und Fahrgeräusch, wie viel Reserve zurückkommt. | Der Vorteil ist an erkennbaren Stellen über mehrere benachbarte Zeitpunkte reproduzierbar. |
| Kuppe drücken oder frei fliegen | Die Haltung zeigt die Entlastung. Nach der Landung sind Aufprall und Tempo nachvollziehbar. | Zu früh und zu spät ergeben verständliche Abstufungen. Dauerhalten bietet keinen pauschalen Vorteil. |
| Den eigenen Rekord angreifen | Eigener Geist und Vergleichslauf sind wählbar. Hilfen zum Lernen lassen sich ausblenden. | Zeitgewinne bleiben auch im späteren Lauf ohne Einblendungen erhalten. |

Das sind **Designziele**. Die folgenden Quellen begründen, warum sie einen Versuch wert sind.

- **Können und eigene Entscheidungen.** In vier Untersuchungen hingen erlebte Kompetenz, Selbstbestimmung und intuitive Steuerung mit dem Spielerleben zusammen. Für die Abfahrt spricht das für eine gemeinsame, vorhersehbare Physik und mehrere fahrbare Linien. [Ryan, Rigby und Przybylski, 2006](https://www.rochester.edu/warner/lida/wp-content/uploads/2022/11/02bfe513dd59366750000000.pdf)
- **Rückmeldung muss zum Ergebnis passen.** Eine Übersicht über mehr als 200 Quellen unterscheidet Bewegungsverhalten, Hervorheben von Ereignissen und Unterstützung bei der Bedienung. In einem vorab registrierten Experiment mit 1.699 Teilnehmenden an einem Action-Rollenspiel half erfolgsabhängiges Feedback, die getestete stärkere Effektmenge wirkte teils gegenteilig. Für Ski ist die Übertragung eine Hypothese. Bei wachsendem Drift sollte sich gezielt das Schneegeräusch ändern. Ein zusätzlicher Kamerastoß bei jedem Lenkimpuls würde den Blick auf das nächste Tor erschweren. [Pichlmair und Johansen, IEEE Transactions on Games](https://pure.itu.dk/ws/portalfiles/portal/91131028/TG3072241.pdf) · [How Does Juicy Game Feedback Motivate?, CHI 2024](https://people.csail.mit.edu/dkao/pdf/3613904.3642656.pdf)
- **Training und dauerhafter Lernerfolg.** In der Forza-Studie mit mehr als 200.000 Spielern und 24 Millionen Rennen wurden einzelne Hilfen sehr unterschiedlich genutzt. Das ist eine Beobachtung. Im kleineren Rennsimulator-Experiment mit 27 Personen schwand der Vorteil der Telemetriehinweise nach dem Abschalten. Daher sollte ein Abnahmelauf ohne Hinweise dazugehören. [Debeauvais et al., FDG 2014](https://www.microsoft.com/en-us/research/wp-content/uploads/2016/02/debeauvais-fdg-2014.pdf) · [Bugeja et al., IEEE VS-Games 2017, Abstract](https://www.um.edu.mt/library/oar/handle/123456789/106531)

## 2 · Wo SC7 noch Spielraum bietet

### Eingaben und faire Zeitmessung

Der [bisherige Test](../Tools/CompetitionChecks.h) zeigt gleiche Zustände und Zielzeiten für identische **100-Hz-Eingabefolgen**. Im [Live-Spiel](../Source/AlpinRacing/AlpinMode.cpp) wird der aktuelle Tastenstand einmal pro Bild abgefragt und für alle fälligen Schritte verwendet. Das kann bei 60 FPS zwei Schritte treffen. Bei 240 FPS gibt es Bilder ohne fälligen Schritt.

Das neue [Experiment](../Saved/Test/Stelvio-geo1-study-input-sc7.csv) setzt denselben einzelnen Tastendruck an 1.000 verschiedenen Startzeitpunkten an. Die Tabelle zeigt, wie häufig Beginn oder Dauer auf dem 100-Hz-Raster von einer zeitgenauen Abtastung am Schrittende abweichen. Ein verschobener Impuls kann trotzdem vollständig erkannt werden.

| Bildrate | 10 ms ganz verpasst | 30 ms zeitlich abweichend | 100 ms zeitlich abweichend | Mit gepufferten Ereigniszeiten, alle drei Dauern |
|---|---:|---:|---:|---:|
| 60 FPS | 400 / 1.000 | 800 / 1.000 | 600 / 1.000 | 0 / 3.000 |
| 144 FPS | 168 / 1.000 | 488 / 1.000 | 500 / 1.000 | 0 / 3.000 |
| 240 FPS | 100 / 1.000 | 240 / 1.000 | 180 / 1.000 | 0 / 3.000 |

**Grenzen.** Die 10 ms sind ein Stresstest. Die 30- und 100-ms-Impulse gingen in keinem Fall vollständig verloren. Die Zeitstempel im Prototyp sind ideal und treffen spätestens im nächsten Bild ein. Die Zahlen beschreiben die Abtastregel bei konstanter Bildrate. Sie sind weder eine Messung am Gerät noch eine Ausfallquote aus echten Rennen. Auch die zeitgestempelte Variante hat hier 10 ms Auflösung.

**Umsetzungsvorschlag.** Drücken und Loslassen mit einer gemeinsamen monotonen Uhr erfassen. Beim Abarbeiten eines Schrittes nur die bis zu dessen Ende eingetroffenen, zeitlich passenden Änderungen übernehmen. Analoge Achsen gesondert untersuchen. Nach Pausen und Fokusverlust keinen alten Lenkeinschlag nachholen. Mit aufgezeichneten Geräteereignissen, variierenden Bildzeiten und einem Ruckler nachprüfen. Die Eingabefolge weiter pro Physikschritt speichern. Vor einer Freigabe müssen Verfügbarkeit und Genauigkeit der Zeitstempel im Unreal-Eingabepfad geklärt sein.

Das [Intel XeSS 2 Whitepaper zu Latenz und Frame Generation](https://www.intel.com/content/www/us/en/developer/articles/technical/xess2-whitepaper.html) und das [NVIDIA Science White Paper, S. 9](https://images.nvidia.com/aem-dam/Solutions/geforce/ada/ada-lovelace-architecture/nvidia-ada-gpu-science.pdf#page=9) erklären die Verarbeitung vom Eingabegerät bis zur Anzeige. Beides sind Herstellerquellen. Ein separater Versuch mit acht erfahrenen Spielern fand bei Zielaufgaben einen klaren Latenzeffekt. Er liefert keine optimale Millisekundengrenze für Abfahrtsspiele. [Spjut et al., SIGGRAPH Asia 2019](https://research.nvidia.com/labs/amri/publication/spjut2019latency/)

### Kante, Hocke und Linie

In einer Untersuchung mit 17 männlichen Riesenslalomfahrern erzielten unterschiedliche Linienstrategien vergleichbare Leistungen. Der Energieverlust über den Abschnitt war aussagekräftig. Das begründet, auch im Abfahrtsspiel mehrere Tore gemeinsam auszuwerten. Die Ergebnisse liefern keine feste Ideallinie für Bormio. [Influence of Line Strategy Between Two Turns on Performance in Giant Slalom](https://www.frontiersin.org/journals/sports-and-active-living/articles/10.3389/fspor.2020.589257/full)

Für den [Stelvio-Vergleich](../Saved/Test/Stelvio-geo1-study-tuck-sc7.csv) starten zwei Fahrer mit identischer Geschwindigkeit, Position, Orientierung und Vorgeschichte. Einer bleibt in der Hocke. Der andere löst sie einmal. Beide lenken nach derselben Regel alle 100 ms und reagieren auf ihre veränderte Fahrspur. Es gibt drei Ausgangslinien, 38 mögliche Zieltore mit zwei Folgetoren und vier Startabstände. Die Startzeit wird auf den vorangehenden Lenkzeitpunkt gelegt. Flugphasen und Startautomatik sind als Beginn ausgeschlossen. Alle 1.752 SC7-Vergleiche waren gültig.

| Hocke gelöst | Am zweiten Folgetor schneller | Zeitgewinn im Median |
|---|---:|---:|
| 100 ms | 84 von 438 | −1,1 ms |
| 200 ms | 17 von 438 | −8,3 ms |
| 400 ms | 0 von 438 | −58,3 ms |
| 600 ms | 0 von 438 | −99,4 ms |

In 1.185 der 1.752 Fälle sank die seitliche Rutschstrecke. Nur 101 Varianten waren am Messpunkt schneller, davon 59 um mehr als eine Millisekunde. **Weniger Drift allein ist als Trainingstipp unzuverlässig.** Diese Serie bewertet einen Testfahrer bei Sonne mit Allroundski und festem Lenkrhythmus. Sie enthält viele einfache Passagen. Bei einem individuellen Fahrfehler kann Aufrichten entscheidend sein, um überhaupt das Tor zu erreichen.

**Gegenprobe mit früherem Kantengriff.** In einem getrennten Prototyp wird der Griff beim Aufrichten früher verfügbar. Zwischen tiefer Hocke und neutraler Haltung ersetzen wir nur bei der Griffkurve den linearen Anteil `u` durch `u · (2 − u)`. Die Endpunkte, Lenkparameter und Luftwiderstandsformel bleiben gleich. Von 1.752 Varianten waren 105 schneller, davon 61 um mehr als eine Millisekunde. Das ist ein geringer Unterschied. Ich würde diese Kurve vorerst nicht für die Wertung übernehmen.

### Wie empfindlich ist eine gute Technik?

Am besten lokalen Ergebnis der direkten Linie wurde der Zeitpunkt in 10-ms-Schritten um bis zu 100 ms verschoben. Dazu kamen drei Haltedauern. Alle [63 Fahrten](../Saved/Test/Stelvio-geo1-study-timing-sc7.csv) erreichten das Ziel fehlerfrei. **60 gewannen bis Tor 14, 56 bis ins Ziel.** Der Median der Zielgewinne betrug 32,7 ms. Der Bereich reicht von 9,1 ms Verlust bis 73,5 ms Gewinn. Die Stelle wurde gezielt nach dem besten lokalen Ergebnis ausgesucht. Diese Trefferquote gilt nur für deren Umgebung.

![Zeitgewinn an Tor 14 und im Ziel bei drei Haltedauern und 21 Startzeitpunkten](SC7-Timing.png)

Die Referenz ist die **direkte Linie ohne Sprungdrücken** in 95,638055 s. Die Gewinne dürfen nicht zur schnellsten bisherigen Fahrt mit vier gedrückten Sprüngen addiert werden. Kleine Abweichungen verändern spätere Lenkentscheidungen. Die Grafik zeigt den Effekt der gesamten Folgefahrt.

### Luft, Schnee und Sprünge

| Messung ab Ende der Startautomatik | Luftanteil am Nettoenergieverlust | Zeit am Boden mit mindestens 95 % Kantenauslastung, relativ zur Bodenzeit |
|---|---:|---:|
| Spätes Einlenken | 79,3 % | 20,5 % |
| Früh durch die Tormitten | 79,7 % | 16,4 % |
| Direkte Linie | 80,6 % | 10,4 % |
| Direkte Linie mit Sprungdrücken | 80,5 % | 11,1 % |

Die [Energiebilanz](../Saved/Test/Stelvio-geo1-study-energy-sc7.csv) summiert die spezifische kinetische Energie, die der Luftwiderstandsschritt entzieht. Bezugsgröße ist die Änderung von `g · Höhe + v² / 2` zwischen Sekunde 3 und Ziel. Der Rest enthält auch Landungen und numerische Effekte. Eine Weltcup-Untersuchung mit Vorläufern ermittelte für die Abfahrt im Median 51 % Luft- und 49 % Ski-Schnee-Anteil an den dort betrachteten Verlusten. Messverfahren, Fahrhaltungen, Kurse und Aggregation unterscheiden sich. **51 % ist kein Sollwert für diese Strecke.** Der hohe Luftanteil der vier fast durchgehend geduckten Spielfahrten ist Anlass für weitere Tests. [Gilgien et al., 2018, Tabelle 5](https://www.frontiersin.org/journals/physiology/articles/10.3389/fphys.2018.00145/full)

Drei physikalische Ansätze verdienen getrennte Versuche.

1. **Beine und Oberkörper getrennt bewegen.** Windkanalversuche zeigen, dass sowohl Rumpf- als auch Oberschenkelwinkel zählen. Bei zwei untersuchten Athleten änderte sich die Widerstandsfläche je nach Armstellung besonders stark im Flug. In SC7 hängen Griff und Luftfläche teilweise von derselben Haltung ab. Als Versuch die Beine beim Lösen schneller strecken, den Oberkörper zunächst tief lassen und die sichtbare Pose aus denselben Zuständen ableiten. Die Dauer und Stärke anhand von Kurvenausgang und Ausrolltests abstimmen. [Hockposition, Journal of Biomechanics 2021](https://pubmed.ncbi.nlm.nih.gov/33684652/) · [Armhaltung, Sports Engineering 2022](https://link.springer.com/article/10.1007/s12283-022-00385-2)
2. **Schnee und Kurvenkraft getrennt kalibrieren.** In SC7 steigt der Grundgleitverlust bei gleicher Last linear mit der Geschwindigkeit. Reibungsversuche zeigen Abhängigkeiten von Schnee, Geschwindigkeit und Skieigenschaften. Erst auf geraden Abschnitten Ausrollkurven für die vorhandenen Schneezustände vergleichen, dann definierte Bögen bei gleichem Eintrittstempo. Eine neue Kurve muss die Reihenfolge der Ski nachvollziehbar machen und bei identischer Schneevariante reproduzierbar bleiben. [Skireibungsmessungen im Labor](https://link.springer.com/article/10.1007/s11249-016-0719-2) · [Feld- und Laboruntersuchungen am KIT](https://publikationen.bibliothek.kit.edu/en/1000172164)
3. **Sprungdrücken an Gelände und Haltung koppeln.** SC7 hat bereits eine begrenzte Abfederung und berücksichtigt die Geschwindigkeit senkrecht zur Landung. Zusätzlich einen zeitlich begrenzten Bewegungsweg der Beine mit Anspannung und Erholung testen. Auftrieb und Nickmoment nur in einem getrennten Versuch ergänzen. Bei allen vier Kuppen Flugweite, Aufprall, Zeit 50 m nach der Referenzlandung und Folgekurve messen. Die Literatur liefert keine optimale Tastendauer. [Messungen an 145 Weltcup- und Trainingsfahrten](https://onlinelibrary.wiley.com/doi/10.1111/sms.12300) · [Windkanalmessungen zu Abfahrtssprüngen](https://re.public.polimi.it/handle/11311/760705)

## 3 · Wie die Entscheidung für den Wettkampf fällt

1. **Eingabepfad zuerst.** Auf 60, 144 und 240 FPS Ereignisse und Physikschritte vergleichen. Zusätzlich Eingabe bis sichtbarer Reaktion messen. Im Messprotokoll Median und 95. Perzentil je Gerät ausweisen. Replays, Torprüfung und Zeitnahme müssen bei gleicher Eingabefolge übereinstimmen.
2. **Wiederholung als Trainer.** Die bestehende Funktion **F** zum größten Zeitverlust um exakte Tordurchgangszeiten, Austrittstempo und zwei Folgetore erweitern. Derzeit verwendet `review` für Tore den ersten Schritt nach der Durchfahrt. Die [neue Messung](../Tools/SkillStudy.cpp) interpoliert die Torlinie. Bei Zeitabständen von wenigen Millisekunden sollte die Anzeige diesen Unterschied berücksichtigen. Das vorhandene [Fahrgeräusch](../Source/AlpinRacing/RaceAudio.cpp) nutzt bereits Druck und Rutschen. Im Hörtest gezielt prüfen, ob der Übergang früh genug erkennbar ist.
3. **Jeweils eine Änderung mit Menschen vergleichen.** Vorgeschlagener Pilotversuch mit erfahrenen und neuen Fahrern getrennt. Nach zwei Eingewöhnungsfahrten fährt jede Person je fünf gewertete Versuche mit beiden Varianten auf gleichem Gerät. Eine Hälfte beginnt mit A, die andere mit B. Wetter, Ski, Strecke und Geist bleiben gleich. Bei einer Lernhilfe folgen pro Variante drei Läufe ohne Hilfe. Fehler und Abbrüche mitprotokollieren.
4. **Erfolg vor dem Test definieren.** Pro Person die Medianzeit gültiger Läufe, die Streuung, den Anteil fehlerfreier Läufe und die freiwillige Entscheidung für einen weiteren Versuch vergleichen. Zusätzlich Kontrollgefühl, erlebtes Können und Spaß direkt nach dem Block erheben. Als kurze Vorlage eignet sich der [miniPXI mit elf Fragen](https://playerexperienceinventory.org/instrument). Wiederholte Einzelwerte zu komplexen Merkmalen vorsichtig deuten. [Validierungsstudie](https://pure.tue.nl/ws/portalfiles/portal/317193176/3549507.pdf) · [Untersuchung zur Wiederholbarkeit](https://arxiv.org/abs/2407.19516)

Eine schnellere Variante kann trotzdem weniger Spaß machen. Für den Wettbewerb zählt, ob sich erlernte Technik auch ohne Hilfen wiederholen lässt, Fehler verständlich bleiben und Spieler gern einen weiteren Versuch starten. Änderungen an Kräften oder Zeitnahme erst nach Prüfung mit getrennten Wertungs- und Replayversionen freigeben.

## Reproduzieren

Im Projektordner unter Windows mit den vorhandenen Visual Studio 2022 Build Tools ausführen.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Tools\SkillStudy.ps1"
```

Das [Skript](../Tools/SkillStudy.ps1) liest die [aktive Abfahrt](../Config/Rennfokus.json), kompiliert das Offline-Programm und schreibt vier CSV-Dateien nach `Saved/Test`. Positive Werte in `gain_ms`-Spalten bedeuten Zeitgewinn. Die Grafik ist eine Momentaufnahme der dokumentierten Version. Das Programm ändert weder Renneinstellungen noch Rekorde. Die Stelvio ist eine Spielreferenz. Die Torsetzung für das Dezemberrennen ist unbestätigt.
