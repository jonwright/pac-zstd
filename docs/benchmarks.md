# Benchmarks

Everything here is made by the scripts in `bench/` from public data sets on Zenodo (see
[Reproducing](#reproducing)).  Unless stated otherwise: AMD EPYC 9454, one core, gcc 13.3 `-O3`,
frames in memory.  Full tables: [results.md](results.md); raw numbers in `bench/results/`.

**Test cases.**  Three data sets, each with the detector gaps at 0 and at the type's maximum (as
the detector writes them), the CeO2 frames both as the uint32 they were stored as and as uint16
(their counts fit), and one s3DXRD scan file exactly as the detector software wrote it (uint32
counts, gaps at 65535).  Speeds are in GB/s of uncompressed pixels (the raw data rate) per
core, to compare with a network link or a detector's output.

**Reference.**  "stock" is the usual way to write these chunks, built from the same vendored
libraries: neoshuf's bit transpose, then `LZ4_compress_default` or zstd level 2 on each block.  So a
stock and a plane-aware encoder differ only in how the transposed block is compressed.  Every chunk
was decoded (LZ4 or zstd, then neoshuf's untranspose) and compared with the pixels, and at the default
block size also read back through h5py and hdf5plugin.  Decoding is timed with those same stock
decoders; the speed of other readers will differ.

## Encoding, at the default block sizes

Ratio / encode GB/s per core:

| | stock lz4, 8 kB (detector today) | plane-aware lz4, 56 kB | stock zstd level 2, 248 kB | plane-aware zstd, 248 kB |
|---|---|---|---|---|
| thaumatin, gaps 65535 | 21.7 / 3.45 | 22.8 / 4.91 | 50.0 / 2.48 | 67.6 / 3.47 |
| thaumatin, gaps 0 | 27.5 / 3.72 | 25.5 / 6.00 | 62.9 / 2.51 | 79.5 / 3.94 |
| silicon, gaps 0 | 59.7 / 4.96 | 64.9 / 7.72 | 189 / 3.42 | 257 / 5.14 |
| silicon, gaps 65535 | 39.2 / 4.23 | 42.7 / 5.62 | 129 / 3.46 | 149 / 4.23 |
| CeO2 uint32, gaps 0 | 4.55 / 3.83 | 4.60 / 6.20 | 4.89 / 1.75 | 5.12 / 2.89 |
| CeO2 uint32, gaps 2^32-1 | 4.45 / 3.58 | 4.52 / 5.07 | 4.85 / 1.82 | 5.08 / 2.68 |
| CeO2 uint16, gaps 0 | 2.31 / 2.84 | 2.32 / 4.03 | 2.45 / 1.16 | 2.57 / 1.99 |
| CeO2 uint16, gaps 65535 | 2.26 / 2.58 | 2.28 / 3.46 | 2.44 / 1.06 | 2.55 / 1.73 |
| s3DXRD, uint32, gaps 65535 (0.1.0) | 33.0 / 4.16 | 31.1 / 6.13 | 83.5 / 2.75 | 100 / 4.44 |

Plane-aware lz4 is the fastest encoder everywhere (1.1 to 1.5 times stock lz4 at 56 kB), but its
ratio is 1 to 20 % below stock lz4, which also finds other repeats; with zstd the
entropy coder makes up for that and more.  On dense frames plane-aware zstd automatically emits
leading incompressible bit planes as raw Zstd blocks (`bt_raw`) to keep encode speed high while
preserving the ratio on compressible planes.

## Gaps at zero or at the maximum, and empty frames

Detectors write their gaps and bad pixels as the type's maximum.  After plane-aware zstd (248 kB
blocks) that costs, per frame:

| | gaps at maximum | gaps at 0 | cost of the gaps |
|---|---:|---:|---:|
| thaumatin (Eiger2 16M, uint16) | 536 kB | 455 kB | 80 kB, 18 % |
| silicon (Eiger2 4M, uint16) | 59.9 kB | 34.8 kB | 25.1 kB, 72 % |
| CeO2 (Eiger2 4M, uint32) | 3517 kB | 3493 kB | 24 kB, 0.7 % |

A saturated mask also takes away the narrow transpose (the upper bytes are no longer zero), which
is why the encoders are slower in those rows.

An empty frame (`bench/empty_frame.py`, [empty_frame.md](empty_frame.md)), bytes:

| empty frame | stock lz4, 8 kB | plane-aware lz4, 56 kB | stock zstd level 2, 248 kB | plane-aware zstd, 248 kB |
|---|---:|---:|---:|---:|
| Eiger2 4M, uint16, gaps 0 | 51321 | 37282 | 1086 | 762 |
| Eiger2 4M, uint16, gaps at maximum | 100152 | 75855 | 11049 | 12610 |
| Eiger2 4M, uint32, gaps 0 | 102631 | 74552 | 2138 | 1499 |
| Eiger2 4M, uint32, gaps at maximum | 156381 | 113603 | 24492 | 15089 |
| Eiger2 16M, uint16, gaps 0 | 207638 | 150848 | 4298 | 3011 |
| Eiger2 16M, uint16, gaps at maximum | 507798 | 243415 | 124407 | 40683 |

## Block size

The defaults were chosen from a sweep of 8 to 512 kB (every value in [results.md](results.md#every-block-size)):

- The bit transpose is 30 to 40 % slower when a bit plane is a multiple of 4096 bytes long (uint16
  blocks of 64, 128, 192, 256, 384 and 512 kB; uint32 blocks of 128, 256, 384 and 512 kB),
  probably because its output streams then fall in the same set of the L1 cache.  So `PAC_ZSTD_BLOCK` is 248 kB and `PAC_LZ4_BLOCK` 56 kB, both multiples of 8 kB
  so that the detector's blocks can be regrouped.
- Zstandard: the ratio keeps rising with the block size, and plane-aware zstd is poor below about
  64 kB (every plane becomes a tiny zstd block).
- LZ4: the ratio is flat from about 48 kB and the speed peaks just below 64 kB.  For uint16 a
  block above 512 kB has planes longer than LZ4's 65535-byte offset.

## Repacking detector files (lz4 8 kB to zstd 248 kB)

Ratios and speed per core are in the README, next to decoding the lz4 and writing stock zstd
level 2; every output block size is in [results.md](results.md#transcoding-lz4-8-kb-to-zstd).
In GB/s of lz4 read per core: 0.07 to 0.15 for sparse frames, 0.58 to 0.81 for dense ones.

**Threads**, one encoder each (`bench/bench_repack.py --as-detector`,
`bench/results/repack_epyc9454.txt`, 48 cores): 8 threads repack 17 to 32 GB/s of pixels, 32
threads 46 to 94.

**Against a network link** (25 GbE = 3.1 GB/s, 100 GbE = 12.5 GB/s) the number that matters is the
bytes that cross it, the lz4 chunks:

- dense frames (CeO2 uint32): 0.46 GB/s of lz4 per core, so about 7 cores keep up with 25 GbE
  (measured: 3.7 GB/s on 8 threads) and about 40 with 100 GbE (10.0 GB/s on 32 threads);
- sparse frames (thaumatin): 0.15 GB/s of lz4 per core, so about 21 cores for a 25 GbE link full of
  lz4 (measured: 3.2 GB/s on 32 threads).  A link full of 22-fold compressed frames is 69 GB/s of
  pixels, more than a detector delivers; counted in pixels, 1 core does 25 Gb/s and 4 cores
  100 Gb/s.

**8-bit at 1.1 kHz** (Eiger2 4M: 4.9 GB/s).  There is no real 8-bit data on Zenodo, so
`bench_repack.py --uint8 2` divides the counts by 2 and clips at 255 (0.1 % of CeO2 pixels
clipped).  Repacked to zstd 248 kB, 64 frames, 2026-12-06:

| frames | lz4 ratio | zstd ratio | raw GB/s, 1 thread | 4 threads |
|---|---|---|---|---|
| silicon / 2 (sparse) | 156 | 1920 | 8.7 | 31.1 |
| CeO2 / 2 (dense) | 1.37 | 1.52 | 1.18 | 4.65 |

Sparse 8-bit frames need a single core; dense ones need about 5 cores.

**Compute for space**: per TB of lz4 on disk, thaumatin takes 1.9 core-hours and frees 0.68 TB;
silicon 2.8 to 3.8 core-hours for 0.73 to 0.76 TB; the s3DXRD scan 2.3 core-hours for 0.67 TB;
CeO2 0.5 to 0.6 core-hours for 0.10 to 0.12 TB.  That is 3 to 5 core-hours per TB freed, on sparse
and dense data alike.

## Other machines

**POWER9** (`bench/results/results_power9.json`: `bench/sweep.py` on one core of a `low-p9gpu`
node, gcc 12.4 `-O3`, 2026-12-06, every case but s3DXRD).  neoshuf's VSX transpose runs at 3.5 to
4 GB/s (x86: 12 to 15), with only a small (5 to 8 %) dip where a bit plane is a multiple of 4096
bytes.  Every encoder runs at 0.5 to 2.2 GB/s, 1.2 to 2.2 times faster than with kcb's plain C
transpose, and the ratios are the same as on x86.  But the speed gain is smaller than on x86: pac
zstd is 1.2 to 1.5 times faster than stock zstd level 2 on the dense frames (CeO2), and 0.83 to
1.02 times its speed on the sparse ones; pac lz4 runs at 0.7 to 0.9 times stock lz4 (56 kB).  The
repack (lz4 8 kB to zstd 248 kB) does 0.7 to 1.5 GB/s of pixels.  The narrow transpose stays off
by default there: its packing is plain C off x86 and AArch64, and turning it on made pac zstd 1.1
to 4.5 times slower in a quick check.

**Apple M2** (one performance core, Apple clang 21, not with the `bench/` scripts: a loop over
frames in memory, 2026-12-05).  pac zstd 248 kB encodes thaumatin at 3.3 GB/s, silicon (gaps 0)
at 4.8, three thermolysin data sets (Zenodo 1443110, Eiger X 16M) at 2.7 to 3.4 and CeO2 uint32
at 1.5, with the same ratios as on x86.  Profiled with `sample`, the time is about one third pac's parse, one third
zstd's entropy stage (as fast as on x86) and the rest the bit transpose and zstd's sequence
handling.  With kcb, whose transpose is plain C on ARM, the same encoder ran at 1.6 to 2.2 GB/s.

## Reproducing

    git submodule update --init
    make                              # build/libpacbench.so
    python3 bench/get_data.py         # 2.6 GB from Zenodo into bench/data, checked by md5
    python3 bench/sweep.py --core 20  # about 15 minutes; writes bench/results/results.json
    python3 bench/plot.py             # docs/repack_gain.png and docs/results.md
    python3 bench/plot_summary.py     # docs/pareto.png
    python3 bench/bench_repack.py bench/data/thaumatin_9_1_000001.h5 data --as-detector
    python3 bench/empty_frame.py      # docs/empty_frame.md

    python3 bench/check_files.py /my/data   # do my own HDF5 files go through, and how small do they get?

`python3 bench/get_data.py --s3dxrd` adds the optional test case: it fetches an 18 GB archive of
the Battery Imaging Library (S3DXRD at ESRF ID11, data set 1,
[10.5281/zenodo.19453256](https://doi.org/10.5281/zenodo.19453256)) and extracts one scan file,
uint32 frames exactly as the detector software wrote them.

Python needs numpy, h5py, hdf5plugin and matplotlib.  The data: `thaumatin_9_1_000001.h5` (Eiger2
16M, [10.5281/zenodo.2412270](https://doi.org/10.5281/zenodo.2412270)); `silicon_u16_zstd2_256k.h5`,
`ceo2_u32_zstd2_256k.h5` and `mask.h5` (Eiger2 4M CdTe at ESRF ID11,
[10.5281/zenodo.23361659](https://doi.org/10.5281/zenodo.23361659)).

## Status

A working prototype, measured on four public data sets.

- Parse kernels: SSE2, AVX2 and AVX-512BW on x86; VSX on POWER (little endian), tested on POWER9;
  NEON on AArch64, tested and profiled on an Apple M2 (see Other machines).
  The portable C path passes on x86 (64 and 32 bit), POWER9 and a 32-bit Raspberry Pi (ARMv7).
  The narrow-transpose packing is SSE2, NEON or plain C.  Big-endian is not tested.
- Windows: the tests pass built with Visual C++ 2008 (32 bit) and VS 2019; see
  [build.md](build.md).
- CI: Linux x86 (gcc, clang, sanitizers, an old gcc), AArch64, macOS, 32-bit x86, ARMv7 and
  ppc64le in containers, MSVC 64 and 32 bit.
- The tests are round trips over synthetic patterns, sizes and block sizes, and damaged input to
  the repack, also under the sanitizers; libFuzzer targets (`make fuzz`, `make fuzz-replay`)
  cover `pac_compress_chunk` and `pac_repack_chunk` (kept out of CI).
