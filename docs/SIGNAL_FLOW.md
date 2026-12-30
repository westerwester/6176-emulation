# V76 — Architettura del 6176 e modello DSP

Questo documento raccoglie (1) cosa è pubblicamente documentato sull'hardware di
riferimento, (2) come ogni blocco è stato modellato e (3) dove il modello è
stimato invece che misurato. "610", "1176", "6176" e "Universal Audio" sono
marchi di Universal Audio, Inc. V76 è un progetto indipendente, non affiliato e
non approvato da UA: i nomi sono usati solo per descrivere che cosa si emula.

## 1. Hardware di riferimento (fonti pubbliche)

| Sezione | Dato pubblicato | Fonte |
|---|---|---|
| 610-B | Una 12AX7A e una 6072A per canale; due stadi a triodo single-ended in classe A; controreazione variabile su entrambi gli stadi (regola guadagno, distorsione e risposta); ingressi e uscite a trasformatore | Manuale 6176 (UA 65-0013) |
| 610-B | Impedenza mic selezionabile 500 Ω / 2 kΩ; Hi-Z 47 kΩ / 2,2 MΩ; pad −15 dB; risposta 20 Hz–20 kHz +0/−1 dB; uscita max +20 dBm | Manuale 6176 |
| 610-B (plug-in UA) | Mic aggiunge circa 30 dB di guadagno a valvola rispetto a Line; Gain a 5 posizioni −10/−5/0/+5/+10 dB; EQ LO 70/100/200 Hz, HI 4,5/7/10 kHz, ±1,5/3/4,5/6/9 dB; l'EQ "feedback-style" influenza la distorsione dello stadio d'uscita | Manuale UA 610 Collection |
| 1176LN | FET come gamba inferiore di un partitore prima di uno stadio preamplificatore; compressione di tipo feedback; stadio d'uscita classe A su trasformatore con avvolgimenti di controreazione | Manuale 6176 |
| 1176LN | Attack 20–800 µs (orario = più veloce), tutto antiorario = compressore OFF; release 50 ms–1,1 s; ratio BP / 1 / 4 / 8 / 12 / 20 / All; guadagno 40 dB; THD < 0,5 % con limitazione (release 1,1 s) | Manuale 6176, manuali UA 1176 |
| 1176LN | Rapporti più alti = soglia più alta; tempi di attack che variano leggermente col ratio | Manuali UA 1176 |
| Routing | Split (sezioni indipendenti) / Join (610 → 1176) | Manuale 6176 |

Il 6176 hardware **non ha** un filtro low cut: in V76 è un'aggiunta richiesta nel
brief, segnalata come tale nell'interfaccia.

## 2. Flusso del segnale in V76

```
in ─ trim ─ polarità ─ [oversampling 1×…16×, FIR half-band a fase lineare]
   ├─ JOIN:    PREAMP 610 ─► LIMITER 1176
   └─ REVERSE: LIMITER 1176 ─► PREAMP 610
   ─ [downsampling] ─ auto-gain ─ mix wet/dry (dry ritardato esattamente della latenza) ─ trim out
```

Tutto il motore lavora in `double` ed è indipendente da JUCE (`Source/dsp/`):
lo stesso codice gira nel plug-in e nel banco di misura.

### Livelli analogici
−18 dBFS (sinusoide, picco) = +4 dBu = 0 VU. Ogni blocco lavora in volt su
questa linea virtuale, quindi le soglie di saturazione sono espresse in unità
fisiche (volt sulla griglia, V·s nel nucleo del trasformatore).

### Preamp 610
1. **Selettore d'ingresso** con commutazione a relè senza click (dissolvenza di 4 ms).
   * Mic: pad −15 dB → trasformatore microfonico +10 dB (2 kΩ) o +8,3 dB (500 Ω).
     Il carico cambia anche la risonanza HF del trasformatore (2 kΩ: 42 kHz, Q 1,1;
     500 Ω: 70 kHz, Q 0,55) e l'angolo LF.
   * Line: pad di linea −20 dB → trasformatore di linea.
   * Hi-Z: diretto in griglia; 47 kΩ simula il carico di un pickup passivo (passa-basso dolce).
2. **Stadio 1 – 12AX7A** (B+ 250 V, Rp 100 kΩ, Rk 1,5 kΩ bypassato). Equazione di
   Koren, retta di carico risolta offline (tabella Hermite 4096 punti), conduzione di
   griglia secondo la legge di Child (k·(Vgk−Von)^1,5) sulla resistenza di sorgente,
   condensatore di catodo che fa derivare il bias col contenuto asimmetrico.
   Il **Gain** cambia la controreazione: β = 1/G − 1/A con A = guadagno ad anello
   aperto misurato sulla tabella (≈ 61×). Più Gain = meno controreazione = più
   armoniche. La retroazione è risolta senza ritardo di un campione (Newton sul loop).
