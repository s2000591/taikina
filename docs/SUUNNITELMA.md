# Taikina: suunnitelma (käyttäjän toiveet 5.12.2026)

Luova sampleri: viulujen venytys, padit, vokaalit. Ei monisamplepakettien soittoon.

## Moottorit (yhteinen rajapinta, uusia voi lisätä koskematta muuhun)
1. **CLASSIC** uudelleensamplaus (HQ / NORMAL / VINTAGE). *Tehty v0.1.0.*
2. **STRETCH** sävel ja aika erikseen: yksiääniselle PSOLA-tyyppinen, muulle phase vocoder; FORMANT pitää värin.
3. **GRAIN** rakeet: paikka (SCAN), tiheys, koko, hajonta, suunta.
4. **FREEZE** spektri jäädytetään SCAN-kohdasta, soi niin kauan kuin kosketinta pidetään; blur ja liukuma.
5. **RESYNTH** Panharmonium-tyyli: N voimakkainta osasäveltä oskillaattoreiksi (valittava aallonmuoto), glide,
   osasävelten venytys.

Yhteistä: **SCAN** (soittokohta, moduloitava kuin wavetable), **naksahdukseton looppi** (ristihäivytys, AUTO LOOP,
ping-pong; *tehty v0.1.0*), **FLATTEN** (verhon poisto, valinnainen; *tehty v0.1.0*).

## Modulaatio (joustava, ei modulaarinen)
- **3 verhoa ja 3 LFOa**, tyypit vaihdettavissa: ADSR / LFO-muodot, Kaikuverho (Oneshot, BOUNCE-pikavalinta),
  Ketjuverho, kaaos (Heiluri, Lorenz, Rungler, Kolme kappaletta), Logiikkakohina, Trancegaten kuvio,
  uusi **askelsekvensseri** (1-32 askelta, liukuma, tahdistus, satunnaistus; kirjastoon).
- **Modulaatiomatriisi** 8 riviä (lähde, kohde, määrä), **2-4 makroa**.

## Efektit
4 paikkaa, mikä tahansa kirjaston efekti, järjestys vedettävissä.

## Käyttöliittymä
Pumin näköinen (päätetyyli, vaihdettavat teemat), mutta **helppo**: pääsivulla olennainen, toisella sivulla
matriisi ja efektien tarkat säädöt. Moottorikohtaiset säätimet vaihtuvat moottorin mukana.
Uudet ominaisuudet NEW-merkillä (kuten Pumissa) ensimmäisen version jälkeen.
