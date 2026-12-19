# Fahrtechnik auf der Stelvio · Modern SC7

[Technikfahrt starten](../Fahrtechnik.cmd) · [Fahrkern](../Source/AlpinRacing/Core/ModernSki.h) · [Prüflauf](../Tools/PhysicsTest.ps1)

[Forschung zu Spielspaß und Wettkampf](Fahrphysik-Forschung.md) · [Timingversuch an Tor 12](SC7-Timing.png)

**1,978 Sekunden Zeitgewinn** liegen auf der Stelvio (Geometrieversion `geo1`) zwischen spätem Einlenken und der direkten Linie mit abgestimmtem Sprungdrücken. Beide Testfahrten passieren mit Allroundski (33/33/34) bei Sonne alle 40 Tore ohne Sturz. Die [Streckenauswahl](../Config/Rennfokus.json) verwendet die Spielreferenz vom 7. Februar 2026. Die Torsetzung für Dezember ist unbestätigt.

## Selbst fahren

1. **Fahrtechnik.cmd** erstellt die Vergleichsläufe und startet die schnellere Fahrt in Unreal. Die Zeitdifferenz im Renn-TV bezieht sich auf den Fahrer mit spätem Einlenken. **J** springt zur nächsten Kuppe, **Y** schaltet auf Vierteltempo und **P** pausiert.
2. **Enter** startet deinen eigenen Lauf gegen den schnelleren Geist. **G** blendet ihn ein oder aus. Die ersten drei Sekunden fährt die Startautomatik. **R** startet neu.
3. **W** hält die Hocke. Leite den Schwung mit **A/D** oder dem linken Stick früh ein. Lass die Kante vor dem Kurvenausgang wieder frei. Wenn der Platz knapp wird, löse **W**, um mehr Kantengriff zu bekommen. **S** oder der linke Trigger bremsen auch bei gehaltener Hocke.
4. **B** zeigt Druck, Drift, Kantenauslastung, Hocke und Luftwiderstand in Newton. Nahe 100 % Kantenauslastung bleibt wenig Reserve. Wenn der Drift steigt, rutschen die Ski seitlich. Die Anzeige ersetzt die Kantenauslastung beim Drücken durch die Haltedauer und im Flug durch die abgefederte Bewegung.
5. Drücke die **Leertaste** etwa 0,8 Sekunden vor der Kuppe, halte sie über die Kante und löse sie danach. Das Zeitfenster reicht vom 70. bis zum 99. gehaltenen Simulationsschritt. Die Beine können nur tatsächlich entstehende Bewegung vom Hang weg abfangen.

## Vergleich der Fahrtechniken

Der [Testfahrer](../Tools/LineChecks.h) entscheidet alle 100 ms neu über die Lenkung. Nach der Startautomatik hält er bei diesen sechs Fahrten die volle Hocke. Er erhält weder zusätzliche Kraft noch eine Zeitgutschrift. Die Tormitte ist ein Zielpunkt für den Testfahrer. Die Simulation selbst kennt keine vorgeschriebene Ideallinie.

| Fahrweise | Zeit | Seitlich gerutscht | Kleinster Abstand zum Torrand |
|---|---:|---:|---:|
| Spätes Einlenken, 0,65 s Vorschau | 1:37,123 | 6,89 m | 4,72 m |
| Früheres Einlenken, 0,85 s Vorschau | 1:36,545 | 4,68 m | 4,03 m |
| Direkte Linie durch die Toröffnungen | 1:35,638 | 1,40 m | 2,62 m |
| Weiter nach innen schneiden, danach korrigieren | 1:35,801 | 1,29 m | 1,78 m |
| Direkte Linie, Leertaste ständig gehalten | 1:35,638 | 1,40 m | 2,62 m |
| Direkte Linie, viermal gezielt drücken | **1:35,146** | 1,40 m | 2,58 m |

Früheres Einlenken spart 0,578 s. Die direkte Linie verkürzt den Weg um weitere 2,99 m und spart 0,907 s. Wer noch enger fährt, legt trotz geringerer Drift 0,65 m mehr zurück und verliert 0,163 s. Alle Differenzen sind vor dem Runden der Zielzeiten berechnet. Eine weitere Variante schneidet außerhalb des Tores und löst den regulären Rücksetzvorgang aus. Der Abstand zum Torrand bezieht sich auf den simulierten Referenzpunkt des Fahrers. Die seitliche Strecke ist das Integral des absoluten Restdrifts.

### Sprünge einzeln messen

Jeder Vergleich beginnt aus demselben Zustand 1,60 s vor dem jeweiligen Referenzabsprung. Die Lenkung und Haltung bleiben für den Abschnitt identisch. Gemessen wird beim Überschreiten derselben Streckenkoordinate 50 m hinter der Landung ohne Drücken. Die Messzeit ist zwischen zwei Schritten interpoliert. Die Koordinaten sind Spielwerte entlang der Längsachse.

