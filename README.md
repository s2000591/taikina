# Taikina

Luova sampleri (VST3, Windows). Yksi sample, monta tapaa soittaa sitä: venytä viuluja, jäädytä padeja,
rakenna vokaalista urkuja. Ei ole tarkoitettu isojen monisamplepakettien soittamiseen.

Signaalitie: **SAMPLE → MOOTTORI → SUODIN → VCA → efektit**. Johdotus on kiinteä, mutta jokaisen osan tyypin
voi vaihtaa (moottori, suodin, verhojen ja LFOjen tyypit, efektipaikat).

## Tila (v0.1.0)

- **CLASSIC**-moottori: uudelleensamplaus (HQ sinc / NORMAL / VINTAGE), START / END, REVERSE, sävelen tunnistus (AUTO ROOT)
- **Looppi**: FORWARD (ristihäivytys saumassa) tai PING-PONG; **AUTO LOOP** hakee saumattomat kohdat
  (sävelkorkeisella samplella kokonaiset värähtelyjaksot)
- **FLATTEN** (valinnainen): samplen oman voimakkuusverhon poisto, AMOUNT ja KEEP ATTACK
- Suodin: kaikki kirjaston suotimet (Suotimet.h), ENV 1 (VCA), ENV 2 (suodin)
- Pumin päätetyyli ja kaikki teemat (kirjaston ui/Teemat.h)

Tulossa: STRETCH, GRAIN, FREEZE, RESYNTH, 3 verhoa ja 3 LFOa tyyppeineen (Kaikuverho / BOUNCE, Ketjuverho,
kaaos, askelsekvensseri), modulaatiomatriisi ja makrot, 4 efektipaikkaa kirjastosta. Suunnitelma: docs/SUUNNITELMA.md.

## Käyttö

Pudota äänitiedosto ikkunaan tai paina LOAD. Aaltomuodosta voi vetää S / E (soittoalue) ja LS / LE (looppi).
Riveillä: vedä (shift = tarkka), tuplaklikkaus = oletus, valinnoissa klikkaus vasemmalle / oikealle tai oikea
klikkaus = lista, rulla.

## Käännös

Windows-julkaisu tehdään GitHub Actionsilla (nosta versio CMakeLists.txt:ssä). Paikallisesti:

    git submodule update --init
    cmake -B build && cmake --build build --config Release
    cmake -B build-test -DTK_BUILD_TESTS=ON && cmake --build build-test && build-test/engine_test

Testit ja kuvakaappaukset JUCEn kanssa: `-DTK_BUILD_SHOT=ON`, sitten `UiShot .` (tekee ui.png ja ui_neon.png).
