# V76 Vintage Channel Strip

Channel strip VST3 / AU (C++17, JUCE 8.0.9) che ricostruisce il comportamento di un
preamp valvolare stile **610** seguito da un limiter FET stile **1176LN**, come nel
6176. Il motore DSP è in 64 bit, fisicamente informato (triodi di Koren, trasformatori
con saturazione del flusso, FET in zona triodo, compressione a feedback) e misurato
con un banco di test incluso.

> Progetto indipendente: non è un prodotto Universal Audio, non usa loghi né grafica UA.
> "610", "1176", "6176" sono marchi di Universal Audio, Inc., citati solo per descrivere il riferimento.

![GUI](docs/gui_preview.png)

## Contenuto

| Cartella | |
|---|---|
| `Source/dsp/` | Motore DSP indipendente da JUCE (oversampler, triodi, trasformatori, preamp 610, limiter 1176, engine) |
| `Source/` | Plug-in JUCE: parametri, preset, A/B, undo/redo, stato, editor |
| `Source/gui/` | Look and feel e controlli disegnati in codice (nessuna immagine bitmap) |
| `tests/DspTests.cpp` | Banco di misura (50 test) — si compila anche senza JUCE |
| `tests/plot_results.py` | Grafici dei risultati |
| `tools/` | Host di test VST3 e generatore di screenshot (solo sviluppo) |
| `docs/SIGNAL_FLOW.md` | Ricerca sull'hardware, modello di ogni blocco, limiti |
| `docs/measurements/` | Risultati misurati (CSV, riepilogo, grafico) |
| `.github/workflows/build.yml` | Build automatica Windows (VST3) e macOS (VST3 + AU) |

## Compilare

### Windows (per FL Studio)
Serve Visual Studio 2022 con "Sviluppo di applicazioni desktop con C++", CMake ≥ 3.22 e Git.

```bat
build_windows.bat
```
JUCE 8.0.9 viene scaricato automaticamente. Il plug-in finisce in
`build\V76ChannelStrip_artefacts\Release\VST3\V76 Vintage Channel Strip.vst3`.

### Senza compilare in locale: GitHub Actions
Carica la cartella in un repository GitHub: il workflow `Build V76 Vintage Channel Strip`
compila Windows e macOS, esegue il banco di misura e pubblica gli artifact
`V76-Windows-VST3` e `V76-macOS-VST3-AU` (scheda *Actions* → ultima esecuzione → *Artifacts*).

### macOS / Linux
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```
Opzioni: `-DV76_JUCE_PATH=/percorso/JUCE` (JUCE locale), `-DV76_BUILD_STANDALONE=ON`,
`-DV76_BUILD_TESTS=OFF`.

## Installare in FL Studio
1. Copia la cartella `V76 Vintage Channel Strip.vst3` in `C:\Program Files\Common Files\VST3\`.
2. FL Studio → *Options → Manage plugins → Find installed plugins*.
3. Il plug-in compare come **V76 Vintage Channel Strip** (produttore *V76 Audio*), tra gli effetti.

## Controlli

**TUBE PREAMP** — POWER (relè in/out), INPUT Mic/Line/Hi-Z (Mic = ~+30 dB di guadagno
valvolare: con materiale già registrato satura molto, usa PAD o IN TRIM), IMPEDANCE
(Mic 2 kΩ/500 Ω, Hi-Z 2,2 MΩ/47 kΩ), PAD −15, POLARITY, LOW CUT 50/80/120 Hz
(aggiunta: non esiste sull'hardware), GAIN −10…+10 (controreazione dello stadio 1),
LEVEL (interstadio), EQ LOW 70/100/200 Hz e HIGH 4,5/7/10 kHz a ±1,5/3/4,5/6/9 dB.
Trucco classico: GAIN alto + LEVEL basso = più saturazione del primo stadio.

**FET LIMITER** — INPUT (attenuatore in dB: decide quanta compressione), OUTPUT
(make-up, non cambia la compressione), ATTACK OFF/1…7 (800 µs → 20 µs; OFF = nessuna
compressione ma colore del circuito), RELEASE 1…7 (1,1 s → 50 ms), RATIO
BP/1/4/8/12/20/ALL.

**Meter** — VU con balistica IEC (99 % in 300 ms, ~1 % di overshoot): PREAMP e
LIMITER (GR / PRE / COMP); LED digitali IN/OUT con peak hold; calibrazione VU (0 VU =
−24…−8 dBFS, default −18).

**Servizio** — ROUTING Pre>Comp (Join, come l'hardware) o Comp>Pre, LIMITER LOAD
15k/600R (interruttore posteriore dell'hardware), LINK stereo, AUTO GAIN (compensa il
guadagno statico di tutti i controlli, non la riduzione di guadagno, per confronti a
livello), NOISE (fruscio analogico realistico, default spento), MIX (dry allineato alla
latenza: compressione parallela senza filtraggio a pettine), IN/OUT TRIM.

**Barra superiore** — browser preset (fabbrica per categoria + utente), SAVE,
A/B con copia, UNDO/REDO, oversampling 1×/2×/4×/8×/16× (default 4×).

## Preset di fabbrica
Vocal Warmth, Vocal Presence, Aggressive Rap Vocal, Hyperpop Vocal, Smooth Vocal
Compression, All Buttons In Vocal, Vintage Radio Vocal, Tube Saturation, Analog Color,
Clean Preamp, Bass Tightener, Bass Warmth, Punchy Drums, Drum Bus Glue, Guitar Warmth,
Acoustic Guitar, Piano, Heavy Compression (+ Default). Sono impostazioni originali
create per questo modello: i preset UA non sono pubblicamente disponibili.
I preset utente si salvano come `.v76preset` (XML) in
`%APPDATA%\V76 Audio\V76 Channel Strip\Presets` (Windows).

## Verifica eseguita
* **Banco DSP**: 50/50 test superati (risposta, EQ, THD/THD+N, IMD, curve statiche,
  attack/release, aliasing, link stereo, frequenze 44,1–192 kHz, CPU, stabilità).
  Grafico: `docs/measurements/measurements_overview.png`.
* **VST3 compilato e caricato** da un host di test JUCE (anche con AddressSanitizer):
  layout mono/stereo, tutte le frequenze × blocchi da 1 a 4096 campioni con
  automazione casuale, stato salvato/ripristinato identico, 19 programmi, latenza
  dichiarata con dry allineato a errore 0, bypass del DAW compensato in latenza,
  elaborazione a 64 bit, creazione dell'editor.
* CPU misurata su una vCPU cloud lenta (stereo, 48 kHz): 2× ≈ 7 %, 4× ≈ 14 % di un core.
  Su un PC desktop moderno è tipicamente 2–3 volte meno. Usa 2× se hai molte istanze.

## Limiti dichiarati
* Nessun confronto con un 6176 reale o con registrazioni di riferimento: le
  calibrazioni seguono le specifiche pubblicate, non un null test con l'hardware.
  Dettagli in `docs/SIGNAL_FLOW.md`.
* Il binario Windows non è stato compilato in questo ambiente (Linux): il codice è
  stato compilato e testato come VST3 Linux con lo stesso JUCE; la build Windows passa
  da `build_windows.bat` o da GitHub Actions.
* La modalità ABI è comportamentale; l'isteresi dei trasformatori non è modellata.

## Licenze
JUCE: AGPLv3 o licenza commerciale JUCE (gratuita sotto la soglia di fatturato
prevista da JUCE). Font Anton e Fira Sans: SIL Open Font License (`Resources/fonts`).
