# Fahrtechnik auf der Stelvio · Modern SC8

[Technikfahrt starten](../Fahrtechnik.cmd) · [Spielertest mit Auswertung](SC8-Spielertest.html) · [Lokaler Bildvergleich](../Saved/SC8Physics/Vergleich.html) · [Forschung und Quellen](Fahrphysik-Forschung.md) · [SC7-Archiv](Modern-Fahrphysik-SC7.md)

## Aktueller Kurs · Stelvio geo2

Die Referenz erreicht nach **111,696 s** das Ziel. Die späte Linie fährt 113,698 s und die direkte Linie mit Drücken 111,443 s. Alle vier Testlinien landen vor dem neuen Tor 28. Die trainierte Torposition bei x 2.122 m ist für Dezember noch unbestätigt. Der Kurs hat eine eigene Kennung für Geister und Ranglisten. Ältere Zeiten sind nicht direkt vergleichbar.

Nach `Tools/PhysicsTest.ps1` liegen die aktuellen [Fahrtechniken](../Saved/Test/Stelvio-geo2-technique-sc8.csv), [Torzeiten](../Saved/Test/Stelvio-geo2-turns-sc8.csv) und [Bildratenprüfungen](../Saved/Test/Stelvio-geo2-fps-sc8.csv) im lokalen Testordner.

## Frühere Messreihe · Stelvio geo1

Die folgenden Messwerte und Torhinweise dokumentieren die frühere Setzung. Die Bedientasten bleiben gültig.

**2,177 Sekunden** gewinnt der Testfahrer durch frühes Einlenken, direktere Tordurchfahrten und vier gezielt gedrückte Kuppen. Beide Vergleichsfahrten passieren alle 40 Tore fehlerfrei. Die Tests verwenden Bormio, Stelvio `geo1`, Sonne und Allroundski 33/33/34. Die [Streckenauswahl](../Config/Rennfokus.json) beruht auf der Referenz vom 7. Februar 2026. Die Dezember-Tore sind unbestätigt.

## So fährst du den Vergleich

1. **Fahrtechnik.cmd** erstellt die Vergleichsläufe und startet die schnellere Fahrt in Unreal. **P** pausiert, **Y** schaltet die Wiederholung auf Vierteltempo und **J** springt zur nächsten Kuppe.
2. **Enter** startet deinen Lauf gegen den schnelleren Geist. **G** blendet ihn aus und ein, **R** startet neu. Nach drei Sekunden Startautomatik übernimmst du.
3. **W** oder der rechte Trigger halten die Hocke. Lenke mit **A/D**, den Pfeiltasten oder dem linken Stick. Leite den Schwung vor dem Tor ein und löse die Kante rechtzeitig für die nächste Kurve. Löse die Hocke kurz, wenn du mehr Griff brauchst. **S** oder der linke Trigger haben beim Bremsen Vorrang.
4. Drücke die **Leertaste** etwa **0,8 s vor einer Kuppe**, halte sie über die Kante und löse sie danach. Das geht auch mit der linken Aktionstaste am Gamepad. Korrigiere nach der Landung die Linie für das höhere Tempo.
5. **B** zeigt Kantenauslastung, Druck, Drift, Beinstreckung, Haltung, Gleitverlust und Luftkräfte. Bei fast 100 % Kantenauslastung bleibt wenig Reserve. Während des Drückens siehst du die Haltedauer, im Flug die Abfederung. **F10** schaltet zusätzliche Fahrgeräusche und Vibrationen im eigenen Lauf. Das Grundgeräusch bleibt erhalten.
6. **F** öffnet nach dem Ziel bei vorhandenem Vergleich den Abschnitt mit dem höchsten Zeitverlust. In der Wiederholung schaltet **F** den Vergleich am aktuellen Tor ein oder aus. **Bild ↑/↓** wechselt das Tor. Die beiden Zeilen zeigen, wie sich das Manöver ab dem vorigen Tor bis zum gewählten Tor und zwei Tore weiter auswirkt. Bei den letzten Toren endet das Fenster im Ziel.

## Was die Uhr belohnt