3. Polo di Miller, condensatore di accoppiamento, **Level** (potenziometro interstadio).
4. **Stadio 2 – 6072A** (parametri di Koren ricavati dai punti del datasheet:
   µ 44, ex 1,108, kg1 1346, kp 206,8) con griglia accoppiata a condensatore
   (distorsione da "blocking" quando la griglia conduce). L'**EQ a scaffale sta nella
   rete di controreazione**: il loop contiene lo scaffale inverso, quindi in piccolo
   segnale la risposta è esattamente lo scaffale, mentre ad alto livello le frequenze
   esaltate hanno meno controreazione e distorcono di più, come nel 610.
5. **Trasformatore d'uscita** (2:1). Se il limiter è collegato con carico 600 Ω il
   livello cala di 1,1 dB e la risonanza HF si smorza.

### Limiter 1176
1. Attenuatore d'ingresso (−48…0 dB) → trasformatore d'ingresso.
2. **FET nel partitore**: legge del JFET in zona triodo
   `Id = 2β·Vov·Vds + β(2κ−1)·Vds²`. La rete di linearizzazione drain→gate (κ≈0,5)
   cancella quasi tutto il termine quadratico; il residuo ε genera armoniche pari che
   crescono con livello e riduzione di guadagno. Il partitore è risolto in forma
   chiusa (equazione di secondo grado) a ogni campione.
3. Preamp in classe A (piccolo termine quadratico, rail asimmetrici).
4. **Sidechain a feedback**: il rilevatore legge l'uscita del preamp, quindi
   OUTPUT non cambia la compressione. Raddrizzatore a doppia semionda → rete
   ratio/soglia (soglia più alta per ratio più alti) → condensatore di tenuta:
   carica attraverso la resistenza di attack, scarica sempre attraverso quella di
   release; un secondo serbatoio lento dà il release dipendente dal programma.
   La carica è integrata nel dominio dB: così il loop discreto converge in modo
   monotono per qualsiasi ratio (fattore di loop 1 − a·R in [0,1)) senza cambiare
   la costante di tempo del circuito.
5. Uscita classe A → trasformatore d'uscita con avvolgimenti di controreazione
   (saturazione LF più bassa del 610).
6. **All Buttons In**: bias spostati → più distorsione FET e del preamp, attack più
   lento, release più rapido e un calo di guadagno transitorio dopo il punto di
   prelievo del rilevatore (non regolato dal loop): l'"aspirazione" e il colpo
   dell'ago tipici dell'ABI. *Questa parte è comportamentale*, ricostruita dalle
   descrizioni pubblicate, non da misure sull'hardware.

### Trasformatori
Circuito equivalente normalizzato con induttanza di magnetizzazione non lineare
(legge sinh troncata, monotona) e risonanza perdita/capacità di avvolgimento.
Poiché il flusso è l'integrale della tensione, la saturazione cresce di circa
12 dB/ottava verso le basse frequenze: a +20 dBu il trasformatore d'uscita del 610
misura 0,37 % a 20 Hz, 0,003 % a 100 Hz e praticamente zero a 1 kHz. L'isteresi non
è modellata.

### Rumore e tolleranze
Rumore di griglia (12AX7) e del nodo FET a livelli realistici, scalato con il
fattore di oversampling perché la densità in banda resti costante. I due canali
hanno tolleranze diverse e deterministiche (µ ±2 %, kg1 ±4 %, nucleo ±5 %, FET
±10 %): con lo stesso segnale L e R differiscono di circa −47 dB, come due unità reali.

## 3. Cosa è stimato e non misurato

Senza un 6176 reale o registrazioni di riferimento autorizzate non è stato
possibile fare null test contro l'hardware. Sono stimati:

* forma esatta degli scaffali EQ (usato Q 0,6) e corrispondenza esatta delle tacche;
* punti di lavoro di B+, Rp, Rk dei due stadi (valori tipici, non dallo schema UA);
* calibrazioni del 1176: soglia del 4:1, larghezza del ginocchio per ratio,
  ε del FET, serbatoio del release dipendente dal programma;
* comportamento ABI (vedi sopra);
* carico Hi-Z (presuppone una sorgente pickup passiva).

Sono invece **verificati con misure** (vedi `docs/measurements`): risposta in
frequenza entro le specifiche, rapporti 4/8/12 misurati 4,0/8,0/11,2:1 (20:1 →
16,6:1, ABI → 19:1), soglia crescente col ratio, attack 62 µs → 1,04 ms, release
48 ms → 1,12 s, THD con limitazione e release lento 0,20 % (spec < 0,5 %),
null del percorso dry, latenza allineata al campione, stabilità.