| Kuppe | Taste drücken bei | Flug ohne Druck | Flug mit 0,80 s Vorlauf | Zeitgewinn am Messpunkt |
|---:|---:|---:|---:|---:|
| 254 m | 227 m | 35,93 m | 32,44 m | 34,5 ms |
| 921 m | 900 m | 24,65 m | 20,25 m | 53,0 ms |
| 2.054 m | 2.025 m | 43,47 m | 40,13 m | 49,8 ms |
| 2.914 m | 2.883 m | 26,03 m | 23,03 m | 27,3 ms |

Mit 0,12 oder 1,60 Sekunden Vorlauf blieben Flugweite und Abschnittszeit an allen vier Kuppen gleich wie ohne Drücken. Die vier Einzelmessungen enden jeweils kurz nach der Landung. Beim vollständigen Lauf wirkt das höhere Tempo auf den folgenden Abschnitten weiter, und der Fahrer passt die Lenkung an. So beträgt der Gewinn über die ganze Abfahrt 0,492 s.

## Fahrmodell und Grenzen

- **Kante und Drift.** Die seitliche Schneekraft ist durch Ski, Haltung, Untergrund und Auflagedruck begrenzt. Der Anteil, den die Kante nicht abbauen kann, bleibt als Querbewegung erhalten. Hohe Auslastung erhöht die Verluste durch Verformung. Auf der Ebene blieben bei gleichem Richtungswechsel um 0,30 rad nach zwei Sekunden 88,41 km/h im gleichmäßigen Bogen und 88,10 km/h beim kurzen Lenkimpuls.
- **Hocke und Luft.** Die Modellkraft beträgt ½ · ρ · CdA · v². Angenommen sind ruhende Luft mit 1,08 kg/m³ und 85 kg einschließlich Ausrüstung. Die wirksame Fläche liegt bei gerader Fahrt zwischen 0,235 m² in tiefer Hocke und 0,655 m² in Bremsstellung. Die Abschirmung von Armen und Oberkörper lässt bei Schräglage oder Queranströmung nach. Ein Geist erzeugt keinen Windschatten. Orientierung für die Modellwahl geben [Windkanalmessungen zu Körperhaltungen](https://www.mdpi.com/2076-3417/13/14/8152) und [Untersuchungen zur Hocke und zum Anteil der Unterschenkel](https://pubmed.ncbi.nlm.nih.gov/33684652/). Die genaue Kurve und die Zuschläge im Flug sind Spielparameter.
- **Flug und Landung.** Das Abfedern verringert die nach außen gerichtete Geschwindigkeit und hält die Beine im Flug kompakter. Die Anströmung der Ski und die Streckung beeinflussen die Luftkraft. Beim Aufsetzen hängt der zusätzliche Gleitverlust von der Geschwindigkeit senkrecht zur Landefläche ab. Die Taste erhöht auf ebener Piste den Griff nicht.
- **Wettkampf.** Modern nutzt SC7 für Eingabedateien, Geister und Ergebnisse. Ältere Dateien bleiben bestehen. Der Legacy-Fahrkern behält L16. Die Werte stammen aus automatisierten Testfahrten auf der modellierten Strecke. Eine Kalibrierung auf reale Weltcupzeiten und ein Spieltest mit erfahrenen Fahrern stehen aus.

## Reproduzieren

Im Projektordner genügt `.\Tools\PhysicsTest.ps1`. Mit `-Smoke` prüft das Skript zusätzlich beide Technikläufe im Unreal-Spielmodul ohne Grafik. Mit `-Demo` startet es die interaktive Testfahrt. Die Auswahl folgt `Config/Rennfokus.json`.

Die fünf Eingabefolgen umfassen zwei Linien, die Technikfahrt, einen analogen Lauf und den normalen Referenzlauf. Bei 30, 60, 90, 120, 144 und 240 simulierten FPS laufen alle fünf jeweils mit und ohne 370-ms-Ruckler. Der Test vergleicht pro Zeitschritt unter anderem Position, Impuls, Haltung, Druck, Drift, Flugzustand und Tore sowie am Ende die vollständige Eingabedatei und Zeit. Für die Technikfahrt sind alle 9.515 Schritte und die Zielzeit von 95,145615365 s gleich. Die Eingaben sind auf 100 Hz festgelegt. Die Abfrage physischer Geräte pro Bild, deren Latenz und Unterschiede zwischen Plattformen sind damit nicht geprüft.

Die CSV-Dateien entstehen lokal im Ordner `Saved/Test`.

- [Fahrten, Wege und Torabstände](../Saved/Test/Stelvio-geo1-technique-sc7.csv)
- [36 Sprungvarianten](../Saved/Test/Stelvio-geo1-jumps-sc7.csv)
- [60 FPS-Vergleichsläufe](../Saved/Test/Stelvio-geo1-fps-sc7.csv)
