# Intransitive NNUE

## Outcome

The trained 256-wide engine network scores 0.08564970 integer validation MSE against a constant baseline of 0.08810013. The single-thread head reached 27.0 million evaluations/s. The source, executables, sample.ckpt and sample.nnue are in this folder. Build commands, measurements and limitations follow.

## Engine and data inspection

The board core stores square a1 at 0, i9 at 80, and pieces as color * 3 + type. The sample lists consecutive positions, so validation uses a contiguous tail of each file to reduce leakage across adjacent plies. Game IDs are unavailable. The design uses the requested shared 486-input transformer, width 256 by default, clipped ReLU and a direct output head. Zig 0.17.1 is available.

## Integer engine implementation

Implemented the color-indexed accumulator, validated little-endian loader, refresh, incremental add/remove and integer head in `nnue.h` and `nnue.cpp`. The loader stages a candidate before replacing the current model. The AVX2 head widens partial sums to int64, with scalar handling for other targets and widths. The trainer and inference share file constants and feature definitions in `network_format.h`.

## Trainer implementation

`train.cpp` now implements compact 48-byte examples, minibatch Adam with per-worker gradients, epoch shuffling, a decaying learning rate, continuation from a float checkpoint, and quantized export. Validation uses the last floor(10%) accepted rows per file (at least one for files of two or more rows). Input inspection found 17,407 complete records followed by a partial record at line 17,408. The trainer prints rejected line numbers and counts. The source input has been left intact.

## Verification implementation

`test.cpp` samples up to 2,000 positions across its data files by seeded reservoir sampling. An independent square-array forward pass compares the checkpoint to integer inference and checks each accumulator lane and rounded score. The move test uses the supplied engine's move generator and terminal adjudication, then checks every make and unmake against refresh. The single-thread timing loop evaluates precomputed accumulators and consumes all outputs.

## Building and running

Run from this directory in PowerShell. Put Zig's scratch and caches in the task folder when rebuilding. The supplied executables target this machine.

```powershell
$buildDir = Join-Path (Get-Location) '.build'
[void][IO.Directory]::CreateDirectory($buildDir)
$env:TEMP = $buildDir
$env:TMP = $buildDir
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $buildDir 'zig-global'
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $buildDir 'zig-local'
$env:PYTHONDONTWRITEBYTECODE = '1'
(Get-Process -Id $PID).ProcessorAffinity = 63
py -3 -m ziglang c++ -O3 -march=native -std=c++20 train.cpp -o train.exe
py -3 -m ziglang c++ -O3 -march=native -std=c++20 -I../girdi/src test.cpp nnue.cpp ../girdi/src/board.cpp -o test.exe
.\train.exe ../girdi/sample_data.txt --epochs 8 --batch 256 --lr 0.001 --lambda 0.7 --K 200 --hidden 256 --threads 4 --out sample
.\test.exe sample.nnue sample.ckpt ../girdi/sample_data.txt
```

Pass multiple data filenames separated by spaces. To continue, add `--init sample.ckpt`, specify the number of **additional** epochs and use a new output prefix (for example `--out continued`). Model width is inferred on load. For custom widths from 1 through 1024, compile all engine/test translation units with the same `-DNNUE_HIDDEN=<width>`. The engine rejects files with a different width. Match the original data order, thread count, batch size, lambda, K and base learning rate to reproduce uninterrupted training.

## Evaluation and training conventions

