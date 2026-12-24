# VariSpeedTapeDelay verification plots

Checks `VariSpeedTapeDelay` (`src/includes/Delays/`): the pitch wobble that wow and flutter
bake into the recording, its octave-based transport-speed glide, and the aliasing of its
write-side resampler, including a measured SNR table that compares two resampling filters.

`../generate.sh` builds `VariSpeedTapeDelayExplore.cpp` together with the other two explore
programs, runs it, and renders every PNG here. Intermediate data (`.txt` plot series,
spectrogram grids, `.wav` renders for listening) goes into the gitignored `../generated/`.

## What the plots show

![Tracked playback pitch, wow+flutter on vs. off](td_pitchwobble.png)

Pitch wobble. A 220 Hz tone is fed continuously into a `VariSpeedTapeDelay` while a read head
plays back from 0.5 s behind the write head, with wow (1.5 Hz, depth 0.8) and flutter (8 Hz,
depth 0.8) either engaged or both disabled. Tracked pitch is `Analysis/ZeroCrossings.h`'s
`periodLengthByZeroCrossingAverage()` over a 42 ms sliding window. With wow and flutter off the
pitch sits flat at 220 Hz (the small residual jitter is the tracker's own measurement noise).
With both on it wanders across roughly 218 to 222 Hz in a repeating sweep at the wow rate, with a
faster ripple from the flutter component riding on top. This is the consequence of the class
comment: wow and flutter modulate the recording speed, so once a passage is on tape its wobble is
fixed.

![Transport-speed glide: octave-invariant timing, accel != brake](td_speedglide.png)

Speed glide. `VariSpeedTapeDelay` has no getter for its smoothed ratio, so the plot measures it
indirectly: `feed()` resamples exactly `TileSize` frames by the current ratio, so the write
head's advance per tile is proportional to it. Both one-octave-up traces (1.0 to 2.0 and 0.5 to
1.0) reach their target in the same 0.167 s, which is `accelPerSec = 6`, one octave in one
sixth of a second. Transition time depends on the octaves travelled, not on the starting ratio.
The one-octave-down trace (2.0 to 1.0) takes 0.333 s, matching `brakePerSec = 3`: braking is
slower than accelerating.

![Aliasing, write-side transport, ratio 0.1, sinc4 vs. sinc_69_768](td_aliasing_writeside_0.1.png)

Aliasing at an extreme ratio. A linear 50 Hz to 2500 Hz sweep is fed at a forced, static ratio
with wow, flutter and drift off, so only the resampler is under test. At ratio 0.1 the tape is
written at an effective 4800 samples per second (Nyquist 2400 Hz) and the sweep crosses it. Next
to the true ascending ridge there is a mirrored descending one from 4800 Hz and a zigzag of
further images up to 24 kHz. Both filters show it identically: the deeper stopband of
`sinc_69_768` does not remove it, so at this ratio the alias does not come from the FIR table.
Images also appear at the other ratios (`td_aliasing_writeside_<ratio>.png`) and get weaker as
the ratio rises: the strongest at one second into the sweep is 42 dB below the tone at ratio
0.25 and 65 dB at 0.5, with both filters. At ratio 1.5 one image remains near the top of the
band, 77 dB below the tone with `sinc4` and 104 dB with `sinc_69_768`.

![Aliasing, write-side transport, ratio 0.99, sinc4 vs. sinc_69_768](td_aliasing_writeside_0.99.png)

Aliasing at a mild ratio, as a control. At ratio 0.99 the same sweep stays far below Nyquist and
shows one ridge in both filters. Weak lines run beside it, about 80 dB down at 400 to 800 Hz from
it. More than 1.5 kHz away everything is at least 100 dB down, including a faint pair that starts
near 13.5 kHz with `sinc4`. The aliasing is a property of how extreme the ratio is, not a flaw at
every ratio.

![Aliasing, VariSpeedTapeDelay, constant 1000Hz probe, ratio 1.0->0.1](td_aliasing_ratioglide.png)

Aliasing against ratio, quantified. A constant 1000 Hz probe is fed while the ratio steps from
1.0 down to 0.1 in ten stages, each held for one second through the transport's own accel/brake
glide so it settles before the next step. The tone is clean at 1.0. From 0.9 down each settled
step shows a set of images at fixed frequencies, which get stronger towards low ratios.

The alias-to-fundamental SNR per step is measured on the second half of each step, in the `.wav`
files the program writes: spectrum averaged over 8192 sample frames with the 7-term window of the
[sample rate converter measurements](../../SamplerateConverter/README.md), alias taken as the
strongest peak more than 8 bins from the fundamental.

| ratio | SNR sinc4 (dB) | SNR sinc_69_768 (dB) |
|---:|---:|---:|
| 1.0 | 92.6 | 144.4 |
| 0.9 | 82.7 | 91.1 |
| 0.8 | 89.7 | 87.9 |
| 0.7 | 86.3 | 84.4 |
| 0.6 | 80.1 | 80.6 |
| 0.5 | 72.8 | 75.9 |
| 0.4 | 69.0 | 69.0 |
| 0.3 | 61.0 | 60.9 |
| 0.2 | 49.5 | 49.5 |
| 0.1 | 29.3 | 29.3 |

From ratio 0.8 down the degradation is smooth, and the SNR stays above 60 dB down to a ratio of
0.3. At 0.4 and below the two filters agree within 0.1 dB. `sinc_69_768` is better by more than
1 dB only at 1.0, 0.9 and 0.5, where both filters are already above 70 dB, so its deeper stopband
does not earn its processing cost here. `tapelooper`, the example built on this delay, uses
`sinc4`.
