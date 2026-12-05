# Taikina

Luova sampleri (VST3, Windows). Yksi sample, monta tapaa soittaa sitä: venytä viuluja, jäädytä padeja,
rakenna vokaalista urkuja. Ei ole tarkoitettu isojen monisamplepakettien soittamiseen.

Signaalitie: **SAMPLE → MOOTTORI → SUODIN → VCA → efektit**. Johdotus on kiinteä, mutta jokaisen osan tyypin
voi vaihtaa (moottori, suodin, verhojen ja LFOjen tyypit, efektipaikat).

## Tila (v0.1.0)

**Moottorit** (MODE)
- **CLASSIC** uudelleensamplaus (HQ sinc / NORMAL / VINTAGE), START / END, REVERSE, sävelen tunnistus (AUTO ROOT)
- **STRETCH** sävel ja aika erikseen (TD-PSOLA perusjaksojen merkeistä), SPEED, FORMANT
- **GRAIN** rakeiden pilvi: SIZE, DENSITY, SPRAY, PITCH RND, PAN RND, REVERSE
- **FREEZE** spektrin jäädytys (huippulukittu vaihevokooderi): BLUR, SHIMMER
- **RESYNTH** Panharmonium-henkinen oskillaattoripankki: PARTIALS, WAVE, GLIDE, STRETCH, SLICE
- Kaikissa paitsi CLASSICissa **SCAN** (lukukohta, moduloitava) ja SPEED (0 = paikallaan)

**Sample**
- **Looppi** FORWARD (ristihäivytys saumassa) tai PING-PONG; **AUTO LOOP** hakee saumattomat kohdat
  (sävelkorkeisella samplella kokonaiset värähtelyjaksot)
- **FLATTEN** (valinnainen): samplen oman voimakkuusverhon poisto, AMOUNT ja KEEP ATTACK

**Suodin**: kaikki kirjaston suotimet (Suotimet.h, mm. Moog, MS-20, MRG LPF/a, SEM, Z-plane)

**Modulaatio** (MOD-sivu)
- **ENV 1-3**: ADSR (LOOP), **BOUNCE** (Kaikuverho: isku ja kiihtyvät kaiut), **CHAIN** (Ketjuverho). ENV 1 = VCA,
  ENV 2 = suodin (FILTER ENV 2) ja matriisi, ENV 3 vapaa
- **LFO 1-3**: SINE, TRIANGLE, SAW UP / DOWN, SQUARE, S&H, DRIFT, **STEP SEQ** (1-32 askelta, piirrettävä, GLIDE),
  BOUNCE, kaaos: PENDULUM, LORENZ, RUNGLER, 3-BODY. SYNC isännän tempoon, RETRIG, FADE IN
- **Matriisi** 8 riviä: FROM × AMOUNT → TO (× VIA). Lähteet: verhot, LFO:t, velocity, nuotti, mod wheel,
  aftertouch (myös poly), random, makrot. Kohteet: PITCH, SCAN, SPEED, FORMANT, START, CUTOFF, RESO, DRIVE,
  CHARACTER, AMP, PAN, rakeiden ja RESYNTHin säädöt, FX A ja FX MIX
- **4 makroa**

**Efektit** (FX-sivu): 4 paikkaa sarjassa, järjestys vaihdettavissa (MOVE). DRIVE, CHORUS (Juno), ENSEMBLE,
FLANGER, DELAY, TAPE DELAY, GRAIN DELAY, ROOM, HALL, PLATE, BLOOM, BLACK HOLE, SPECTRAL, COMPRESSOR, EQ,
FREQ SHIFT, TRANCEGATE (kaikki kirjastosta)

**Ulkoasu**: Pumin päätetyyli ja kaikki teemat (kirjaston ui/Teemat.h), sivut MAIN / MOD / FX

## Käyttö

Pudota äänitiedosto ikkunaan tai paina LOAD. Aaltomuodosta voi vetää S / E (soittoalue) ja LS / LE (looppi).
MOD-sivulla STEP SEQ -kuvion voi piirtää hiirellä (oikea klikkaus = satunnainen kuvio, rampit, tyhjennys).
Riveillä: vedä (shift = tarkka), tuplaklikkaus = oletus, valinnoissa klikkaus vasemmalle / oikealle tai oikea
klikkaus = lista, rulla.

## Käännös

Windows-julkaisu tehdään GitHub Actionsilla (nosta versio CMakeLists.txt:ssä). Paikallisesti:

    git submodule update --init
    cmake -B build && cmake --build build --config Release
    cmake -B build-test -DTK_BUILD_TESTS=ON && cmake --build build-test && build-test/engine_test

Testit ja kuvakaappaukset JUCEn kanssa: `-DTK_BUILD_SHOT=ON`, sitten `UiShot .` (tekee ui.png, ui_neon.png, ui_resynth.png,
ui_mod.png, ui_env1.png ja ui_fx.png).
