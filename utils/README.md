# Oscillator sweep pictures

`sweep-test` and `plot-sweeps.py` draw spectrograms of the elliptic blep oscillators sweeping
up and down in pitch, to show how much they alias.

## Running it

The utilities build when this repo is the top level project. Turn the tests on too, since that
is what fetches simde:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSST_BASIC_BLOCKS_BUILD_TESTS=TRUE
cmake --build build --target sweep-test
```

Write the sweeps, then draw them:

```bash
./build/utils/sweep-test /tmp/sweeps
uv run utils/plot-sweeps.py /tmp/sweeps
```

`uv` fetches numpy and matplotlib for the script. Without it, use
`python3 utils/plot-sweeps.py /tmp/sweeps` with both already installed.

`sweep-test` takes a sample rate as an optional second argument, and defaults to 48000. The
plot script has `--window` (fft size in samples), `--floor` (the dB drawn as black) and `--dpi`.

## What you get

For each case, in the output directory:

- `foo.wav`, the EB oscillator
- `foo-naive.wav`, the same shape and sweep with no blep
- `foo.png`, the two side by side

and `all-sweeps.png`, with every case in one picture. The `sync` cases have hard sync at a ratio
of 2.7.

## Reading the pictures

Each sweep takes a second to go from 100Hz to about a quarter of the sample rate, and a second
to come back. True harmonics are the straight lines which fan out from the bottom corners.
Aliases are the lines which reflect off the top and bottom edges. 0dB is a full scale sine.

To see what a change to an oscillator does, write the sweeps from before and after into
different directories and compare the same picture from each.

## Adding a case

Add a `pair` call in `main` in `sweep-test.cpp`, with a name, an oscillator and its naive shape.
The plot script picks up whatever wavs are in the directory.
