# Taikina: suunnitelma (käyttäjän toiveet 5.12.2026)

Luova sampleri: viulujen venytys, padit, vokaalit. Ei monisamplepakettien soittoon.

## Moottorit (yhteinen rajapinta, uusia voi lisätä koskematta muuhun)
1. **CLASSIC** uudelleensamplaus (HQ / NORMAL / VINTAGE). *Tehty v0.1.0.*
2. **STRETCH** sävel ja aika erikseen: yksiääniselle PSOLA-tyyppinen, muulle rakeinen; FORMANT pitää värin. *Tehty v0.1.0.*
3. **GRAIN** rakeet: paikka (SCAN), tiheys, koko, hajonta, suunta. *Tehty v0.1.0.*
4. **FREEZE** spektri jäädytetään SCAN-kohdasta, soi niin kauan kuin kosketinta pidetään; blur ja liukuma. *Tehty v0.1.0.*
5. **RESYNTH** Panharmonium-tyyli: N voimakkainta osasäveltä oskillaattoreiksi (valittava aallonmuoto), glide,
   osasävelten venytys. *Tehty v0.1.0.*

Yhteistä: **SCAN** (soittokohta, moduloitava kuin wavetable), **naksahdukseton looppi** (ristihäivytys, AUTO LOOP,
ping-pong; *tehty v0.1.0*), **FLATTEN** (verhon poisto, valinnainen; *tehty v0.1.0*).

## Modulaatio (joustava, ei modulaarinen)
- **3 verhoa ja 3 LFOa**, tyypit vaihdettavissa: ADSR / LFO-muodot, Kaikuverho (Oneshot, BOUNCE-pikavalinta),
  Ketjuverho, kaaos (Heiluri, Lorenz, Rungler, Kolme kappaletta), Logiikkakohina, Trancegaten kuvio,
  uusi **askelsekvensseri** (1-32 askelta, liukuma, tahdistus, satunnaistus; kirjastoon).
- **Modulaatiomatriisi** 8 riviä (lähde, kohde, määrä), **2-4 makroa**.
- *Tehty v0.1.0:* ENV-tyypit ADSR (LOOP), BOUNCE, CHAIN; LFO-tyypit perusaallot, S&H, DRIFT, STEP SEQ (kirjaston
  Askeleet), BOUNCE, PENDULUM, LORENZ, RUNGLER, 3-BODY; matriisi VIA-skaalauksella; 4 makroa.
  Myöhemmin: Logiikkakohina ja Trancegaten kuviot LFO-tyypeiksi, ehkä äänikohtaiset LFO:t.

## Efektit
4 paikkaa, mikä tahansa kirjaston efekti, järjestys vedettävissä.
*Tehty v0.1.0:* 17 efektiä kolmella yleisellä säätimellä (A, B, C) ja MIXillä, järjestys MOVE-napeilla.
Myöhemmin: lisää kirjaston efektejä (spektriefektit, radiot, oudot), efektikohtainen tarkempi sivu.

## Käyttöliittymä
Pumin näköinen (päätetyyli, vaihdettavat teemat), mutta **helppo**: pääsivulla olennainen, toisella sivulla
matriisi ja efektien tarkat säädöt. Moottorikohtaiset säätimet vaihtuvat moottorin mukana.
Uudet ominaisuudet NEW-merkillä (kuten Pumissa) ensimmäisen version jälkeen.

## v0.2.0 (21.12.2026, käyttäjän toive: C64-samplemoodi, luovat ominaisuudet, äänenmuokkaus ja venytys)
Tehty: C64 DIGI, CYCLIC, STRETCH POLY + KEEP HITS, SLICE, EDIT / RESAMPLE / UNDO / EXPORT (ks. README).

**C64 DIGIn lisenssi:** Sid-pluginin reSIDfp on GPL:ää. Taikina käyttää omaa mallia (`Source/C64Digi.h`), joten Taikina voi
jäädä suljetuksi. Älä kopioi tänne koodia Sid-reposta. Tiedostossa ei ole riippuvuuksia: sen voi siirtää kirjastoon.

## v0.3.0 (21.12.2026): kaikki kahdeksan ideaa toteutettu
FEEDBACK-rakeet, MORPH, WARP, SLICE PATTERN, spektrimuokkaus, C64-lisät (DELTA, SID TONE, presetit), KEEP FORMANT ja FIT.
Samalla moottori käytiin läpi; korjaukset ovat READMEssä. Rajoituksia: FIT olettaa 4/4-tahdin; FREEZE ja MORPH ovat monoja ja
niissä on 2048 näytteen viive; KEEP HITSin ajoitus ei ole tarkka, jos WARP-merkki osuu iskujen väliin.

## v0.4.0 (22.12.2026): "uusin silmin" -kierros
Mitattu (testikone, 16 ääntä, 128 näytteen lohkot, osuus yhdestä ytimestä): CLASSIC ilman suodinta 3 %, Moog 32-36 %,
IR3109 66-72 %, VCS3 ja Polivoks yli 100 %. Siksi FILTER ON / OFF. Automaattista ohitusta "suodin täysin auki" ei tehty:
suotimet eivät ole auki-asennossakaan läpinäkyviä (Moog -3,8 dB / 8 kHz, SEM -10 dB koko kaistalla), joten ohitus muuttaisi
sointia kesken soiton.
Tehty: FILTER ON / OFF, FB FILTER, REC, EXPORT SLICES + GROOVE MIDI, MUTATE, makrot presetteihin, stereo FREEZE / MORPH,
B:n ääriviiva, taustatyöt, 60 s:n rajan korjaus.
Tekemättä: KEEP FORMANTin kuormapiikit (FFT pitäisi jakaa usealle lohkolle); C64Digi.h:n vienti Sid-pluginin DIGI-kanavaksi
(odottaa Sidin 0.4.0:aa, jossa rekisterien kirjoitustahti tihennetään).

## Ideoita seuraavaksi (Clauden ehdotuksia, käyttäjä ei ole valinnut)
1. Kuviolle askelkohtainen sävel ja todennäköisyys. 2. Omat presetit levylle. 3. LFO-tyypeiksi Logiikkakohina ja
Trancegaten kuviot. 4. MORPHille iskut erikseen (terävät transientit). 5. Suodin kerran per ääni monolle samplelle
(puolittaisi suotimen kuorman). 6. KEEP FORMANTin FFT jaettuna usealle lohkolle.
