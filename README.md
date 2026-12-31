<div align="center">

# ♞ Chess in Terminal

**Play both sides. Explore candidate moves. See how the search changes with depth.**

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square)
![CMake](https://img.shields.io/badge/CMake-3.20%2B-315D80?style=flat-square)
![Linux](https://img.shields.io/badge/Linux-CLI-333333?style=flat-square)

[Quick start](#quick-start) · [Commands](#commands) · [Inside the engine](#inside-the-engine) · [Benchmarks](#benchmarks) · [Текст на русском](ENGINE_V3.md)

</div>

A C++20 chess engine and analysis board for the Linux terminal. Enter moves for either side, undo a move to explore a different line, or ask the engine to rank every legal reply. The board highlights the last move and the king in check.

The engine generates moves, evaluates positions and searches the game tree locally. **Stockfish is optional** and used only by the benchmark tools.

## Quick start

You need Git, CMake 3.20 or newer, and a C++20 compiler such as GCC or Clang.

```bash
git clone https://github.com/RavilG83/Chess-in-terminal.git
cd Chess-in-terminal
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/chess_engine
```

By default, the engine analyzes the initial position and each new position for up to about **1.5 seconds**, showing the top **three** lines. The interface uses Russian prompts. Commands and piece letters are in English.

- Start with `./build/chess_engine --no-auto` to analyze on demand.
- Add `--ascii` if your terminal cannot display chess pieces.
- For a local build tuned to your CPU, add `-DCHESS_NATIVE=ON` to the CMake configuration command.

### Find a mate in one

Start with `--no-auto` and paste this line at the chess prompt. You can enter several moves and commands on one line.

```text
f3 e5 g4 top 1 go
```

The last two lines of the analysis show Black's winning move.

```text
1) -M1  Qh4#
Лучший ход: Qh4#  Оценка: -M1
```

The engine suggests a move and waits for you to play it. Enter `Qh4`, then `history`, to see the completed game.

```text
1. f3 e5 2. g4 Qh4# 0-1
```

### Compare every reply to 1.e4

With automatic analysis off, enter the following **inside the chess program**.

```text
new e4 top 20 depth 6 time 10000 go
```

This asks for all 20 replies, with a ten-second budget and a six-ply depth limit. Watch the leading move change between iterations. For a deeper search on the same budget, try `top 1 depth 15 go`.

## Commands

Enter moves in standard algebraic notation (`Nf3`, `exd5`, `Nbd2`, `O-O`, `e8=Q`) or coordinate notation (`g1f3`, `e2e4`, `e7e8q`). The check and mate suffixes are optional on input.

| Command | What it does |
|---|---|
| `go` | Analyze the current position without playing a move. |
| `eval` | Show the static evaluation without searching replies. |
| `auto` | Toggle automatic analysis. Turning it on analyzes the current position. |
| `time 5000` | Set the search budget in milliseconds. Default 1500, range 1–600000. |
| `depth 15` | Set the maximum main search depth in half-moves. Default 12, range 1–60. |
| `top 5` | Request up to five lines. Default 3, range 1–256. |
| `moves` | List legal moves in algebraic notation. |
| `history` | Print the game with move numbers and the result, if known. |
| `undo` | Take back one half-move. |
| `new` | Start a new game and clear the search cache. |
| `clear` | Reset the transposition table and move-ordering heuristics. Keep the board. |
| `help` / `quit` | Show in-game help or exit. |

Settings apply to the next search and persist until the program exits. A search runs synchronously. When time runs out, the engine returns the last fully completed iteration.

### Reading the output

Scores always use **White's perspective**. A score of `+0.35` favors White by about a third of a pawn. A score of `-M2` means the search found a mate for Black in two moves. When Black is to move, the lowest score comes first.

Each line shows a candidate move followed by the expected replies, called the **principal variation**. Forcing moves can extend a line beyond the requested depth. The engine also reports nodes visited, nodes per second (NPS), transposition table hits and cache cutoffs.

## Inside the engine

| Component | Implementation |
|---|---|
| [Position](src/chess.cpp) | Twelve 64-bit bitboards, castling rights, en passant, move counters and Zobrist hashing. |
| [Move generation](src/movegen.cpp) | Precomputed attacks and sliding rays, fixed-capacity move lists and king-safety checks. |
| [Search](src/engine.hpp) | Iterative deepening, negamax, alpha–beta pruning, Principal Variation Search and quiescence search. |
| [Move ordering](src/engine.hpp) | Previous principal variations, cached moves, capture ordering, killer moves and history scores. |
| [Evaluation](src/engine.hpp) | Material, piece-square tables, mobility, pawn structure, open files and king safety. The weights shift toward endgame values as pieces leave the board. |
| [Interface](src/main.cpp) | ANSI board, SAN formatting, coordinate input, game history and interactive search controls. |

The **64 MiB transposition table** stores a move, score, search depth and bound type. A matching board can supply a move-ordering hint even when the game history differs. Score cutoffs also require matching reversible-move history.

## Tests

```bash
ctest --test-dir build --output-on-failure
```

[Move-generation tests](tests/tests.cpp) cover castling through check, en passant, all four promotions, mate and stalemate. They also count the leaf positions reachable from the starting position.

| Perft depth | 1 | 2 | 3 | 4 | 5 |
|---|---:|---:|---:|---:|---:|
| Expected leaves | 20 | 400 | 8,902 | 197,281 | 4,865,609 |

[Search tests](tests/engine_tests.cpp) check repetition keys, mate distances, legal principal variations and agreement between the top three scores and a search of every root move.

## Benchmarks

The v3 benchmark used [100 positions](tools/positions.txt), three candidate lines and a 1,500 ms budget per position. Both engines started each position with a cold cache. The reference was Stockfish 17.1 Lite WASM. The v2 baseline was reconstructed from the earlier implementation.

| Metric | v2 | v3 |
|---|---:|---:|
| Nodes per second, aggregate | 135,985 | 386,232 |
| Mean completed depth, plies | 4.19 | 5.67 |
| Best-move matches, reference depth 12 | 45/100 | 44/100 |
| Best-move matches, reference depth 15 | 40/100 | 47/100 |
| Mean loss, reference depth 15 | 27.10 cp | 17.42 cp |
| Loss of at least one pawn, reference depth 15 | 7/97 | 3/97 |

Average loss uses the 97 positions with numerical scores for both engines and the reference. Mate scores are tracked separately. Both versions found the two mates in one. In position 51, v3 played `bxc5` and allowed a forced mate in six according to the depth-15 reference.

These results describe one run on a small, partly correlated sample. Exact matches vary with reference depth. The figures do not establish an Elo rating or a Chess.com accuracy score.

<details>
<summary><strong>Run the benchmark locally</strong></summary>

Install a Stockfish executable and Python 3 with venv support. From the project root, run the following commands. Adjust the Stockfish path if needed.

```bash
python3 -m venv .venv
.venv/bin/python -m pip install python-chess==1.999
.venv/bin/python tools/compare.py --stockfish /usr/games/stockfish \
  --ms 1500 --depth 12 --sf-depth 15 --out results.csv
.venv/bin/python tools/summary.py results.csv
```

This measures your local build. The CSV records each position, the recommended move, the reference move, scores, depth, nodes and elapsed time. The comparison script evaluates moves from the side-to-move perspective. The engine's own displayed score stays White-relative.

To test a custom set, pass `--positions my-games.txt`. Each line contains a sequence of legal coordinate moves from the initial position, for example `e2e4 e7e5 g1f3`. End each line at a playable position. See [the comparison script](tools/compare.py) for options.

</details>

## Current limits

- You enter moves for both sides. The engine provides analysis and leaves the choice of move to you.
- Threefold repetition and the fifty-move rule trigger automatic draws. Full dead-position detection is still missing.
- The terminal accepts UCI-style coordinates. It does not implement the UCI engine protocol, FEN import or PGN file loading.
