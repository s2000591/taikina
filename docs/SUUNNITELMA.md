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

## Ideoita seuraavaksi (Clauden ehdotuksia, käyttäjä ei ole vielä valinnut)
1. **FEEDBACK-rakeet:** GRAINin ulostulo takaisin omaan lukupuskuriin (sävelsiirto kierroksella): pilvi, joka kasvaa itsestään.
2. **MORPH kahden samplen välillä:** toinen sample B, spektrit sulautuvat (haukku -> pad), kohteena matriisissa.
3. **Venytysmerkit:** aaltomuotoon vedettävät merkit, joiden välit venyvät eri tavalla (piirrettävä aika).
4. **SLICE-kuvio:** STEP SEQ valitsee palan ja sen suunnan, yhdestä koskettimesta soi uusi rytmi (host-tahdissa).
5. **Spektrin muokkaus:** kohinan ja sävelen erotus (vain henkäys / vain sävel), spektrin sumennus ja portti.
6. **C64-lisät:** kolmen SID-äänen "vuoto" digin alle, 1-bittinen delta-toisto, valmiit pelisoundi-presetit.
7. **Formantit sointuihin:** FORMANT toimii nyt vain MELODICissa.
8. **HOST SYNC:** samplen pituus tahteina, SPEED lasketaan temposta.