Der [Testfahrer](../Tools/LineChecks.h) entscheidet alle 100 ms neu. Er benutzt die regulären Eingaben und hält in den sechs digitalen Läufen nach dem Start die volle Hocke. Die Lenkstrategie legt seine Ziellinie fest. Es gibt keine Zeitgutschrift für die Nähe zu einer vorgegebenen Spur.

| Fahrweise | Zeit | Driftstrecke | Kleinster Abstand zum Torrand | Flugzeit |
|---|---:|---:|---:|---:|
| Spät einlenken, 0,65 s Vorschau | 1:48,485 | 3,32 m | 5,22 m | 2,84 s |
| Früh einlenken, 0,85 s Vorschau | 1:47,786 | 1,85 m | 4,19 m | 2,91 s |
| Direkt durch die Toröffnungen | 1:46,932 | 0,71 m | 2,83 m | 3,03 s |
| Weiter nach innen, anschließend korrigieren | 1:47,205 | 0,91 m | 1,58 m | 3,09 s |
| Direkte Linie, Sprungtaste dauerhaft halten | 1:46,932 | 0,71 m | 2,83 m | 3,03 s |
| Direkte Linie, viermal gezielt drücken | **1:46,308** | 0,91 m | 2,92 m | 2,15 s |
| Analog lenken, rechter Trigger teilweise gedrückt | 1:47,161 | 0,06 m | 3,02 m | 3,05 s |

Frühes Einlenken spart 0,699 s. Die direkte Linie spart weitere 0,854 s und 2,42 m Weg. Noch engeres Schneiden kostet 0,273 s. Ein absichtlich verfehltes Tor löst die Rücksetzung aus. Gezieltes Drücken bringt auf der direkten Linie 0,624 s, Dauerhalten 0,000 s. Die Differenzen stammen aus ungerundeten Zeiten. Die Driftstrecke integriert die absolute Quergeschwindigkeit. Der Torabstand bezieht sich auf den Referenzpunkt des Fahrers.

### Die Folgekurve entscheidet mit

Der größte Verlust des späten Fahrers entsteht von Tor 12 zu Tor 13. Dort fehlen **183,5 ms**. Bis Tor 15 wächst der Abstand ab demselben Ausgangspunkt auf **220,8 ms**. Die Geschwindigkeit am 15. Tor beträgt 112,89 gegenüber 114,12 km/h. Im Bogen an Tor 14 beträgt der geschätzte horizontale Radius der schnelleren Fahrt 136 m. Die Näherung verwendet die Richtungsänderung über 0,4 s und lässt Sprünge sowie annähernd gerade Abschnitte aus.

| Messpunkt | Spät | Schnell | Tempo spät | Tempo schnell |
|---|---:|---:|---:|---:|
| Tor 8 | 21,975 s | 21,569 s | 126,6 km/h | 129,4 km/h |
| Tor 16 | 45,601 s | 44,737 s | 112,6 km/h | 114,3 km/h |
| Tor 24 | 1:03,762 | 1:02,656 | 133,8 km/h | 135,4 km/h |
| Tor 32 | 1:25,081 | 1:23,460 | 104,7 km/h | 108,0 km/h |
| Tor 40 | 1:46,019 | 1:43,925 | 119,6 km/h | 123,2 km/h |
| Ziel | 1:48,485 | 1:46,308 | 115,2 km/h | 118,4 km/h |

Die schnellere Fahrt erreicht in der Spitze 143,58 km/h. Alle Spielmessstellen sind lokal definiert. Im [Torprotokoll](../Saved/Test/Stelvio-geo1-turns-sc8.csv) bezeichnet 41 die Ziellinie. Zeit und Geschwindigkeit werden am akzeptierten Tordurchgang interpoliert. Verfehlte Überfahrten werden übersprungen und Rücksetzungen im Vergleich markiert.

### Alle vier Kuppen

Jeder Test beginnt 1,60 s vor dem Absprung aus derselben Ausgangslage. Die erste Messung verwendet dieselben Lenkbefehle und endet 50 m hinter der Landung ohne Drücken. Die zweite Messung reicht bis zum nächsten Tor dahinter. Hier entscheidet der Testfahrer alle 100 ms nach derselben Regel über die Lenkung. Die Positionsangaben sind Koordinaten entlang der Längsachse der Spielstrecke.

