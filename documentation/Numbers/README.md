# Sine and cosine approximations

Every sine and cosine approximation in `src/includes`, measured against `std::sin` and `std::cos` in double
precision: the `remez*` polynomials of `Numbers/Approximation.h` (minimax fits, see the
[Remez algorithm](https://en.wikipedia.org/wiki/Remez_algorithm)), `fastSinCos` of `Numbers/FastTrig.h`
(coefficients from [Abramowitz and Stegun](https://en.wikipedia.org/wiki/Abramowitz_and_Stegun)) and
`FlutterLfo::fastCos` of `Modulation/Flutter.h`.

```bash
./generate.sh
```

## Overview

Operations are counted per call as written in the source, subtractions as additions; a compiler may fuse a
multiply and an add. `fastSinCos` returns both values, so its cost covers sine and cosine together. The max error
is taken over 2 million inputs across the whole range. The last column is the `DomainMinusOneToOne` variant, where
±1 stands for ±π/2 (half wave) or ±π (full wave) and the operation count is the same; its figures are under
[±1 input](#1-input). The rows are sorted by the max error in radians.

The upper plot of each figure also draws the delta on the linear scale of the curve. The delta plots below share
one signed logarithmic axis: +1 at the top, falling to 1e-8 at the center line, then rising
to -1 at the bottom. A delta of 1e-8 or less is drawn on the center line.

| Routine | Range | Constants | Mul | Add | Also | Max error, radians | Max error, ±1 input |
|---|---|---|---|---|---|---|---|
| `fastSinCos`, sine | ±π | 13 | 12 | 11 | abs, compare, 2 selects, copysign, negate | 1.44e-07 | N/A |
| `fastSinCos`, cosine | ±π | (same call) | | | | 1.77e-07 | N/A |
| `remezCosP6` | ±π/2 | 4 | 4 | 3 | | 6.82e-06 | 6.79e-06 |
| `remezFullSinP9` | ±π | 5 | 6 | 4 | | 9.83e-06 | 6.20e-06 |
| `remezFullCosP10` | ±π | 6 | 6 | 5 | | 2.52e-05 | 1.25e-06 |
| `remezFullCosP8` | ±π | 5 | 5 | 4 | | 4.18e-05 | 4.05e-05 |
| `remezSinP5` | ±π/2 | 3 | 4 | 2 | | 6.78e-05 | 6.78e-05 |
| `remezFullCosAbsFoldP6` | ±π | 7 | 6 | 6 | abs | 6.81e-05 | 6.80e-05 |
| `remezFullSinP7` | ±π | 4 | 5 | 3 | | 2.50e-04 | 2.50e-04 |
| `remezCosP4` | ±π/2 | 3 | 3 | 2 | | 5.97e-04 | 5.97e-04 |
| `remezFullCosP6` | ±π | 4 | 4 | 3 | | 1.39e-03 | 1.39e-03 |
| `remezSinP3` | ±π/2 | 2 | 3 | 1 | | 4.49e-03 | 4.49e-03 |
| `remezFullCosAbsFoldP4` | ±π | 5 | 4 | 4 | abs | 4.49e-03 | 4.49e-03 |
| `remezFullSinP5` | ±π | 3 | 4 | 2 | | 6.85e-03 | 6.85e-03 |
| `FlutterLfo::fastCos` | ±π | 3 | 4 | 2 | abs | 2.00e-02 | N/A |

## Half wave, ±π/2

![remezSinP3 against std::sin](sc_remezSinP3.png)

![remezSinP5 against std::sin](sc_remezSinP5.png)

![remezCosP4 against std::cos](sc_remezCosP4.png)

![remezCosP6 against std::cos](sc_remezCosP6.png)

The deltas are equiripple, as expected of a minimax fit. Two degrees more gain about two decimal digits for one
multiply and one add. The caller has to reduce the angle to ±π/2.

## Full wave sine, ±π

![remezFullSinP5 against std::sin](sc_remezFullSinP5.png)

![remezFullSinP7 against std::sin](sc_remezFullSinP7.png)

![remezFullSinP9 against std::sin](sc_remezFullSinP9.png)

The wider range costs more than two degrees: each of these is less accurate than the half wave routine two degrees
below it. `remezFullSinP9` in radians is less accurate
than its ±1 variant, and its ripple is uneven towards ±π: the coefficients are written with nine decimals, which
leaves few significant digits for the highest powers.

## Full wave cosine, ±π

![remezFullCosP6 against std::cos](sc_remezFullCosP6.png)

![remezFullCosP8 against std::cos](sc_remezFullCosP8.png)

![remezFullCosP10 against std::cos](sc_remezFullCosP10.png)

`remezFullCosP10` in radians is limited by the same nine decimals: the coefficient of x¹⁰ has three significant
digits, the error grows towards ±π and ends 20 times above that of the ±1 variant.

## Full wave cosine, folded by abs

![remezFullCosAbsFoldP4 against std::cos](sc_remezFullCosAbsFoldP4.png)

![remezFullCosAbsFoldP6 against std::cos](sc_remezFullCosAbsFoldP6.png)

The leading coefficient of both is zero, so one multiply and one add do nothing. At equal or lower cost the
symmetric versions are more accurate: `remezFullCosP6` against `AbsFoldP4`, `remezFullCosP8` against `AbsFoldP6`.

## FlutterLfo::fastCos

![FlutterLfo::fastCos against std::cos](sc_FlutterLfo_fastCos.png)

A cubic in |x| that is exact at 0, ±π/2 and ±π. It has the largest error of all, at the multiply count of
`remezFullCosP6`. Nothing in this repository calls it.

## fastSinCos

![fastSinCos sine against std::sin](sc_fastSinCos_sine.png)

![fastSinCos cosine against std::cos](sc_fastSinCos_cosine.png)

The delta is float rounding noise. The offset of about 1e-7 outside ±π/2 comes from the fold, which mirrors the
angle at π rounded to float.

## ±1 input

The `DomainMinusOneToOne` variants, for a phase that already runs from -1 to 1. `EqualPowerCrossfade` uses
`remezCosP6` and `remezSinP5` this way.

![remezSinP3, ±1 input](sc_remezSinP3_pm1.png)

![remezSinP5, ±1 input](sc_remezSinP5_pm1.png)

![remezCosP4, ±1 input](sc_remezCosP4_pm1.png)

![remezCosP6, ±1 input](sc_remezCosP6_pm1.png)

![remezFullSinP5, ±1 input](sc_remezFullSinP5_pm1.png)

![remezFullSinP7, ±1 input](sc_remezFullSinP7_pm1.png)

![remezFullSinP9, ±1 input](sc_remezFullSinP9_pm1.png)

![remezFullCosP6, ±1 input](sc_remezFullCosP6_pm1.png)

![remezFullCosP8, ±1 input](sc_remezFullCosP8_pm1.png)

![remezFullCosP10, ±1 input](sc_remezFullCosP10_pm1.png)

![remezFullCosAbsFoldP4, ±1 input](sc_remezFullCosAbsFoldP4_pm1.png)

![remezFullCosAbsFoldP6, ±1 input](sc_remezFullCosAbsFoldP6_pm1.png)

The error matches the radian variant, except for `remezFullSinP9` and `remezFullCosP10`: their coefficients for ±1
input are larger, so nine decimals keep more significant digits.

# Sollya Polynomial Approximation Setup Guide

Generate optimal polynomial approximations using Sollya for functions like `sin(x*π/2)` or
cos(x) .

## Prerequisites

### macOS
- [Homebrew](https://brew.sh/) package manager
- Command line tools: `xcode-select --install`

### Linux (Ubuntu/Debian)
- Package manager access (`apt`)
- Build essentials: `sudo apt update && sudo apt install build-essential`

### Windows
- Windows 10 2004+ or Windows 11
- PowerShell with Administrator access

## Installation

### macOS
```bash
# Install Sollya via Homebrew
brew install sollya

# Verify installation
sollya --version
```

### Linux (Ubuntu/Debian)
```bash
# Update package list
sudo apt update

# Install Sollya
sudo apt install sollya

# Verify installation  
sollya --version
```

### Windows (via WSL)
```powershell
# 1. Install WSL (run as Administrator in PowerShell)
wsl --install

# 2. Restart your computer when prompted
# 3. Set up Ubuntu username/password when prompted
# 4. Install Sollya inside WSL
sudo apt update
sudo apt install sollya
```

## Usage

### Simple Script

Check the various scripts for functionality


### Interactive Usage
```bash
# Start Sollya interactive session
sollya

# In Sollya prompt:
f = sin(x * pi/2);
p = remez(f, 3, [-1, 1]);
p;
dirtyinfnorm(f - p, [-1, 1]);
quit;
```

### Custom Functions
```bash
# Different functions and degrees
sollya -c "
f = exp(x);                    # Exponential
p = remez(f, 4, [0, 1]);      # Degree 4 on [0,1]
write(p); 
quit;
"
```
