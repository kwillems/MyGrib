[English](README.md) · **Nederlands**

# MyGrib

Met MyGrib bekijk je GRIB-weersverwachtingen op je computer. Volg op de kaart
hoe het weer zich ontwikkelt en vergelijk wind, windstoten en golven op één
plek in de meteotabel. MyGrib is opensource en werkt met lokale bestanden.

> **Gebruik op eigen risico.** MyGrib is een hulpmiddel om weersverwachtingen
> te bekijken, geen navigatiemiddel. De gegevens en de weergave van onder meer
> wind, golven en stroming kunnen onvolledig, verouderd of onjuist zijn.
> Vertrouw nooit uitsluitend op MyGrib. Raadpleeg actuele officiële zeekaarten,
> berichten aan zeevarenden en weerwaarschuwingen. Blijf zelf goed uitkijken.
> De maker is niet aansprakelijk voor schade of ongevallen door het gebruik
> van MyGrib.

[Download MyGrib 1.0.0-beta.2 (DMG, 56 MB)](https://github.com/kwillems/MyGrib/releases/download/v1.0.0-beta.2/MyGrib-1.0.0-beta.2-arm64.dmg) · [Broncode en controlesommen](https://github.com/kwillems/MyGrib/releases/tag/v1.0.0-beta.2)

| Licht | Donker |
| --- | --- |
| [![Maritieme windkaart van de Waddenzee in licht thema](docs/screenshots/map-light-nl.png)](docs/screenshots/map-light-nl.png) | [![Maritieme windkaart van de Waddenzee in donker thema](docs/screenshots/map-dark-nl.png)](docs/screenshots/map-dark-nl.png) |
| [![Meteotabel met wind en windstoten in licht thema](docs/screenshots/table-light-nl.png)](docs/screenshots/table-light-nl.png) | [![Meteotabel met wind en windstoten in donker thema](docs/screenshots/table-dark-nl.png)](docs/screenshots/table-dark-nl.png) |

*Deze Linux-schermafbeeldingen tonen de maritieme kaart en de meteotabel met fictieve weergegevens. Klik op een afbeelding voor de volledige weergave.*

## Waarom deze fork?

[kwillems](https://github.com/kwillems) begon deze fork om XyGrib op
een Mac met Apple Silicon te kunnen gebruiken. Het installatieprogramma
liep vast bij het aanvragen van beheerdersrechten. Daarna volgden
aanpassingen aan de kaart en de meteotabel om wind en golven
makkelijker te kunnen aflezen.

Voor zeilers hangen twee vragen nauw samen. Wat komt er over zee of land
aan? En wanneer bereikt dat weer mijn route? De kaart en de meteotabel
volgen hetzelfde tijdstip als je **Volg tijdlijn** aanzet. Zo kun je van
het regionale overzicht naar de verwachting op één plek gaan.

Deze onafhankelijke fork is gebaseerd op [OpenGribs XyGrib](https://github.com/opengribs/XyGrib), dat
voortbouwt op zyGrib 8.0.1. In [AUTHORS.md](AUTHORS.md) vind je de
oorspronkelijke makers en andere bijdragers.

## Wat deze fork toevoegt

### Kaart en tijdlijn

- Wissel in de werkbalk tussen wind, golven, temperatuur en neerslag.
  Welke lagen beschikbaar zijn, hangt af van het geopende GRIB-bestand.
- Sleep de tijdlijn vooruit of achteruit. De kaart verandert al tijdens
  het slepen. De tijdsbalk beslaat de volle breedte en toont dagen en
  tijdstippen in grotere letters.
- Volg het weer boven land én water. Dunne kustlijnen, een zachte schaduw
  aan de waterkant, aangepaste windveren en duidelijkere plaatsnamen
  helpen je bij de oriëntatie rond eilanden, meren en havens.
- Kies rechtsboven **Licht**, **Donker** of **Automatisch** voor de kaart
  en het hoofdvenster. De legenda volgt de windschaal van de kaart.

### Kaartstijl en projectie

*De offline kaarten, de nieuwe standaardprojectie en de grijze menuopties zitten nog niet in de download van 1.0.0-beta.2.*

Kies rechtsboven onder de themakeuze een kaartstijl.
In het menu **Kaart** zijn opties die niet bij de gekozen kaart passen
grijs. Als je terugschakelt, blijven je keuzes behouden.

| Kaartstijl | Beschikbare opties |
| --- | --- |
| Klassiek | **Kaartkwaliteit** en **Rivieren**. Resolutie 4 (200 m) en 5 (100 m) vereisen de [extra kustlijnbestanden](INSTALL.md#apple-silicon). |
| Maritiem | **Bebouwing** en **Maritieme lagen**. Het detailniveau verandert met het zoomniveau. |
| Offline wereld | Wereldkaart met automatisch Nederlands detail bij inzoomen. |
| Offline NL | Rechtstreeks naar de Nederlandse detailkaart. |

Kies **Offline wereld** en zoom bijvoorbeeld in op het IJsselmeer. Zodra je
**Offline NL** en **Auto** linksonder ziet, gebruikt MyGrib de lokale detailkaart.
Buiten de dekking en bij uitzoomen zie je weer het overzicht van Natural Earth.
Beide bestanden staan in de app. Je hebt hiervoor geen internetverbinding nodig.
**Kaart → Contouren vereenvoudigen** geldt ook voor automatisch getoond detail.
De offline kaarten zijn experimenteel en ongeschikt voor navigatie.

Via **Kaart → Projectie** kies je hoe MyGrib de aarde op het scherm
afbeeldt. Alle kaartstijlen gebruiken standaard **Mercator**, tenzij je
al een andere projectie hebt gekozen. De andere opties zijn **Miller**,
**Centrale cilinderprojectie**, **Equidistante cilinderprojectie**
(Plate Carrée) en **Klassiek (ZyGrib)**. Ook op de maritieme kaart kun
je **Klassiek (ZyGrib)** als projectie kiezen.

Bij een andere projectie veranderen de kaart en de weerlaag samen van vorm.
De pijlen voor wind, golven en stroming volgen de lokale kaartschaal.
De waarden en de rasterresolutie van het GRIB-bestand blijven gelijk.

### Maritieme kaart (proefversie)

De maritieme vectorkaart gebruikt gegevens van [OpenFreeMap](https://openfreemap.org/).
Linksonder opent **ⓘ** de kaartbronnen en licenties. Na vijf seconden
klapt de bronvermelding in. OpenMapTiles.org en eventuele laagmeldingen
blijven zichtbaar. Bij afbeeldingsexport blijft de volledige vermelding staan.

Zoom met het muiswiel in op de plek onder de aanwijzer. Via **Kaart** kun
je **Bebouwing** en **Kustschaduw** afzonderlijk aan- en uitzetten.

| Licht | Donker |
| --- | --- |
| [![Baai van Van Eesteren bij Lelystad zonder GRIB-bestand (licht)](docs/screenshots/base-light-nl.png)](docs/screenshots/base-light-nl.png) | [![Baai van Van Eesteren bij Lelystad zonder GRIB-bestand (donker)](docs/screenshots/base-dark-nl.png)](docs/screenshots/base-dark-nl.png) |

*De Baai van Van Eesteren bij Lelystad met bebouwing, zonder GRIB-bestand.*

Via **Kaart → Maritieme lagen** kun je tekens van OpenSeaMap en de bodemhoogte
van Rijkswaterstaat voor het IJsselmeergebied aanzetten. Zoom in voor detail.
De bodemlaag ligt onder de weerkleuren. Bekijk haar zonder weerkleuren en
gebruik de online legenda. De hoogte ten opzichte van NAP (2022) is geen
actuele waterdiepte. Gebruik deze kaart nooit voor navigatie.

De kaartdiensten ontvangen je IP-adres en de opgevraagde kaartgebieden.
**Alleen lokaal bewaarde kaarten** stopt nieuwe tegelverzoeken. De tijdelijke
cache bevat eerder bekeken uitsneden per zoomniveau. Als er kaartdelen
ontbreken of de projectie buiten de dekking valt, zie je de klassieke kaart.
**Klassiek** is de standaard en werkt zonder kaartdiensten.

### Wind op de kaart

Open een GRIB-bestand met windgegevens en kies **Kaart → Windstijl**.

| Stijl | Wat je ziet |
| --- | --- |
| Verfijnd klassiek | Traditionele windveren. Een kort streepje staat voor 5 knopen, een lang streepje voor 10 en een driehoek voor 50. |
| Modern maritiem | Compacte windveren met een pijlpunt die aangeeft waar de wind naartoe waait. |
| Dynamisch | Bewegende deeltjes met vervagende sporen die de lokale windrichting volgen. |

De animatie toont het windveld op het gekozen tijdstip. Sleep de tijdlijn
om te zien hoe de verwachting verandert. De bewegingssnelheid van de
deeltjes heeft geen invloed op de windwaarden in de kaart of meteotabel.

Via **Kaart → Windstijl → Instellingen** zie je wijzigingen direct op de kaart.
Kies **OK** om ze te bewaren of **Annuleren** om terug te gaan.
**Standaardwaarden** herstelt de normale dichtheid en spoorlengte,
100% bewegingssnelheid, 0% transparantie en een doel van 60 fps.
Extra klassieke windveren staan standaard uit. Je kunt ze ook over de
animatie leggen of het tempo verlagen naar 30 fps.

### Meteotabel

- Eén tijdmarkering loopt door de tabel en de grafiek. Gebruik de
  pijltjestoetsen naar links en rechts of laat de tabel de kaart volgen.
- Vergelijk wind en windstoten in de grafiek. Stel grenzen in voor
  windstoten en golfhoogte om overschrijdingen snel te herkennen.
- Kies **Zeilen**, **Zee**, **Algemeen** of **Persoonlijk**. Bepaal per
  profiel welke rijen je ziet en in welke volgorde. Die volgorde blijft
  behouden bij export naar CSV en PDF.
- Kies **Rijen** om de richtingen te tonen. **Windrichting uit** en
  **Golfrichting uit** geven aan waar wind en golven vandaan komen.
  **Stroomrichting naar** geeft aan waar het water naartoe stroomt.
- Kies eenheden, tijdzone en dagalmanak. De tabel heeft een eigen
  themakeuze en gebruikt bij hetzelfde thema dezelfde windkleuren als
  de kaart. De klassieke tabel blijft beschikbaar.

### Kaartsnelheid en Metal

Bij het verschuiven van de tijdlijn hergebruikt MyGrib vaste kaartlagen,
zoals kustlijnen en plaatsnamen. Op macOS staan onder **Instellingen**
aparte experimentele Metal-opties voor winddeeltjes (standaard aan),
windkleuren en kustschaduw (standaard uit).

### Bouwen en testen

- MyGrib gebruikt Qt 6 en C++17. De Mac-versie draait rechtstreeks op
  Apple Silicon. Het verpakkingsscript opent de DMG en controleert de
  app, bibliotheken en gegevensbestanden.
- Automatische tests controleren onder meer GRIB1 en GRIB2, de
  versienummering, eenheden, profielen en het slepen van de tijdlijn.
  Ze controleren ook de pijlrichtingen in alle vijf projecties. Op een Mac
  met Metal vergelijkt de windtest de windkleuren van de GPU en de CPU
  voor elke projectie.
- De macOS-workflow bewaart de DMG en de [broncode](#broncode-bij-releases)
  van dezelfde commit samen.

### GRIB-bestanden downloaden in de ontwikkelversie

Open **Bestand → GRIB-bestanden downloaden…** (⌘D op de Mac). Je kunt meteen
het huidige kaartbeeld gebruiken. Heb je al een gebied geselecteerd, dan neemt
MyGrib die selectie over. Met **Zoek plaats…** kun je ook een ander vaargebied
opzoeken. Kies **Teken gebied** en sleep op het kaartje van hoek naar hoek.
Je kunt ook de blauwe hoekpunten verslepen.

In **Eenvoudig** kies je het model en, bij ICON-D2 via DWD of Open-Meteo, het profiel,
de verwachting en het interval. **Geavanceerd** toont ook de coördinaten,
de downloadbron of vaste regio en de beschikbare detailinstellingen.
Je keuzes blijven behouden als je tussen de weergaven wisselt.
Met **Bewaar…** geef je het gebied een naam voor later.

De blauwe lijn geeft je keuze aan. In **Geavanceerd** toont **Overzicht**
ook de bestandsgrens als stippellijn bij overlappende gebieden. HARMONIE via Euros Zeilen stelt de kleinste van acht
passende regio’s voor. Kies **HARMONIE** en klik linksonder op het kaartje
op **Hele modelgebied**. Dit kan in beide weergaven.

Bij een tijdelijke verbindingsfout probeert MyGrib het bestand automatisch
nog twee keer op te halen. Bij ICON-D2 via DWD blijven de al ontvangen
deelbestanden tijdens de download bewaard. Met **Opnieuw proberen** ga je
verder bij het mislukte deelbestand. HARMONIE en OpenSkiron leveren elk
één bestand dat bij een nieuwe poging opnieuw wordt opgehaald.
**Annuleren** stopt ook het wachten en verwijdert de tijdelijke gegevens.

Na het opslaan toont de statusbalk 30 seconden de bron, de verstreken tijd
en het aantal ontvangen MB. De tijd loopt van het eerste verzoek tot de
gegevens klaar zijn om op te slaan, inclusief verwerking en eventuele
herhaalde pogingen. De teller meet de ontvangen inhoud, inclusief
modelinformatie en opnieuw ontvangen gegevens. De bestandsgrootte en het
dataverbruik van je verbinding kunnen hiervan afwijken.
Bij Open-Meteo haalt MyGrib maximaal vier delen tegelijk op.

Kies **EWAM · Golven** voor significante golfhoogte, gemiddelde golfperiode
(TM10) en de richting **waaruit** de golven komen. De pijlen wijzen in de
voortplantingsrichting. Zet in de meteotabel zo nodig **Rijen → Zee en stroming
→ Golfrichting uit** aan. Het [EWAM-rooster van DWD](https://opendata.dwd.de/weather/maritime/wave_models/ewam/grib/)
loopt van 10,5° W tot 42° O en van 30° tot 66° N. Alleen zeegebieden met
modelwaarden leveren gegevens. Kies 12, 24, 36 of 48 uur vanaf de modelstart
met stappen van 1 of 3 uur. MyGrib haalt de volledige velden op en snijdt ze
lokaal uit. Reken voor 24 uur met uurstappen op circa 13 MB.

Bij **ICON-D2** via DWD of Open-Meteo kun je **EWAM-golven toevoegen** aanvinken.
MyGrib gebruikt dan dezelfde voorspellingstijdstippen en bewaart beide modellen
in één GRIB2-bestand op hun eigen rooster. De modelstarts kunnen verschillen.
MyGrib controleert de EWAM-runs van 00 en 12 UTC tot 18 uur terug. Als geen
enkele run alle gevraagde tijdstippen bevat, stopt de download. Je kunt dan
opnieuw proberen zonder golven.

Bij **ICON-D2** kun je voor Nederland en omgeving de downloadbron kiezen.

- **DWD** haalt bij de [Duitse weerdienst](https://opendata.dwd.de/weather/nwp/v1/m/icon-d2/)
  de nieuwste volledige modelrun voor je selectie op, maximaal 12 uur oud.
  Je begint met **Zeilen, 24 uur, ieder uur**. MyGrib onthoudt je instellingen
  zodra je de download start. Kies 12, 24, 36 of 48 uur
  vanaf de modelstart, met stappen van 1 of 3 uur. Je kunt elk gegeven ook
  afzonderlijk aan- of uitvinken.
  - **Compact** bevat wind op 10 m en windstoten.
  - **Zeilen** voegt luchtdruk op zeeniveau, temperatuur op 2 m, neerslag en
    totale bewolking toe.
  - **Uitgebreid** voegt dauwpunt, relatieve luchtvochtigheid, CAPE en
    gesimuleerde radarreflectiviteit toe.

  Windstoten geven het maximum over het voorafgaande uur, ook bij stappen
  van 3 uur. Bij de modelstart is er nog geen waarde. Neerslag in mm/u is
  het gemiddelde over de gekozen tijdstap.

  Het venster toont een schatting van het dataverbruik. Bij de standaardkeuze
  is dat circa 122 MB. MyGrib slaat alleen Nederland en omgeving op in een
  GRIB2-bestand van circa 16 MB. Elk punt op het rooster van 0,02° krijgt de
  waarden van het dichtstbijzijnde DWD-punt. Houd vooral bij de kust rekening
  met dit verschil in positie. Installeer voor deze optie libaec vóór het
  bouwen (op de Mac eenmalig `brew install libaec`).
- **Open-Meteo (experimenteel)** kies je via **Geavanceerd → ICON-D2 → Downloadbron**.
  MyGrib onthoudt de keuze ook voor Eenvoudig. DWD blijft de standaard.
  Kies **Compact** of **Zeilen**, 12 tot 48 uur in stappen van 12 uur,
  met een interval van 1 of 3 uur. Voor extra gegevens kies je DWD.
  MyGrib haalt bij [Open-Meteo](https://open-meteo.com/) alleen de benodigde
  blokken voor je gebied op en bij DWD de roostercoördinaten. Elk blok bevat
  alle uren. Een kleiner gebied bespaart doorgaans meer data dan een kortere
  verwachting. De snelheid hangt ook af van de verbinding.
  MyGrib accepteert modelruns van maximaal 12 uur oud en maakt een GRIB2
  op een rooster van 0,02° met de dichtstbijzijnde punten. De grenzen worden
  naar buiten afgerond. Open-Meteo rondt waarden af. MyGrib telt de
  uurneerslag op voor de gekozen tijdstap. Bij een storing kun je zelf
  overschakelen op DWD. Brongegevens van DWD via Open-Meteo vallen onder
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
  Zie [installatie](INSTALL.md) als deze optie ontbreekt.
- **OpenSkiron · met EWAM-golven** gebruikt de [catalogus](https://github.com/chartcatalogs/gribcatalog)
  en [OpenSkiron](https://openskiron.org/). MyGrib weigert bestanden waarvan
  de naam wijst op een modelrun ouder dan 36 uur. Als de dienst niet bereikbaar
  is, kun je zelf voor DWD kiezen.

Controleer na het openen de referentietijd en de geldigheid van de verwachting.

Onder **Geavanceerd** vind je OpenGribs en de GFS-aanvraag per e-mail
via Saildocs. Een eigen bestand open je zoals gewoonlijk met **Bestand → Openen**.

### GRIB-bestanden in 1.0.0-beta.2

Kies **Bestand → HARMONIE · Euros Zeilen** voor de door
[Euros Zeilen](https://www.euroszeilen.utwente.nl/weer/grib/)
omgezette [KNMI-gegevens](https://www.knmidata.nl/open-data/harmonie)
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)). Kies een van
de acht gebieden en eventueel **Alleen wind**. MyGrib opent het bestand na
het opslaan. Controleer de referentietijd van de verwachting.

**Bestand → Recente GRIB-bestanden** toont de laatste 15 geopende bestanden.
**Uit lijst halen** laat het bestand op schijf staan. Sluit een geopend bestand
voordat je het via dit venster naar de prullenmand verplaatst.

De [OpenGribs-downloadserver](https://github.com/opengribs/XyGrib/issues/326)
meldde tijdens het testen een storing. Selecteer een gebied op de kaart en
kies **Bestand → GFS aanvragen via Saildocs**. Controleer de coördinaten en
verstuur de aanvraag zelf per e-mail. [Saildocs](https://www.saildocs.com/gribinfo)
ontvangt dan je e-mailadres en het gebied. Sla de bijlage op en open die in
MyGrib. De aanvraag betreft wind en luchtdruk op een raster van 0,5°,
elke drie uur tot 72 uur vooruit.

## Voorbeeld op het IJsselmeer

Open een GRIB-bestand voor het IJsselmeer en kies **Wind**. Sleep de
tijdlijn om te zien hoe de wind boven het meer en het omringende land
verandert. Klik met de rechtermuisknop op een punt langs je route en kies
**Meteotabel**. Selecteer **Zeilen** en vergelijk de lijnen voor wind en
windstoten. Bevat het bestand golfgegevens, bekijk dan ook de golfhoogte
voor dezelfde uren.

## Installeren op Apple Silicon

Deze bèta is ad-hoc ondertekend en niet door Apple genotariseerd.

1. Open de DMG en sleep MyGrib naar **Programma’s**.
2. Open MyGrib vanuit **Programma’s**. Als macOS de ontwikkelaar niet kan verifiëren, sluit dan de melding.
3. Vertrouw je de download? Ga dan naar **Systeeminstellingen → Privacy en beveiliging → Open toch** en bevestig. Open de app niet als macOS schadelijke software meldt.

Kies **Bestand → HARMONIE · Euros Zeilen** om een verwachting op te halen. Via Saildocs kun je per e-mail GFS-gegevens aanvragen.

CircleCI bouwt en test de Mac-versie op `master` en `release/beta-2`. GitHub Actions blijft handmatig beschikbaar.

## Bouwen en starten

[INSTALL.md](INSTALL.md) beschrijft de benodigde software, de bouwstappen
voor Apple Silicon en Linux, de optionele kustkaarten en het maken van een
DMG. Gebruik de instructies die bij jouw versie van de broncode horen.

## Licentie en auteurs

Je mag MyGrib verspreiden en aanpassen onder de **GNU General Public License,
versie 3 of naar keuze een latere versie** (`GPL-3.0-or-later`), zoals
gepubliceerd door de Free Software Foundation. MyGrib wordt geleverd
zonder garantie, ook wat betreft verkoopbaarheid of geschiktheid voor een
bepaald doel. Lees de [volledige licentie](LICENSE).

Behoud de oorspronkelijke vermeldingen, geef aan wat je wanneer hebt
gewijzigd en lever bij verspreiding van de app de bijbehorende broncode
volgens de GPL. Zie ook [auteurs](AUTHORS.md) en
[licenties van derden](THIRD_PARTY_NOTICES.md).

## Broncode bij releases

Gebruik voor een gepubliceerde versie de bijbehorende tag of commit op
[GitHub Releases](https://github.com/kwillems/MyGrib/releases). De macOS-workflow
maakt een broncodearchief van dezelfde commit als de DMG. Voeg bij publicatie
beide bestanden toe, samen met de benodigde broncode en licentieteksten van
afhankelijkheden. Zie de [controlelijst](THIRD_PARTY_NOTICES.md#before-distributing-a-binary).

## Eerdere versies

Lees de [oorspronkelijke Engelstalige versienotities](README.md#upstream-release-history)
voor de geschiedenis van XyGrib vóór deze fork.
