  # SamplerateConverter verification plots

Sweep spectrograms and a spur and gain table for `SrPushConverter` and `SrPullConverter`
(`src/includes/SamplerateConverter/`), with six of the sinc kernels in
`src/includes/Filters/Sinc/`: the short `sinc4` (the one `TapeLooperImpl`,
`ConvertSampleBuffer` and `InternalRateNormalizingProcessor` use) and five wider ones.
The kernels are designed in `documentation/Filters/SincFilterDesign/`.

`ratio` is output rate over input rate, with a 48000 Hz input.

`./generate.sh` builds `SamplerateConverterExplore`, runs it and renders the PNGs. The
grid data, the tables (`sr_spur_table.txt`, `sr_gain_table.txt`) and `.wav` renders for
listening go into the gitignored `generated/`.

Push and pull share the interpolation core and give identical results: the spectrogram
grids match, and spur and gain agree at the two ratios checked (0.101 and 2.0). The
plots and numbers below are from `SrPushConverter`; `sr_aliasing_pull_*.png` are the
pull equivalents.

## Sweep spectrograms

A linear sweep from 50 Hz to 15 kHz at a fixed ratio, plotted at the output rate.

![Ratio 0.1, all six kernels](sr_aliasing_push_0.1.png)

Ratio 0.1: the output Nyquist is 2400 Hz, which the sweep reaches after about 2.35 s.
Whatever shows after that is input the kernel did not reject, folded back into the band.
With `sinc4` it can be followed through several folds.

![Ratio 1.0, all six kernels](sr_aliasing_push_1.0.png)

Ratio 1.0: the control case. Only the sweep is visible.

![Ratio 4.0, all six kernels](sr_aliasing_push_4.0.png)

Ratio 4.0: the output Nyquist is 96 kHz. Images of the sweep around 48 kHz and 96 kHz
show with `sinc4`, faintly with `init_7_128`.

Levels relative to the sweep, read from the grid data:

| kernel | ratio 0.1, strongest residue after 3 s | ratio 4.0, strongest image above 30 kHz |
|---|---:|---:|
| `sinc4` | -71 dB | -71 dB |
| `init_7_128` | -101 dB | -102 dB |
| `init_11_128` | -101 dB | below -135 dB |
| `init_21_512` | -123 dB | below -135 dB |
| `init_33_512` | -122 dB | below -135 dB |
| `init_69_768` | -127 dB | below -135 dB |

After 3 s the input tone is above 3 kHz, well past the 2400 Hz output Nyquist.

## Spur and gain table

A steady tone at 90 % of the lower of the two Nyquist frequencies
(`0.9 * min(ratio, 1) * 24000 Hz`), analysed with a Welch average of 8192-point frames.
The window is a 7-term cosine sum with side lobes at -180 dB
([Albrecht 2001](https://doi.org/10.1109/ICASSP.2001.940309)). Both values are relative
to the input tone and good to about 1 dB:

- gain: the level of the tone at the output
- spur: the strongest other peak, at least 9 bins from the tone

The tone is inside the output band, so the spurs are what the converter adds to a wanted
signal. They do not show how well input above the output Nyquist is rejected; the ratio
0.1 spectrogram does.

### Gain

| `sinc4` | `init_7_128` | `init_11_128` | `init_21_512` | `init_33_512` | `init_69_768` |
|---:|---:|---:|---:|---:|---:|
| -16.8 | -19.9 | -31.6 | -14.3 | -1.3 | 0.0 |

All values in dB. The gain is the same at every ratio. That includes exactly 1.0: there is
no shortcut, the kernel runs on whole input samples and filters.

`init_11_128` loses the most. Its header lists a 160 dB stopband target and a -3 dB
bandwidth of 0.402, against 90 dB and 0.500 for `init_7_128`.

### Spurs

| ratio | `sinc4` | `init_7_128` | `init_11_128` | `init_21_512` | `init_33_512` | `init_69_768` |
|---:|---:|---:|---:|---:|---:|---:|
| 0.101 | -107 | -107 | -107 | -149 | -136 | -140 |
| 0.19 | -108 | -128 | -128 | -144 | -135 | -138 |
| 0.3 | -104 | -117 | -118 | -139 | -131 | -135 |
| 0.4 | -92 | -133 | -135 | -141 | -132 | -133 |
| 0.55 | -95 | -107 | -107 | -131 | -131 | -138 |
| 0.6 | -90 | -121 | -118 | -141 | -132 | -134 |
| 0.7 | -79 | -104 | -106 | -124 | -124 | -131 |
| 0.8 | -80 | -105 | -104 | -128 | -128 | -133 |
| 0.9 | -97 | -103 | -110 | -129 | -122 | -130 |
| 1.03 | -62 | -111 | -130 | -137 | -124 | -129 |
| 1.5 | -61 | -107 | -126 | -132 | -118 | -151 |
| 2.0 | -61 | -113 | -156 | -151 | -153 | -155 |
| 2.5 | -61 | -109 | -128 | -133 | -120 | -125 |
| 3.0 | -61 | -107 | -127 | -132 | -119 | -154 |
| 3.5 | -61 | -111 | -130 | -136 | -123 | -129 |
| 4.0 | -61 | -111 | -154 | -154 | -152 | -155 |

All values in dB.

- When upsampling, `sinc4` has a spur at -61 to -62 dB at every ratio, close to the
  58 dB stopband listed in its header.
- The strongest spur of each wider kernel over all ratios is -103 dB (`init_7_128`),
  -104 dB (`init_11_128`), -124 dB (`init_21_512`), -118 dB (`init_33_512`) and
  -125 dB (`init_69_768`).
- The spurs of `init_11_128` are lower than those of `init_7_128` or within 4 dB of them.
- At ratios 0.1, 0.2, 0.5 and 1.0, 48000 Hz is a whole multiple of the output rate, so
  every image of the tone folds onto the tone itself. The rows 0.101, 0.19, 0.55 and 1.03
  are measured instead.
- A perfect `float` sine reads about -158 dB, the limit of this measurement.