| Kuppe | Drücken ab | Flug ohne / mit Druck | Gewinn bei +50 m | Folgetor | Gewinn am Tor | Mehrtempo am Tor |
|---:|---:|---:|---:|---:|---:|---:|
| 254 m | 228 m | 33,39 / 28,03 m | 41,5 ms | 6 | 82,6 ms | 2,03 km/h |
| 922 m | 905 m | 12,19 / 0,00 m | 100,0 ms | 14 | 34,2 ms | 0,48 km/h |
| 2.054 m | 2.029 m | 34,72 / 29,73 m | 20,1 ms | 29 | 73,2 ms | 2,41 km/h |
| 2.914 m | 2.887 m | 21,68 / 18,34 m | 39,0 ms | 40 | 48,6 ms | 1,70 km/h |

Bei 0,80 s Vorlauf bleibt der Fahrer an der zweiten Kuppe im Bodenkontakt des Modells. Die übrigen drei Flüge werden kürzer. An der ersten Kuppe sinkt die normale Aufsetzgeschwindigkeit von 5,94 auf 5,38 m/s. Bei 0,12 oder 1,60 s Vorlauf ändert sich an keiner Kuppe die Zeit am ersten Messpunkt.

Wer die Lenkbefehle des langsameren Laufs unverändert bis zum Folgetor wiederholt, scheitert in 8 von 36 Varianten. Bei 0,80 s Vorlauf folgt an der zweiten Kuppe ein Sturz und an der dritten ein Torfehler. Mit angepasster Lenkung schaffen alle 36 Varianten ihr Folgetor. Die Einzelgewinne lassen sich nicht zur Gesamtzeit addieren. Im vollständigen Lauf wirkt die Geschwindigkeit über mehrere Abschnitte weiter.

### Wann lohnt es sich, die Hocke zu lösen?

Bei 1.776 lokalen Varianten auf drei Linien gewinnt kurzes Öffnen in 126 Fällen bis zwei Tore weiter. Der Median aller Varianten liegt bei **15,8 ms Verlust**. Auf der direkten Linie lohnt sich beispielsweise ein kurzes Lösen nach 14,50 s für 100 ms. Am fünften Tor liegt der Testfahrer 0,14 ms zurück, am siebten Tor 2,06 ms vorn, im Ziel 33,19 ms vorn.

Für diese gezielt ausgewählte Stelle wurden Beginn und Dauer variiert. Bei ±100 ms in 10-ms-Schritten und 80, 100 oder 120 ms Dauer gewinnen 48 von 63 Fahrten bis Tor 7 und 44 bis zum Ziel. Der Median im Ziel liegt bei 18,3 ms Gewinn. Die Spanne reicht von 57,5 ms Verlust bis 95,4 ms Gewinn. Die Ergebnisse sind für diese Linie und Lenkschritte spezifisch.

## Was SC8 simuliert

| Bereich | Umsetzung |
|---|---|
| Eingaben | Zeitstempel von Unreal-Ereignissen für Tastatur, Stick und Trigger. Der feste 100-Hz-Schritt übernimmt nur die bis zu seinem Ende verfügbaren Ereignisse. Fokusverlust pausiert das Rennen und löscht gehaltene Tasten. |
| Beinarbeit | Die Beine strecken sich beim Lösen schneller als der Oberkörper. Die Beinposition verändert die Kraftübertragung. Die Fahrerpose verwendet beide Zustände. |
| Kantengriff und Drift | Der Außenski baut Druck auf. Beim Richtungswechsel entlastet zuerst die alte Kante. Übersteigt der benötigte Querimpuls den Halt, bleibt Drift. Hohe Querlast steigert den Verformungsverlust. |
| Gleitverlust | Geschwindigkeit, Skieinstellung, Schneezustand und Last bestimmen den Widerstand auf dem Schnee. Der Grundgleitverlust wird getrennt von Drift, Bremsung und Kurvenverlust berechnet. |
| Sprungdrücken | Die Beine können im 70. bis 99. gehaltenen Schritt Bewegung vom Hang weg abfangen. Der Weg ist auf 18 cm begrenzt und erholt sich bei Bodenkontakt mit 0,42 m/s. Die Sprungtaste liefert keinen zusätzlichen Vortrieb. |
| Aerodynamik | Die Hocke schirmt Arme und Rumpf ab. Beinposition, Schräglage, Queranströmung und Fluglage ändern die wirksame Fläche. Die Luftkraft folgt ½ · ρ · CdA · v². Auftrieb lenkt die Geschwindigkeit im Flug um und ist auf 0,28 g begrenzt. Ein Geist erzeugt keinen Windschatten. |
| Ton und Haptik | Gefiltertes Fahrgeräusch meldet hohe Kantenauslastung und Entlasten. Ein angeschlossenes Gamepad erhält abhängig von Belastung und Landung Vibrationen. F10 verändert weder Kräfte noch Zeitmessung. |
| Kurvenvergleich | Zeitverlust, Durchfahrtstempo und Folgeeffekt bis zwei Tore weiter stammen aus den beiden Replays. Der Vergleich endet spätestens im Ziel. |