For a piece on engine square s, the input row is `(3 * enemy + type) * 81 + square`, where enemy is relative to the accumulator color. Blue uses s and red uses 80 − s. Bias plus all active rows gives one accumulator per color. Clip each lane to [0, 1], dot the first output row with the side to move and the second with its opponent, add output bias, then multiply by 256 to return centipawns. The float trainer predicts `sigmoid(cp / K)`. Its target mixes the result (from the moving side's viewpoint) with `sigmoid(search_score / K)`. Search scores are already relative to the mover, while red's game result is `1 − result_blue`.

Shuffling uses a fixed epoch-dependent seed. Workers accumulate private float32 gradients over disjoint parts of a minibatch. The calling thread reduces them and updates weights with Adam (beta1 0.9, beta2 0.999). The learning rate is `base_lr / sqrt(1 + completed_epochs / 4)`. Training MSE is the online minibatch mean weighted by position count. Validation MSE uses frozen end-of-epoch parameters. The checkpoint stores the final epoch. Parameter projection keeps exports representable.

Each row stores 20 uint16 STM-relative feature slots, a count and a precomputed float target in 48 bytes including padding. The opposite perspective is derived on demand. At 30 million rows the payload is 1.44 GB plus 120 MB for uint32 row indices before vector capacity slack. Even a doubling reallocation from 16.8 to 33.6 million row slots temporarily needs about 2.42 GB for both buffers combined. Model, gradients and activation scratch scale with width and threads, independent of row count. This is a capacity estimate.

## File formats and integer arithmetic

Both files are little-endian. Their 32-byte headers contain an eight-byte ASCII magic, then six uint32 fields in order: version (1), input count (486), H, feature scale (1024), output-weight scale (4096), centipawn multiplier (256). There is no padding between arrays.

| Quantized payload after magic `INTRNNQ1` and header fields | Type | Count |
| --- | --- | ---: |
| Transformer weights, feature-major | int16 | 486 × H |
| Transformer bias | int16 | H |
| Output weights, STM row then opponent row | int16 | 2 × H |
| Output bias | int32 | 1 |

Each transformer value is rounded after multiplying by 1024, and each output weight after multiplying by 4096. The output bias uses the product of the two scales. Halfway cases round away from zero. The loader limits each transformer weight and bias to ±1536. With up to 20 pieces the raw signed sum is bounded by 21 × 1536 = 32256. Integer activation clips to [0, 1024]. The head combines both integer dot products and bias into a signed 64-bit sum, then rounds the division by 16384 to the nearest whole centipawn. The AVX2 path uses multiply-add on pairs of int16 lanes and widens after blocks of at most 128 lanes.

The checkpoint magic is `INTRNNF1`. Following the same header are two uint64 values (completed epochs, Adam steps), then three IEEE float32 arrays (parameters, first moments, second moments). Each has `489 × H + 1` entries in the parameter order above. H=256 yields a 250,404-byte engine network.

## Engine integration

Add `nnue.cpp` to the build and the engine's `rps.h` directory to its include path. Call `nnueLoad(path)` before starting search workers and check its boolean result. Refresh an accumulator at the root. For each make, remove the mover from its origin, remove any captured piece at its destination, then add the mover at the destination. Call `nnueEvaluate(acc, p.stm)` after the board changes side. For unmake, reverse those piece changes, or restore the parent's saved accumulator. All add/remove arguments use absolute board coordinates and actual piece colors. Refresh active accumulators after a successful model reload.

## Sample training results

Zig built the trainer successfully. The eight-epoch command above accepted 17,407 rows and skipped the single truncated final row. It used 15,667 training and 1,740 validation positions. The training mean target was 0.49755347. A constant predictor at this value scored 0.08810013 validation MSE, independently reproduced from the text data. The stored final model reached 0.08561954, a 2.82% relative reduction. Epoch 6 had the lowest observed validation MSE, 0.08427873. The exported files contain epoch 8.

| Epoch | Online train MSE | Validation MSE |
| ---: | ---: | ---: |
| 1 | 0.05671075 | 0.08622072 |
| 2 | 0.04110187 | 0.08991379 |
| 3 | 0.03578681 | 0.08890811 |
| 4 | 0.03140603 | 0.08701807 |
| 5 | 0.02744507 | 0.08875801 |
| 6 | 0.02390566 | 0.08427873 |
| 7 | 0.02069659 | 0.08500515 |
| 8 | 0.01780938 | 0.08561954 |

## Integer verification and throughput

The supplied Zig/Clang toolchain built the verifier against the read-only board core. On 2,000 seeded sample positions (977 blue and 1,023 red to move), the mean absolute difference between the rounded integer score and the unrounded float score was **0.386698 cp**. The maximum was **2.095926 cp**. All accumulator lanes and final integer scores agreed with the independent checkpoint quantization oracle.

Across 100 seeded random legal walks, all **23,380 makes and 23,380 unmakes** matched full refresh byte-for-byte, including 429 captures. The evaluation-only benchmark made 40,512,000 calls in 1.502293 s on one thread, or **26,966,773 evaluations/s**. Each pass cycled through 2,000 precomputed accumulators and accumulated the returned scores (checksum −347,592,960). This measures the output head with existing accumulators. Whole-engine search also pays for move generation, updates, copying and memory traffic.

## Continuation and independent validation

Training four epochs, reloading the checkpoint, and training four more reproduced the uninterrupted eight-epoch run byte-for-byte for both files. The published network SHA-256 is B8498503431C6A90496985E5D11F07C08261AA309A126B96313A98BDC37A1EA8. The float checkpoint SHA-256 is 591F5258F9026848F8D3C79AB1D33660C16FF5CCD37B8BB4A176D7B8FB3E240D.

A separate NumPy calculation read the engine file directly, rebuilt both perspectives and evaluated the rounded integer predictions on all 1,740 held-out positions. Integer validation MSE was 0.08564970, compared with 0.08561954 for the float model. The benchmark used the C++ executable.

## Open issues

The sample supports a pipeline check. Its small size, adjacent plies and lack of game IDs limit estimates of generalization. Training loss fell much more than validation loss. Playing strength, full-search nodes/s and peak memory at 10–30 million rows remain unmeasured. The model sees piece placement and side to move. The engine remains responsible for terminal rules, including the stagnation counter. Checkpoints and quantized files are written at the end of each requested run. A fresh output prefix preserves a previous run if writing is interrupted.
