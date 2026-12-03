# Tube stage verification plots

Checks the stateful tube stages in `src/includes/NonLinear/` against their
contract and against an independent solve of the same equations:

- `KorenTube.h`: Koren's triode and pentode equations and the static solves
  (operating points, AC load lines, long-tailed pair, push-pull pair).
- `GridCoupling.h`: coupling capacitor, grid leak and grid current, the source
  of bias shift and blocking.
- `TabulatedCurve.h`: the tables with their antiderivative (ADAA).
- `TriodeStage.h`: common-cathode triode with input coupling and cathode
  bypass.
- `PushPullPowerStage.h`: phase inverter, power grids, push-pull pentodes and
  global feedback.

The values are those of the AB763 Twin Reverb (Fender layout as traced by R.
Robinette), the reference is the Python solve of step 1 of the Jays Twin
overdrive plan in jaypacks-dwarf-dsp (`documentation/JaysTwin/twin_stages.py`
there), which bisects the same equations point by point. All numbers below
are from the summary that `TubeStagesExplore` prints (48 kHz).

`ts_static.png`, `ts_harmonics.png`, `ts_burst.png`, `ts_hysteresis.png`,
`ts_aliasing.png` and `ts_separable.png` are checked in; `./generate.sh`
rebuilds them (it builds `TubeStagesExplore` behind `EXPLORE_STUFF` into the
gitignored `build/`, writes the text data and `summary.txt` to the gitignored
`generated/`, and renders with `Plot/PyConPlot.py` in a local `.venv`).

## The model

Koren's plate current (N. Koren, Glass Audio 8(5), 1996):

    E1 = (Vpk / KP) ln(1 + exp(KP (1 / MU + Vgk / sqrt(KVB + Vpk²))))
    Ip = 2 E1^EX / KG1                                  (triode)
    E1 = (Vg2k / KP) ln(1 + exp(KP (1 / MU + Vgk / Vg2k)))
    Ip = 2 E1^EX / KG1 · atan(Vpk / KVB)                (pentode)

with his parameters for 12AX7, 12AT7 and 6L6GC; grid current is RGI behind an
ideal diode. These are solved by bracketed root finding at construction only.

The run time state is small. Every stage reduces to a lookup in a table over
one variable plus one or two states that move per sample:

- **Grid coupling.** Source resistance Rs, coupling capacitor C, grid leak Rg,
  grid stopper and RGI, discretised by backward Euler. Below the onset of grid
  current the junction is the divider k1 = Rg / (Rs + Rg + T / C); above it
  RGI and the stopper clamp it. With z = source - capacitor voltage -
  threshold (1 + (Rs + T / C) / Rg) the grid voltage is a fixed function of z
  for every threshold, so the corner of the clamp is in the table (a table
  point lies exactly on it) and the cathode can move between samples. Grid
  current charges C quickly on positive peaks and the grid leak discharges it
  slowly: the bias shift that makes a tube amp sag, sputter and recover.
- **Triode stage.** Plate swing and plate current on the AC load line through
  the operating point, tabulated over z (4097 points). The cathode voltage is a
  second state: Rk and Ck, driven by the tabulated current (cathodes shared by
  two triodes, as in the Twin, carry the idle current of the other one).
- **Power stage.** The long-tailed pair is tabulated over the grid difference
  on its loaded load lines (82k || 220k, 100k || 220k), the plates drive their
  power grids through two grid couplings whose source resistance is the
  plate's output resistance (12.2k and 13.4k). The push-pull pair is
  separable: each half as if alone on a quarter of the plate-to-plate load
  (see "Separable pair" for the error). The global feedback e = in - β out,
  β = 47 / 867, is solved per sample by safeguarded Newton steps on the
  monotone curve, without a unit delay in the loop.
- **Antialiasing.** `TabulatedCurve::average(x0, x1)` is first-order ADAA:
  the mean of the interpolated curve between two consecutive inputs, exact
  for the interpolant, half a sample of delay.

What is not in the model: screen-grid resistor and screen current, supply sag
(the Twin's solid-state rectifier and large filter caps keep it small, and the
layout gives no transformer resistance to compute it from), the output
transformer's inductance and leakage (the ideal transformer passes DC, see
the burst below), and Miller capacitance.

## Static curves

![static curves](ts_static.png)

Top: the plate swing of V4B over the source voltage, at rest. Soft towards
cutoff (left), the grid-current stop (right) at about 50 V of source, where the
grid reaches the cathode after the 3.3M / 150k divider. Middle: table minus
the direct solve of the same point, largest 0.092 mV (0.0001 % of the 100 V
swing). Without the table point on the corner it was 127 mV.