**Modellannahmen.** Ruhende Luft mit 1,08 kg/m³, 85 kg einschließlich Ausrüstung und bei gerader Fahrt 0,235 m² in tiefer Hocke bis 0,655 m² in Bremsstellung. Alle Koeffizienten sind Spielabstimmungen. Im Ausrollversuch auf ebener Fläche bleiben von 108 km/h nach einer Sekunde 99,89 km/h in Hocke, 95,77 km/h aufgerichtet und 79,76 km/h beim Bremsen. Für denselben Richtungswechsel um 0,30 rad bleiben nach zwei Sekunden 85,38 km/h im gleichmäßigen Bogen und 85,00 km/h nach abruptem Einlenken.

Bei den vier [Energiebilanzen](../Saved/Test/Stelvio-geo1-study-energy-sc8.csv) entfallen 61,65 bis 62,67 % des modellierten Nettoverlusts ab Sekunde drei auf Luftwiderstand. Der Rest enthält auch Landungen und numerische Effekte. Eine reale Zielquote lässt sich daraus nicht ableiten.

## Bildrate, Eingaben und Wettkampf

**60 von 60 Vergleichen sind identisch.** Fünf Eingabefolgen wurden bei 30, 60, 90, 120, 144 und 240 simulierten FPS jeweils mit und ohne 370-ms-Aussetzer ausgeführt. Der Vergleich prüft pro Physikschritt unter anderem Position, Impuls, Haltung, Drift, Druck, Flug und Tore. Die schnelle Fahrt dauert in allen Fällen exakt 106,307702451 s bei 10.631 Schritten.

Eine zweite Prüfung spielt 1.578 einzelne Eingabeereignisse über den Zeitstempelpuffer ein. Bei 60, 144 und 240 FPS, jeweils mit und ohne Aussetzer, stimmen Eingabefolge und Zielzeit überein. Bei 9.000 Impulsen von 10, 30 und 100 ms mit variiertem Beginn weicht der Puffer in keinem Schritt vom zeitgenauen 100-Hz-Soll ab.

| Simulierte FPS | Verpasste 10-ms-Impulse bei einmaliger Abfrage je Bild | Mit Zeitstempeln | Modellierte Wartezeit Median / 95. Perzentil |
|---:|---:|---:|---:|
| 60 | 400 / 1.000 | 0 / 1.000 | 11,67 / 20,83 ms |
| 144 | 168 / 1.000 | 0 / 1.000 | 8,33 / 14,17 ms |
| 240 | 100 / 1.000 | 0 / 1.000 | 6,67 / 11,83 ms |

Die Wartezeit endet beim simulierten Bild, das den ersten betroffenen Physikschritt ausführt. Hardwareabfrage, tatsächliche Zustellung durch das Betriebssystem, GPU und Bildschirm kommen hinzu. Ereignisse, die schon vor der Übergabe an Unreal fehlen, kann der Puffer nicht rekonstruieren. Stabile echte Bildzeiten, Gerätelatenz bis zum sichtbaren Bild und plattformübergreifende Gleichheit sind damit offen.

SC8 trennt neue Replays, Geister und Wertungen von früheren Physikversionen. Der lokale Cup-Test prüfte unter anderem Zeitnahme, Wiederholung, persönliche Bestzeiten, Rangliste und Ablehnung von Referenzfahrten. Eine Freigabe auf einem öffentlichen Server war kein Teil dieses Tests.

