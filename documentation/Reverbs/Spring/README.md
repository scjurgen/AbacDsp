# Spring reverb structures

Which reverb structure gives the sound of a spring, and can a dense feedback
delay network (FDN) such as Eigenghost's be its base? `SpringExplore.cpp` runs
six structures on one impulse and one plucked note and measures what makes a
spring a spring: echoes that repeat at the round trip and stay distinct, each
one a chirp.

- `src/includes/Filters/SpectralDelayFilter.h`: the dispersion of one pass,
  a cascade of stretched first-order allpasses (part 1, this folder).
- `Reverbs/SpringReverb.h`: the tank (part 2, not written yet).

All numbers below come from `generated/summary.txt`.

## The spring values

One spring of a Leem Pro KA-1210, the manual calibration in Gamper, Parker,
Välimäki (DAFx-11), table 1: round trip Td = 56 ms, transition frequency
fC = 4300 Hz, M = 100 sections, a = 0.62, loop gain -0.8. The loop gain gives a
T60 of 1.73 s. Every structure gets the same output lowpass, a 4th-order
Butterworth at fC, as a stand-in for the elliptic H_low of the model.

## The dispersion of one pass

![group delay](sp_group_delay.png)

H(z) = ((a + D(z)) / (1 + a D(z)))^M with an inner delay D(z) of K samples
(Parker 2011, eq. 2 to 4). The group delay peaks where the phase of D is pi; for
fC = 4300 Hz at 48 kHz that is K = 5.6498 (`stretchForTransition`). D is 4
whole samples followed by a first-order Thiran allpass for the remaining
1.6498: with its delay kept in [1, 2) the Thiran coefficient stays in
(-1/3, 0], far from the unit circle, and its delay nearly flat. One pass delays by
2.76 ms at DC, 2.85 ms at 500 Hz, 10.95 ms at 3 kHz and 48.46 ms at fC. The
curve is the theory the unit tests hold the running filter to (measured group
delay of the impulse response against the formula, within 0.1 %).

## The structures

1. Eigenghost's tank: Schroeder diffuser (6 stages, 187 to 562 samples, gain
   0.45) into `FdnTankSpiced` with 16 lines (12 to 36 m, bulge 0.6) and a
   Walsh-Hadamard matrix, decay set to the spring's T60.
2. The same tank with a spectral delay filter in front instead of the diffuser.
3. The same tank with a spectral delay filter in every line.
4. One spring: input plus loop gain times the delay line, through the filter,
   into a delay line of Td minus the filter's DC delay, so the round trip at
   low frequencies is Td. The output is taken after the filter.
5. Two springs, each a loop as in 4, the second 7 % longer and with fC 5 %
   lower, the delay lines mixed by a rotation of 0.1 rad (near identity: each
   spring hands 10 % of its amplitude to the other per round trip).
6. Four springs (lengths spread by up to 13 %, fC by up to 9 %), mixed by a full 4 x 4
   Walsh-Hadamard.

A reference without any echo structure: Gaussian noise decaying with the same
T60, through the same lowpass.

## Impulse responses

![dense structures](sp_ir_dense.png)

![spring loops](sp_ir_springs.png)

The dense tank has no chirp at all. A filter in front gives one chirp, after
which the tank turns everything into noise. A filter in every line gives the
first chirp and a trace of the second; from then on every echo is the sum of
many paths through lines of different lengths, and the chirps blur into noise.

The single loop is the textbook spring: a chirp every round trip, each one
longer than the one before (echo n has passed the filter n times), the
low frequencies first and the frequencies near fC last. The chirps arrive where
the theory puts them: echo n at (n - 1)(Td - D(0)) + n D(f), measured as the
spectrogram ridge (hop 2.7 ms):

| Echo | 500 Hz | 1500 Hz | 3000 Hz |
| --- | --- | --- | --- |
| 3 | 114.7 ms (theory 115.0) | 117.3 ms (117.6) | 138.7 ms (139.3) |
| 5 | 226.7 ms (227.2) | 232.0 ms (231.6) | 266.7 ms (267.7) |

Two springs on a near-identity rotation keep the chirp train; the two round
trips (56 and 60 ms) drift apart, so the echoes double and beat, as on a tank
with two springs. Four springs on a full Hadamard look like a spring for about
0.3 s and then become noise: each pass mixes every spring into every other, so
the echoes multiply like those of a dense FDN.

## Echo period and contrast

