# Taikina

Luova sampleri (VST3, Windows). Yksi sample, monta tapaa soittaa sitä: venytä viuluja, jäädytä padeja,
rakenna vokaalista urkuja. Ei ole tarkoitettu isojen monisamplepakettien soittamiseen.

Signaalitie: **SAMPLE → MOOTTORI → SUODIN → VCA → efektit**. Johdotus on kiinteä, mutta jokaisen osan tyypin
voi vaihtaa (moottori, suodin, verhojen ja LFOjen tyypit, efektipaikat).

## Kevennys (v0.5.1)

Uudempi kirjasto: suotimet, säröt ja osa kaiuista ovat kevyempiä, ja ääni on ennallaan. 400 koetta on bitilleen samoja (ilman ladattua samplea). Mittaukset ovat [kirjaston kuormamittauksissa](https://github.com/s2000591/kirjasto/blob/main/docs/Kuorma.md). Ei kokeiltu DAWissa.

## Uutta (v0.5.0)

- **Efektimoduuli** (FX-sivun alaosa): kirjaston viisi paikkaa väri, liike, outo, viive ja kaiku, yhteensä 63 efektiä.
  Sama moduuli kuin Kohtauksessa ja Pallomeressä. Ketjussa neljän vanhan FX-paikan jälkeen; oletuksena pois, jolloin ääni
  menee läpi bittitarkasti. Tallentuu projektiin, kulkee RESAMPLE WITH FX:n ja UNDOn mukana, ja presetti voi asettaa sen.
  Moduulin säätimet eivät (vielä) ole modulaatiomatriisin kohteita, mutta isännästä ne voi automatisoida.
- **AMIGA** (MODE): sample kuin tracker-levykkeellä: 8 bittiä, matala SAMPLE RATE, sävel lukunopeutta muuttamalla ilman
  pehmennystä. MODEL A500 (lämmin alipäästö) tai A1200 (kirkas), LED FILTER, HOT SAMPLING ja STEREO: SAMPLE tai MONO.
  Kovaa vasen-oikea-stereota ei ole tarkoituksella. Näyttää, mahtuuko sample 880 kt:n levykkeelle. Oma malli (`Source/Amiga.h`).
- Uudet presetit ryhmissä AMIGA ja MODULE. Kirjasto päivitetty; vanhat moottorit ja suotimet soivat ennallaan.

## Uutta (v0.4.0)

- **FILTER ON / OFF.** Suodin oli raskain osa koko pluginia (16 äänellä moninkertainen kuorma moottoriin verrattuna), eikä
  sitä voinut ohittaa. Uudessa instanssissa OFF; kytkeytyy itsestään päälle, kun suotimen säätöön kosketaan (myös
  automaatiolla). Vanhat projektit avautuvat suodin päällä. Huom: oletus-Moog 18 kHz:ssä vaimensi 8 kHz:ää noin 4 dB,
  joten OFF soi kirkkaammin.
- **FB FILTER** (GRAIN): takaisinkytkennän kierros kulkee suotimen läpi: pilvi tummuu tai jää soimaan resonanssilla.
- **REC**: äänitys Taikinan sisääntulosta suoraan sampleksi (alkaa ensimmäisestä äänestä, enintään 60 s). Plugin sai tätä
  varten stereosisääntulon; isännässä ääni pitää reitittää siihen. Standalone käyttää äänilaitteen sisääntuloa.
- **EXPORT SLICES + GROOVE MIDI** (EDIT): palat numeroituina WAVeina omaan kansioonsa (Musiikki/Taikina/<nimi> slices NN)
  ja iskujen ajoitus MIDI-tiedostona isännän tempossa.
- **MUTATE** (PRESETS): muuntelee soiton säätöjä vähän tai paljon; UNDO palauttaa. Presetteihin on kytketty makrot
  (nimen lopussa [M1 ..., M2 ...]).
- **FREEZE ja MORPH ovat stereoita** (kanavien voimakkuuserot säilyvät, vaiheet yhteiset). MORPHissa sample B näkyy
  ääriviivana aaltomuodon päällä.
- EDIT-toiminnot ja RESAMPLE lasketaan taustalla: ikkuna ei jäädy, tilarivi kertoo kun valmista.

**Korjattu**
- FREEZE, RESYNTH, MORPH ja KEEP FORMANT tunsivat samplesta vain ensimmäiset 60 s, ja STRETCH MELODIC 120 s. Nyt koko sample
  (yli 60 s:n samplessa spektrikehyksiä on harvemmassa, muisti pysyy samana).
- Tiheä GRAIN kevyemmäksi (ikkunan kosini rekursiolla): 200 raetta/s x 300 ms, 16 ääntä: noin 30 % vähemmän kuormaa.

**Tiedossa:** KEEP FORMANT laskee jokaiselle rakeelle FFT:n kerralla, joten monen äänen sointu voi aiheuttaa kuormapiikin.
VCS3-, Polivoks- ja MS-20-suotimet ovat hyvin raskaita 16 äänellä.
## Uutta (v0.3.1)

- Suodinlistan loppuun **Kuikka LP** (kirjaston uusi suodin): alipäästö, jonka resonanssi on kaksi huippua kvintin päässä
  toisistaan. **CHARACTER** on Varjo, joka tuo ohueen ääneen matalan pohjan. Varjo kuuluu, kun rajataajuus on kolme kertaa
  soivan sävelen taajuus: KEY 100 % ja CUTOFF noin 785 Hz, kun sample soi omassa sävelessään C4:llä.
  Tarkemmin: kirjaston `docs/kuikka.md`.
- Vanhat suotimet, niiden tasot ja tallennetut projektit ennallaan.

## Uutta (v0.3.0)

- **MORPH** (MODE): sulautuu **sample B**:hen (LOAD B tai EDIT > USE THIS SAMPLE AS B). BLEND, MULTIPLY (yhteiset taajuudet)
  ja VOCODE (B soi A:n puheella). B virittyy A:n säveleen.
- **FEEDBACK** ja **FB PITCH** (GRAIN): pilvi syö omaa ulostuloaan ja kasvaa yli noin 60 %:ssa; +12 = nouseva shimmer.
- **WARP**: aaltomuotoon merkit (tuplaklikkaus), joiden välit kulkevat eri nopeuksilla (veto ylös / alas).
- **FIT**: S - E kestää valitut iskut tai tahdit isännän tempossa.
- **PATTERN** (SLICE): yksi kosketin soittaa piirrettyä kuviota paloista isännän tahdissa: tauot, sidokset, takaperin.
- **KEEP FORMANT** (STRETCH POLY): soinnut ja kuorot säilyttävät värinsä sävelen muuttuessa.
- **C64 DIGI**: 1-bittinen DELTA-piiri ja **SID TONE**, jota digi heiluttaa samalla voimakkuusrekisterillä.
- **EDIT**: KEEP TONE, KEEP HITS, SPECTRAL GATE ja SPECTRAL BLUR. **PRESETS**: 17 lähtökohtaa ja INIT.
- RESAMPLE äänittää myös PATTERNin. Matriisin uudet kohteet MORPH ja FEEDBACK.

**Korjattu** (jokaiselle on nyt oma testi `engine_test`issä)
- REVERSE ja negatiivinen SPEED olivat mykkiä STRETCHissä, GRAINissa ja CYCLICissa.
- Loopin eteen jäävä alku ei kuulunut venytysmoottoreissa.
- Suodin oli VCA:n jälkeen: resonanssi soi läpi verhon ja katkesi naksahtaen. Nyt SUODIN -> VCA kuten dokumentoitu.
- Mono- ja vähä-ääninen soitto jätti nopeilla nuoteilla ylimääräisiä ääniä soimaan.
- STRETCH MELODIC pyöristi perusjaksot näytteisiin: ylös viritettynä rahinaa (-21 dB, nyt -57 dB) ja epävireisyyttä.
- Loopin XFADE: aukko, kun LOOP START oli lähellä nollaa, ja +3 dB:n pullistuma samanvaiheisessa saumassa.
- Iskujen alusta katosi 2 ms:n häivytys (terävän iskun huippu 0,33 -> 0,86).
- GRAIN hiljeni ja aukeili, kun DENSITY x SIZE ylitti 48 raetta.
- SLICE-palat vuotivat seuraavaan palaan; CYCLIC naksahti lopussa.
- SUSTAIN 0 -äänet vapautuvat; samplen vaihto häivyttää vanhat äänet; ikkunan sulkeminen tiedostovalitsimen aikana ei kaada.

## Uutta (v0.2.0)

- **C64 DIGI** (MODE): sample soi kuin C64-pelin `$D418`-digit: 4 bittiä (1-8), RATE 1-22 kHz, CHIP 6581 / 8580 / PWM /
  CLEAN, CLOCK KEY tai FIXED, CRUNCH, BADLINES (kuvapiirin ajoitusrätinä) ja HISS. Oma malli (`Source/C64Digi.h`),
  ei emulaattorikoodia.
- **CYCLIC** (MODE): vanhan samplerin metallinen aikavenytys: CYCLE, SMOOTH ja TUNED BUZZ (surina soi vireessä).
- **STRETCH** sai TYPEn: MELODIC (entinen), **POLY** (soinnut, rummut, loopit; rakeet kohdistetaan aaltomuotoon) ja
  AUTO. **KEEP HITS** soittaa iskut sellaisinaan ja venyttää vain välit, kesto on silti tarkasti SPEEDin mukainen.
- **SLICE**: sample paloina koskettimilla iskuista (HITS) tai tasavälein (GRID), kaikilla moottoreilla. SHUFFLE arpoo.
- **EDIT**: CROP, TRIM SILENCE, NORMALIZE, FADE EDGES, REVERSE, SEAMLESS LOOP, EXTREME STRETCH x4 / x8 / x16,
  **RESAMPLE** (nykyinen ääni uudeksi sampleksi, säädöt nollautuvat) ja EXPORT WAV (Musiikki/Taikina, juokseva numero).
  **UNDO** palauttaa samplen ja säädöt. Muokattu sample tallentuu projektin sisään.
- Matriisin uudet kohteet DIGI RATE, DIGI BITS ja CYCLE. Aaltomuodossa näkyy soittokohta.

**Muuttunut soitto:** STRETCH AUTO käyttää rummuille ja soinnuille uutta POLYa, joten ne soivat eri tavalla kuin v0.1.0:ssa.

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

**Suodin**: kaikki kirjaston suotimet (Suotimet.h, mm. Moog, MS-20, MRG LPF/a, SEM, Z-plane, Kuikka LP)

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
ui_mod.png, ui_env1.png, ui_fx.png, ui_c64.png, ui_stretch.png, ui_pattern.png, ui_warp.png, ui_morph.png, ui_grain.png, ui_filter.png ja ui_cyclic.png).