## Sichtprüfung und offene Abnahme

Der [lokale Vergleich](../Saved/SC8Physics/Vergleich.html) zeigt die historische Paris-Aufnahme, das bisherige Spielbild und die neuen Unreal-Bilder. Kamera 3, Fahrer Classic, schnelle Technikfahrt. Hocke bei Frame 3010, Kurve an Tor 14 ab Frame 3845 über 54 Bilder und erste Kuppe ab Frame 1180 über 66 Bilder bei 30 Bildern pro Sekunde. Die [Unreal-Prüfung](../Saved/SC8Physics/Saved/Logs/SC8Smoke.log) erfasst 891 Stichproben an Ski und Bindung sowie drei Flüge.

Bei Videozeit 00:30,00 öffnet Paris die Arme in der Kurve stärker. Die Spielkamera folgt dem Schwung schräg von hinten. Zwischen 00:51,12 und 00:54,00 zeigt der Film den Lastwechsel, bei 00:57,00 eine Kuppe. Für die Hocke liegt ein älteres Bild mit derselben Replayzeit vor. Für Kurve und Sprung fehlen ältere Bildfolgen mit genauer Perspektive. In einzelnen Sprungbildern trat während paralleler Unreal-Aufnahmen eine Grafikspeicherwarnung auf.

Die [TV-Auswertung](VisualAudit/Paris.html) trennt Videozeit und Rennuhr. Eingeblendet sind 121,2 km/h bei 30,55 s und 120,8 km/h bei 1:24,79. Paris fährt 1:55,37. Die Messpunkte des geschnittenen Films sind nicht eindeutig den Spieltoren zugeordnet. Die Spielzeiten belegen keine reale Weltcupkalibrierung.

**Abnahme mit Menschen.** Der [auswertbare Spielertest](SC8-Spielertest.html) vergleicht zusätzliche Geräusche und Haptik mit F10 an und aus. Nach zwei Eingewöhnungsfahrten folgen je fünf gewertete und drei Transferläufe ohne Hinweise. Die Reihenfolge zwischen Personen wechseln. Je Person Median, Streuung, Fehler, erlebte Kontrolle, Können, Spaß und Wiederholungswunsch vergleichen. Erfahrene und neue Fahrer getrennt betrachten. Die automatisierten Fahrten belegen den Vorteil der Technik im Modell. Ob Menschen ihn lernen und wiederholen und wie sie die Signale wahrnehmen, muss noch gemessen werden.

## Reproduzieren

Im Projektordner unter Windows mit den vorhandenen Visual Studio Build Tools ausführen. Die Streckenwahl folgt der Konfiguration.

```powershell
.\Tools\PhysicsTest.ps1
.\Tools\SkillStudy.ps1
```

Der Schalter `-Smoke` bei [PhysicsTest.ps1](../Tools/PhysicsTest.ps1) ergänzt die Unreal-Prüfung, `-Demo` startet die Technikfahrt. [Fahrkern](../Source/AlpinRacing/Core/ModernSki.h) · [Zeitstempelpuffer](../Source/AlpinRacing/Core/RaceInput.h) · [Messprogramm](../Tools/SkillStudy.cpp)

Die folgenden CSV-Dateien entstehen lokal in `Saved/Test`.

- [Fahrtechniken](../Saved/Test/Stelvio-geo1-technique-sc8.csv) · [Alle Tore](../Saved/Test/Stelvio-geo1-turns-sc8.csv) · [Kuppen und Folgetore](../Saved/Test/Stelvio-geo1-jumps-sc8.csv)
- [Bildraten](../Saved/Test/Stelvio-geo1-fps-sc8.csv) · [Kurze Eingaben](../Saved/Test/Stelvio-geo1-study-input-sc8.csv)
- [Hocke lösen](../Saved/Test/Stelvio-geo1-study-tuck-sc8.csv) · [Timing an Tor 5](../Saved/Test/Stelvio-geo1-study-timing-sc8.csv)

In der Hockenstudie kennzeichnet `sc8` die Spielphysik. `early_grip` ist eine isolierte Vergleichsvariante. In der Sprungstudie bleiben Zeit- und Tempovorteile am Folgetor bei Fehlern leer. Positive Werte in `gain_ms` bedeuten Zeitgewinn.