The waveform is a poor measure here: every echo has passed the filter once more
than the one before, so neighbouring echoes are differently dispersed copies
and their correlation is low. Abel and Huang's normalised echo density fails
for a similar reason: a chirp in a 20 ms window is not sparse, so all six
structures and the noise read between 0.88 and 1.16. Both measures use the
energy envelope from 500 to 1500 Hz instead, in dB with the decay removed:
there one pass delays by 2.8 to 3.7 ms, nearly flat, so each echo stays a
compact pulse.

![envelope autocorrelation](sp_autocorrelation.png)

The autocorrelation of the envelope from 0.1 to 1.2 s shows the echo period:

| Structure | Peak | Lag |
| --- | --- | --- |
| Eigenghost's tank | 0.18 | 34.0 ms |
| Filter in front of the tank | 0.16 | 120.7 ms |
| Filter in every line | 0.17 | 100.0 ms |
| One spring | 0.99 | 56.0 ms |
| Two springs, near identity | 0.93 | 57.3 ms |
| Four springs, Hadamard | 0.89 | 57.3 ms |
| Decaying noise | 0.13 | 44.0 ms |

![echo contrast](sp_contrast.png)

The decile spread of the envelope in 0.2 s windows (90th minus 10th
percentile) shows whether the echoes stay distinct with gaps between them, or
whether they have merged into noise:

| Structure | 0.1 s | 0.4 s | 0.7 s | 1.0 s |
| --- | --- | --- | --- | --- |
| Eigenghost's tank | 5.5 dB | 4.1 | 4.5 | 3.3 |
| Filter in front of the tank | 7.4 dB | 4.3 | 4.1 | 5.2 |
| Filter in every line | 7.4 dB | 4.5 | 4.1 | 5.8 |
| One spring | 91.2 dB | 79.5 | 71.6 | 61.2 |
| Two springs, near identity | 88.1 dB | 18.2 | 16.4 | 14.0 |
| Four springs, Hadamard | 60.6 dB | 6.1 | 5.2 | 4.0 |
| Decaying noise | 4.2 dB | 4.2 | 4.5 | 4.3 |

The autocorrelation of the four Hadamard springs is high only because its first
0.3 s are spring-like; the contrast shows it at noise level from 0.4 s on.

## A plucked note

![plucked note](sp_pluck.png)

A plucked A2 (twelve harmonics, 0.4 s): Eigenghost's tank smears it into a
steady wash; two springs repeat the attack as a train of chirps (the attack is
broadband, so its chirps reach up to fC and beyond, as far as the lowpass lets
them) over the ringing harmonics.

## The answer to the FDN question

Eigenghost's tank cannot be the base, with or without spectral delay filters:
the dense mixing that makes it a good room destroys exactly what makes a
spring, and the measures put all three dense variants at the level of noise
from 0.4 s on. A spring is a low-order loop in which the same chirp comes round
again. The tank of part 2 is therefore its own small structure: one loop per
spring, each with its own spectral delay filter, coupled by a near-identity
matrix (2 springs measured here; 4 springs on a near-identity matrix not yet
measured). A full Hadamard between springs is out.

## Not in this comparison

Part 2 adds what the spring model has besides the chirps (Gamper et al.): the
elliptic H_low instead of the Butterworth stand-in, the unstretched wide-band
series C_hf, the DC blocker, the stretched resonator Heq, the pre-echo taps and
the modulation of the delay line.

## Running

```bash
documentation/Reverbs/Spring/generate.sh
```

Builds `SpringExplore`, writes `generated/` (gitignored: text data, grids and
`summary.txt`) and renders the PNGs. The spectrograms use
`documentation/Wavetables/spectrogram_plot.py`.

## References

- J. Parker, "Efficient dispersion generation structures for spring reverb
  emulation", EURASIP Journal on Advances in Signal Processing, 2011, 646134,
  https://doi.org/10.1155/2011/646134 (CC BY): stretched allpass cascade,
  group delay (eq. 4), the C_lf and C_hf structure.
- H. Gamper, J. Parker, V. Välimäki, "Automated calibration of a parametric
  spring reverb model", DAFx-11, 2011,
  https://www.dafx.de/paper-archive/2011/Papers/39_e.pdf: the parametric
  model, the fractional stretch, the KA-1210 values of table 1.
- V. Välimäki, J. S. Abel, J. O. Smith, "Spectral delay filters", JAES 57(7/8),
  2009: the spectral delay filter.
- J. S. Abel, P. Huang, "A simple, robust measure of reverberation echo
  density", AES 121st Convention, 2006: the normalised echo density.
