# JPEG-Style Image Compression with Adaptive Block Sizes — CS576 Assignment 2

An implementation of the JPEG transform-coding pipeline for 512x512 raw RGB images, plus an extension that picks the DCT block size based on local image content instead of using a fixed 8x8 grid. Encoder and decoder are both written from scratch, and the program runs the full round trip in one invocation and displays the reconstructed image in a wxWidgets window.

Mode 1 is the baseline: uniform 8x8 block DCT, as in standard JPEG. Mode 2 is the extension: a quadtree decomposition into 32x32, 16x16, or 8x8 blocks, chosen per region by luminance variance, so flat areas are coded with large blocks and detailed areas with small ones.

## Requirements

- A C++17 compiler (GCC 12.2+, or clang 15+ on macOS)
- CMake 3.5 or higher
- `gzip` on `PATH`, used to measure compressed size during rate control
- On Linux, X11 development headers

wxWidgets is vendored under `dependency/wxWidgets` and is compiled with the project, so there is nothing to install separately. The first build is slow because the dependency is built from source; later builds are fast.

## Build

```
cmake -S . -B build
cmake --build build
```

This produces `MyImageApplication` in `build/`. With VS Code and the CMake Tools extension, run `CMake: Configure` then `CMake: Build` from the command palette, and set `CMake Tools` as the configuration provider so IntelliSense resolves the dependency headers.

## Usage

Run from inside `build/`. The compressed file is written one level above the working directory.

```
./MyImageApplication <path-to-rgb-file> <M> <Q> <R>
```

`M` selects the mode, 1 for fixed 8x8 blocks and 2 for adaptive. `Q` is the quantization level: coefficients are divided by `2^Q`. `R` is a target bit-rate in bits per pixel. Exactly one of `Q` and `R` must be `-1` — supplying both, or neither, is rejected. The input must be a 512x512 raw RGB file stored as all R values, then all G, then all B.

```
./MyImageApplication ../../Lena_512_512.rgb 1 3 -1     # baseline, quantization level 3
./MyImageApplication ../../Lena_512_512.rgb 2 3 -1     # adaptive, quantization level 3
./MyImageApplication ../../Lena_512_512.rgb 2 -1 1.5   # adaptive, target 1.5 bits per pixel
```

When `R` is used, the quantization level the encoder settled on is printed after encoding.

Press `B` in the image window to toggle a grid overlay on the block boundaries the encoder actually used. In mode 1 this is a uniform 8x8 lattice; in mode 2 it shows the quadtree, with large blocks over flat regions and clusters of small blocks over edges and texture.

## How it works

RGB is converted to YCrCb with the standard JPEG coefficients. Luminance is level-shifted by −128 so the signal is centered on zero, which keeps the DC coefficient of a mid-gray block small instead of large; the chrominance channels come out of the conversion already centered and need no shift. All three channels are kept at full resolution.

Each block is then transformed with the orthonormal 2D DCT-II. The transform is separable, so instead of evaluating the four-fold sum directly at O(N⁴) per block, the implementation runs a 1D DCT across the rows and then across the columns of the intermediate result, at O(N³). The cosine basis does not depend on the image, so tables for every block size from 2 up to 32 are precomputed once at startup and looked up by size — that is what lets one transform routine serve all the block sizes mode 2 needs.

Quantization is the lossy step: each coefficient is divided by `2^Q` and rounded to an integer. `Q` is a single global quality knob, and raising it by one halves the number of levels, driving more high-frequency coefficients to zero. Those are the coefficients the eye is least sensitive to and also the ones whose loss compresses best.

The quantized coefficients go to `InputImage.DCT` as 32-bit integers. Mode 1 writes three complete planes back to back, Y then Cr then Cb, with blocks in raster order; no headers are needed since every block is 8x8. Mode 2 interleaves instead, writing each block as a size field followed by that block's Y, Cr, and Cb coefficients.

Decoding mirrors the encoder. Coefficients are dequantized by multiplying by `2^Q`, the inverse DCT is applied, the +128 shift is added back to luminance, and the result is converted to RGB. Each component is clamped to `[0, 255]` on the way out, since quantization error can push reconstructed values outside the valid range, especially at block edges under heavy quantization.

