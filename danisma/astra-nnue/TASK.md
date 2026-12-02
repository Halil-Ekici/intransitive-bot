# Task for Astra: NNUE evaluation (trainer + integer inference) for the Intransitive engine

Context: we are building a near-perfect engine for "Intransitive" (rules: `../girdi/RULES.md`). The C++ engine core is in
`../girdi/src/rps.h` and `../girdi/src/board.cpp` (read-only copies; bitboards in `unsigned __int128`, `Position` struct with
`pc[color][type]`, `sq[81]` = -1 or color*3+type, `stm`, `rule`). The engine currently uses a hand-made linear evaluation and
reaches ~3M nodes/s. We want a small NNUE-style network trained on self-play data, with fast integer inference.

Compiler (no MSVC/gcc on this machine): `py -3 -m ziglang c++ -O3 -march=native -std=c++20 file1.cpp file2.cpp -o out.exe`
(Zig 0.17.1 / clang, libc++; `bits/stdc++.h` is NOT available, use explicit headers). The CPU is an i7-9750H (AVX2, 6 cores / 12 threads).
No Python ML libraries except numpy; do not pip install anything. Write the trainer in C++.

Hard constraints:
- Work only inside this folder (`danisma/astra-nnue`). Do NOT delete any file anywhere. `../girdi` is read-only.
- Create `report.md` early and update it after every milestone (you may be cut off by usage limits; partial progress must survive).
- Keep CPU use reasonable: use at most 6 threads; other jobs are running on this machine.

## Data format
Text lines `<position string>;<score>;<result>`; see `../girdi/sample_data.txt` (a small sample; the real files will be millions of lines).
- position string as in RULES.md (ranks 1..9, uppercase blue, side to move "b"/"r", plies counter).
- score: search score in centipawn-like units from the SIDE TO MOVE's perspective (|score| < 29000; mate scores excluded).
- result: game result from BLUE's perspective: 1 = blue won, 0.5 = draw, 0 = red won.

## Network (you may improve it if you justify it in report.md)
- Two perspectives (side to move, opponent). For perspective color c, each piece (color pc, type t, square s) activates input
  index `((pc == c ? 0 : 1) * 3 + t) * 81 + rs` where `rs = (c == BLUE) ? s : 80 - s` (180-degree rotation, so each
  perspective sees its own base at a1). 486 inputs per perspective; at most 20 active.
- Shared feature transformer 486 -> H (start with H = 256) with bias, applied to both perspectives.
- Concatenate [stm accumulator, opponent accumulator] -> activation (clipped ReLU or SCReLU, your choice) -> 1 output.
  (Optionally one small hidden layer if it clearly helps validation loss; inference speed matters a lot.)
- Output in the engine's centipawn-like scale. Loss: MSE between sigmoid(out / K) and target, where
  target = lambda * result_stm + (1 - lambda) * sigmoid(score / K); defaults lambda = 0.7, K = 200 (make both CLI options).

## Deliverables
1. `train.cpp`: standalone multithreaded trainer (float32, Adam or similar, minibatches, shuffle, validation split,
   lr schedule). CLI: data files (several), epochs, batch size, lr, lambda, K, hidden size, threads, output prefix,
   optional init checkpoint to continue training. Prints train/validation loss per epoch. Saves a float checkpoint and a
   quantized network file. Must handle ~10-30 million positions within 16 GB RAM (encode positions compactly, e.g. as a
   list of active feature indices + score + result, not as dense vectors).
2. `nnue.h` / `nnue.cpp`: integer inference for the engine:
   - `bool nnueLoad(const char *path);`
   - `struct Accumulator { alignas(32) int16_t v[2][H]; };` (index by color BLUE/RED, not by stm)
   - `void nnueRefresh(const Position &p, Accumulator &acc);`
   - `void nnueAddPiece(Accumulator &acc, int color, int type, int sq);` and `nnueRemovePiece(...)` (for both perspectives),
     so the engine can update incrementally on make/unmake (or copy-make).
   - `int nnueEvaluate(const Accumulator &acc, int stm);` returns the score for the side to move.
   Use AVX2 intrinsics or code the compiler auto-vectorizes well; report the measured evaluations per second.
3. `test.cpp`: loads a trained net, checks quantized integer output vs float forward pass on 2000 positions from the
   data (report max/mean abs difference), and checks that incremental updates through random legal move sequences give
   exactly the same accumulator as a full refresh.
4. Train a first network on `../girdi/sample_data.txt` just to prove the pipeline works end to end (it is too small to be
   good; that is fine). Report validation loss vs the trivial baseline (predicting the mean).
5. `report.md`: design, file format of the quantized net, quantization scheme and scales, how to call everything,
   measured speeds, and open issues.

Be careful about correctness: perspective handling, the 180-degree rotation, the stm/opponent order at the output, and
the result conversion from blue's perspective to the side-to-move perspective.