Bottom: the power amp, secondary voltage over the inverter grid, open loop and
with the feedback. Open loop 10.79 (20.66 dB), closed 6.807 (16.66 dB), loop
gain 4.00 dB, largest secondary 37.2 V / -37.9 V. Step 1: 10.8, 6.82, 4.0 dB,
36.9 V. V4B: Ip 1.2947 mA, Vk 2.123 V, gain at the grid -57.27 (step 1:
1.295 mA, 57.3). Inverter: Ia 2.4059 mA, Ib 2.0290 mA, Va 252.72 V, Vb
247.10 V, Vk 99.86 V, Vgk -2.084 V (step 1: 2.406, 2.029, 252.7, 247.1, 99.9,
-2.08).

## Harmonics against the level

![harmonics](ts_harmonics.png)

375 Hz, 0.75 s to settle (bias shift included), 100 periods measured. V4B
starts with H2 alone (the triode's curvature) and H3 rising 2 dB per dB; past
the grid-current stop at about 50 V of source H3 and H5 take over: the clipped
side. 1 % THD at 0.211 V at the grid (step 1: 0.211 V), 10 % at 1.881 V (step
1: 1.95 V).

The power amp is push-pull: H2 is only the inverter's imbalance, H3 grows
until the halves clip. 1 % THD at 0.840 V at the inverter grid, 10 % at
6.553 V. Step 1 (static, from its own 0.1 V interpolation table) had 0.811 V
and 5.83 V; the static curve here gives 0.95 % at 0.811 V and 9.5 % at
5.83 V (unit test), the rest is the bias shift of the settled sine, which
needs more drive for the same distortion.

## A loud burst and what it leaves behind

![burst](ts_burst.png)

Power amp: 0.3 V at 1 kHz, then 200 ms of 8 V at 110 Hz, then the 1 kHz
probe again. During the burst grid current charges the power-grid coupling
capacitors to 51.4 V (side A) and 45.8 V (side B), which biases both sides
far colder than -52 V. After the burst the probe gain is 0.97 for the first
10 ms (6.82 before), 5.77 after 50 ms, 6.82 again after 200 ms: the crossover
gap after a loud chord, and its recovery with the 22 ms of the grid leaks.
The third panel shows the probe before the burst and 2 ms after it: small,
squashed and on an offset. The offset is the unequal charge of the two sides
passing the ideal transformer as DC; a real output transformer would let it
decay through its primary inductance. The offset is gone with the charge.

The plate-fed triode (38k through 22 nF into 1M), 200 ms of 20 V: the
coupling capacitor charges to 16.35 V within the first periods (the grid
peaks are clamped near the cathode), and discharges with 22.8 ms afterwards.
The cathode first rises (0.214 V) and then falls, because the shifted bias
cuts the average plate current; it recovers with the 20.5 ms of Rk and Ck.
V4B, fed through 3.3M, hardly shifts (unit test): the series resistor keeps
the grid current small.

## Rising and falling level

![hysteresis](ts_hysteresis.png)

220 Hz, the level ramped up over 0.5 s and down over 0.5 s (about the decay
of a picked note), THD per 50 ms window (11 periods; the level changes within
a window, so the curves are smoothed). On the way down both stages distort
more than at the same level on the way up: the capacitors still hold the
charge of the louder part, so the bias is colder than a static curve says.
This memory is what a static waveshaper cannot do.

## Aliasing

![aliasing](ts_aliasing.png)

Alias power relative to the harmonics below Nyquist, exact on whole 2 Hz bins
of 0.5 s at frequencies that do not divide 48 kHz. V4B driven hard (120 V of
source, 5.2 V at the grid, far past the stop): ADAA lowers the aliases by
about 7 dB, from -50.5 to -57.9 dB at 770 Hz, -43.9 to -50.4 dB at 1204 Hz,
-27.1 to -34.5 dB at 4592 Hz. The power amp at 4 V (full power, clipped):
below -108 dB up to 1.2 kHz, the feedback keeps the curve soft; -54.1 dB plain
and -62.3 dB with ADAA at 4592 Hz.

At hard drive the preamp stage stays above -60 dB from about 600 Hz up even
with ADAA. Whether that needs oversampling is a listening decision for the
pedal: first-order ADAA is what the stages offer, a 2x oversampler around them
is the next step if it is needed.

## Separable pair

![separable](ts_separable.png)

The push-pull pair solved with both halves on the transformer (the plate
voltages couple them) against the sum of the halves solved alone, for the
grids at -52 V plus and minus a drive. Largest difference 0.0035 % of the 39.4 V full
scale; idle gain the same to 0.0019 dB. The 6L6GC's plate current hardly
depends on its plate voltage (the atan(Vpk / KVB) factor with KVB = 12 V is
saturated), so the coupling is negligible and two one-dimensional tables
replace a two-dimensional one.

## Cost

Statistics only, on the machine that ran the summary (they vary by about
ten percent from run to run): triode 16.1 ns per sample, power amp 152.0 ns per
sample (two table lookups per Newton step, a few steps per sample). Building
the tables takes 5.4 ms (triode) and 36.9 ms (power amp); the classes
allocate only there.