## Adaptive block sizes

A fixed grid forces the same tradeoff everywhere. Over a large flat region the transform of every 8x8 block collapses to a DC coefficient and a few near-zero AC terms, yet the encoder still pays to represent all 64 positions in all three channels; a larger block captures the same information with proportionally fewer coefficients. Over a sharp edge the opposite holds — an 8x8 block spans two distinct populations of pixels and the transform spends many high-frequency coefficients describing the discontinuity. The best block size is a function of local content, not a constant.

So mode 2 starts from a 32x32 grid and recursively splits a block into four quadrants when the variance of its luminance exceeds 300, stopping at 8x8. Variance is the right signal because it measures what the transform will struggle with: a low-variance block is nearly constant, so its energy already sits in the DC term and a large block codes it cheaply, while a high-variance block holds structure that a large transform would smear across many coefficients. Luminance drives the decision rather than chrominance because that is the channel whose reconstruction error the eye notices.

The decoder recovers the same subdivision without any separate side channel. At a node of size S it reads the next integer: if it equals S the node was a leaf and the following coefficients belong to it, and if it is smaller the node must have been split, so the decoder rewinds the file pointer and recurses into four children of size S/2. Because the encoder emits leaves in the same depth-first order the decoder walks, the size fields alone are enough to rebuild the tree.

The transform code supports 2x2 and 4x4 blocks, but the encoder deliberately stops at 8x8. Below that, per-block signaling overhead starts to dominate the bit budget, and at any useful `Q` quantization tends to zero out every AC coefficient in such a small block — so what actually gets transmitted is close to a DC value per channel, meaning the encoder spends its overhead storing a downsampled copy of the image plus blocking artifacts. Capping the minimum at 8x8 aims the bit budget at perceptually significant structure instead of high-frequency noise, and gives a lower MSE and visibly more consistent output at the same bit-rate.

## Rate control

When `R` is supplied instead of `Q`, the encoder searches for the quantization level that lands closest to the requested bit-rate from below. Bit-rate decreases monotonically as `Q` rises, so this is a binary search over `Q` in `[0, 10]`, run for 20 iterations. Each iteration re-encodes the image, gzips the result, and computes bits per pixel as the gzipped size in bits over the pixel count. Once the search converges the image is encoded once more at the chosen `Q`, and that encoding is what gets decoded for display.

Gzip stands in for the entropy coding stage. Because coefficients are stored as raw 32-bit integers, the size of the `.DCT` file itself says nothing useful — in mode 1 it is constant regardless of `Q`. Compressing it first gives a number that responds to how many coefficients quantization has zeroed out, which is a reasonable proxy for what a real entropy coder would achieve.

## Differences from the JPEG standard

The pipeline covers transform coding faithfully but is not a conformant JPEG codec. There is no entropy coding stage: standard JPEG applies a zigzag scan, run-length coding of the AC coefficients, DPCM on the DC coefficients across blocks, and Huffman coding, whereas here the quantized coefficients are written as raw integers and gzip only estimates what entropy coding would have achieved. Quantization is uniform rather than using a frequency-dependent matrix, and the same divisor is applied to luminance and chrominance. There is no chroma subsampling. The reader assumes a fixed 512x512 image.

## Files

`InputImage.DCT` holds the quantized coefficients, and `InputImage.DCT.gz` is the gzip used for rate measurement. Both are written to the parent of the working directory, so running from `build/` puts them in the project root.

The source is a single file, `src/Main.cpp`, containing the encoder, decoder, and viewer. `dependency/wxWidgets` is the vendored GUI library and `manifest/` holds the Windows application manifest.

## Note on the starter code

This project builds on the course's cross-platform `ImageDisplay_C++` starter, which supplied the wxWidgets display scaffolding and the raw RGB reader; everything from the color conversion onward is assignment work. Two changes were needed to get the starter to configure with current CMake, and both are already applied: `cmake_minimum_required` was raised to `VERSION 3.5` in `CMakeLists.txt` and in `dependency/wxWidgets/CMakeLists.txt`.
