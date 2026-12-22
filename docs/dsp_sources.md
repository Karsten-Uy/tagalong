# DSP reading guide — causal windowed tempo estimation

The minimum reading for milestone 1 (the auto delay) in
[plan-tempo-pedal.md](plan-tempo-pedal.md) §3.1. The goal is one causal
tempo estimate from a trailing window of the onset curve. Phase, prediction
and downbeats come later.

**The pipeline these notes map to:**
1. onset curve (spectral flux), one value per hop;
2. a trailing window of the last W seconds;
3. autocorrelation over the lags for 60–180 bpm;
4. best lag → bpm;
5. smoothing, plus confidence.

**Rule:** read to understand, then write your own. Don't adapt the notebook
code (see CLAUDE.md).

---

## Reading order (~3 h)

### 1. FMP C6S1 — Onset detection (~20 min)

<https://www.audiolabs-erlangen.de/resources/MIR/FMP/C6/C6S1_OnsetDetection.html>

**Focus on:**
- What an **onset** is, and how it differs from the attack and transient
  around it.
- Why we turn audio into a **novelty function** (one value per frame)
  instead of working on the samples directly.
- **Skip:** the musical-score examples beyond getting the idea.

**Answer before moving on:** why is a guitar strum's onset harder to place
precisely than a drum hit's?

### 2. FMP C6S1 — Spectral-based novelty (~45 min) — **the part you implement**

Open it from the C6 index:
<https://www.audiolabs-erlangen.de/resources/MIR/FMP/C6/C6.html>

**Focus on:**
- **The STFT settings:** window length, hop size, and what the hop does to
  the frame rate of the novelty curve. This is your question 1.
- **Log compression** (`log(1 + γ·|X|)`): what γ does, and why it helps quiet
  notes register.
- **Half-wave rectification:** keep only the *increases* between frames.
  Why ignore the decreases?
- **Summing across frequency** gives one number per frame.
- **Subtracting a local average** (mean removal / normalisation): why the
  curve needs it before autocorrelation.
- **Skip:** the comparison to other features; that's the next notebook.

**Answer before moving on:**
- Which of these steps use *future* frames? Any part that uses a centred
  local average needs to become trailing in your version.

### 3. FMP C6S1 — Novelty comparison (~20 min, skim)

<https://www.audiolabs-erlangen.de/resources/MIR/FMP/C6/C6S1_NoveltyComparison.html>

**Focus on:**
- **The plots** of energy-, spectral-, phase- and complex-domain novelty on
  the same audio.
- Which method shows the **beats** most clearly, and which shows the
  **downbeats**. The notebook notes that spectral novelty shows percussive
  beats strongly and downbeats weakly.
- **Skip:** the implementation of each method.

**Answer before moving on:** in one sentence for the interview, why
spectral flux and not energy?

### 4a. FMP C6S2 — Fourier tempogram (~60 min) — **the core** ([owner] choice, 2026-12-21)

<https://www.audiolabs-erlangen.de/resources/MIR/FMP/C6/C6S2_TempogramFourier.html>
(if the link fails, open it from the C6 index)

**Focus on:**
- **Correlating with a complex sinusoid** at each candidate tempo:
  - the **magnitude** is how strongly the onsets pulse at that rate;
  - the **angle** is the phase, i.e. where the pulse peaks.
- **The tempo axis is yours to choose** (e.g. 60–180 bpm in 1-bpm steps):
  there is no lag grid. But the window length still limits how sharp the
  peaks are.
- **Harmonics:** the Fourier tempogram highlights *faster* multiples
  (2×, 3×) of the true tempo. Compare this with the autocorrelation's
  *slower* subharmonics.
- **Which moment the phase refers to:** the notebook's window is
  **centred**. In your trailing window, evaluate the phase at the window's
  **end** ("now").
- **Skip:** the cyclic tempogram.

**Answer before moving on:**
- At 120 bpm, what frequency in Hz is the sinusoid?
- If the phase says the pulse peaked 0.1 s before the window's end, when is
  the next beat predicted?

**Later, for the C port:** the Goertzel algorithm (one DFT bin cheaply) and
the sliding DFT (constant-time update per new frame, clean only with a
rectangular window).

### 4b. FMP C6S2 — Autocorrelation tempogram (~30 min, for contrast)

- HTML: <https://www.audiolabs-erlangen.de/resources/MIR/FMP/C6/C6S2_TempogramAutocorrelation.html>
- Notebook, to run and poke at:
  <https://www.audiolabs-erlangen.de/resources/MIR/FMP/C6/C6S2_TempogramAutocorrelation.ipynb>

**Focus on:**
- **The windowed autocorrelation:** take a window of the novelty curve,
  autocorrelate it, and you get one column of the time-lag representation.
  Your pedal computes only the **newest column**, each time.
- **Lag → tempo:** the formula, and that it depends on the novelty
  function's **frame rate**. The notebook resamples to **100 Hz**; your rate
  comes from your hop size. Re-derive the formula with your own number.
- **Why the tempo axis is uneven:** equal steps in lag are *not* equal steps
  in bpm. This is your question 3 (tempo resolution).
- **Harmonics and subharmonics** in the click-track example: multiples of
  the true lag also score high. This is the octave-error problem; study
  that figure.
- **Window length:** what a longer or shorter window does to the plot.
- **Not for your pedal:** the notebook uses a **centred** window, padded by
  half a window, so it looks into the future. You need a **trailing**
  window that ends at "now." The maths is otherwise identical.
- **Skip:** the cyclic tempogram and the conversion details beyond the
  basic lag → bpm.

**Answer before moving on:**
- What is the lag range for 60–180 bpm at your frame rate? (Question 2.)
- With a trailing window of W seconds, roughly how far behind the band is
  the estimate, and why? (Hint: which part of the window does the estimate
  "describe"?)

---

## Optional, only if needed

| If… | Read | Focus |
|---|---|---|
| Autocorrelation itself is fuzzy | [*Think DSP* Ch. 5](https://greenteapress.com/wp/think-dsp/) | Correlation at a lag, on simple periodic signals |
| Your bpm estimates jump in coarse steps | [J.O. Smith: quadratic peak interpolation](https://ccrma.stanford.edu/~jos/sasp/Quadratic_Interpolation_Spectral_Peaks.html) | Fit a parabola through the peak and its two neighbours, then read off the refined lag |
| You want a more stable estimate | [Exponential smoothing](https://en.wikipedia.org/wiki/Exponential_smoothing) | What the single parameter α does to how fast it responds |
| You want the full theory | Müller, *FMP* 2nd ed., Ch. 6 (SpringerLink via UBC Library) | §6.1 novelty, §6.2 tempo |

**Not needed for milestone 1:**
- [C6S1 — Peak picking](https://www.audiolabs-erlangen.de/resources/MIR/FMP/C6/C6S1_PeakPicking.html):
  you autocorrelate the continuous curve, not picked onsets.
- The Fourier tempogram, PLP, and dynamic-programming beat tracking: those
  are phase and beat positions, for milestone 2 onwards.

---

## Questions to answer from the reading

At 48 kHz with a 512-sample hop:

1. How long is one hop in ms, and what is the novelty curve's frame rate?
2. Which lag range corresponds to 60–180 bpm?
3. At 120 bpm, what is the lag? What bpm do the lags one above and one below
   give, and what does that say about resolution?
4. With W = 4 s, how many beats at 120 bpm are in the window?
