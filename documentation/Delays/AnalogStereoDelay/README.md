# AnalogStereoDelay, SlapDelay and SpectralRadiusStabiliser verification plots

Checks three classes of `src/includes/Delays/` and the `GlidingDelayLine` they share.

- `GlidingDelayLine`: delay line with a 4-point Hermite read whose delay moves at most 0.25 samples
  per sample towards its target, so a small time change bends the pitch (read speed 0.75 to 1.25) and never clicks.
  A new target more than 50 ms from the previous one is taken at once (a patch load, not a knob move).
- `SpectralRadiusStabiliser`: scales a 2x2 feedback matrix so its loop gain stays near 1.
- `AnalogStereoDelay`: two lines, each with its own time (10 ms to 10 s), with a one-pole low-pass (tone) and a tanh in each loop. The
  feedback is a matrix with one amount per path (L to L, R to L, L to R, R to R). Dry stays at full
  level, the echoes are added by the mix knob.
- `SlapDelay`: one delay of up to 250 ms of the mean of both speakers. The sign of the time picks the speaker, the
  spread knob lets the other speaker have some of it too, each speaker crossfades with equal power.

`../generate.sh` builds `AnalogStereoDelayExplore.cpp` with the other explore programs, runs it and renders the PNGs
here. Intermediate data goes into the gitignored `../generated/`. Unit tests: `test/Delays/`.

## Feedback matrix

The matrix is {L2L, R2R, L2R, R2L}. The plots below use parallel p for L2L and R2R and cross c for L2R and R2L,
which is {p, p, c, c}. Its spectral radius (largest
eigenvalue magnitude, [Spectral radius](https://en.wikipedia.org/wiki/Spectral_radius)) is the loop gain: above 1
the echoes grow. For a 2x2 matrix the eigenvalues follow from the trace and the determinant, so the class needs
no complex arithmetic. A matrix with a radius below 1 is left alone. From 1 up to 1.8 it is divided by its radius.
From 1.8 up it is divided by radius^0.85, which leaves a radius up to 1.11 on purpose: the feedback builds up and
the tanh bounds it.

![Applied radius](asd_stabiliser.png)

The applied radius against the parallel feedback for five cross settings. It rises linearly while below 1, stays at
1 (endless echoes) and steps to 1.09 where the unstabilised radius reaches 1.8. With both parts at 100 % the radius
is 2^0.15 = 1.11.

## Echo paths

![Echo paths](asd_paths.png)

Left line 300 ms, right line 450 ms, tone at its brightest, peak per millisecond. The top plot feeds an impulse
to both inputs with parallel feedback: each side repeats at its own time, left every 300 ms and right every
450 ms, so the two rhythms drift against each other (they meet every 900 ms). The middle plot feeds the left input
with cross feedback only: the echo goes left (300 ms), then right (750 ms, the sum of both times), then left again
(1050 ms) and so on. The bottom plot mixes both parts and fills the grid of sums. With equal times on both lines a
mono signal would give identical echoes on both sides, which is why each line has its own time. The first echo is
0.37 against the impulse of 0.5: the tone filter spreads the impulse (peak factor 0.79) and the tanh compresses it
slightly. Each repeat gets the same.

## Tone

![Tone](asd_tone.png)

Spectrum of the first and the fourth echo at parallel feedback 0.9 for tone 0, 0.5 and 1 (low-pass at 1.5 kHz,
4.2 kHz and 12 kHz). The first echo passes the filter once, the fourth three more times, so it is darker by
3 times the first echo's attenuation, as in a tape or bucket-brigade delay. The low end loses only the feedback
gain: 0.9 is -0.9 dB per repeat, hence the -2.7 dB at the fourth echo.

## Feedback to 100 %

![Bounded](asd_bounded.png)

Level after a noise burst of 0.1 s into both inputs for four settings. With 0.5 parallel and 0.3 cross the matrix
radius is 0.5 and the echoes die away within five seconds. Parallel 1 with cross 0 has radius 1: the tone filter
takes the highs away repeat by repeat and the rest stays, decaying slowly. Parallel 0.9 with cross 0.9 (radius 1.8)
and 1 with 1 (radius 2) are scaled to 1.09 and 1.11: they build up and settle at about -7 dB, where the tanh stops
the growth. The unit test `FullFeedbackInAllFourPathsStaysBoundedForThirtySeconds` pins this.

## Slap placement

![Slap](asd_slap.png)

A mono impulse at both speakers with mix 0.8. Time +100 ms with spread 1 puts the echo on the right speaker only,
-100 ms on the left; the other speaker keeps its dry sound. Spread 0.5 gives the other speaker half the echo mix
(equal power: sin of 0.4 pi against sin of 0.2 pi), spread 0 puts the same echo on both. The dry impulses are cos
of the mix angle: 1 on the speaker without echo, 0.31 on the one with 0.8.

![Slap crossfade](asd_slap_power.png)

The dry gain (cosine) and the echo gain (sine) against the mix, measured from the class. Their squares add up to 1
at every setting, so the level of uncorrelated material stays constant over the knob.

## Time change

![Time change](asd_sweep.png)

A sine sweep from 50 Hz to 12 kHz over 4 s through the delay (dry subtracted, so only the echo shows). The top
panel is a fixed 100 ms: one ridge for the tone, and the saturation's odd harmonics (3rd, 5th) as steeper lines
that mirror at Nyquist; the tanh also colours the first echo, more with a louder input. The two middle panels change
the time at 1 s from 100 to 145 ms and back, a step within the snap distance of 50 ms. While the delay moves the tone
is read slower (longer) or faster (shorter) than normal, which bends the ridge for the 0.18 s the glide takes (45 ms at
0.25 samples per sample), and it returns to its place after. The speed jumps by 0.25 at the start and end of the
glide, a small kink in the phase that shows as a faint vertical band, about 90 dB below the tone. The bottom panel
changes the time from 100 to 400 ms: the step is beyond the snap distance, so the line takes the new time at once,
without a glide. The read position jumps, which shows as one broadband click at 1 s; this is the price of loading
a patch with another time without waiting for the glide (a 9.6 s time would otherwise take 36 s to arrive).
