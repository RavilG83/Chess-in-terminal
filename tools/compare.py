"""Measure move quality on a fixed list of UCI histories. No network access."""
import argparse
import csv
from pathlib import Path
import statistics
import subprocess

import chess
import chess.engine


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--positions", type=Path, default=Path(__file__).with_name("positions.txt"))
    parser.add_argument("--stockfish", default="stockfish", help="native Stockfish executable or path to single-thread JS build")
    parser.add_argument("--engine", default="./build/chess_engine")
    parser.add_argument("--baseline", help="optional v2_runner binary")
    parser.add_argument("--ms", type=int, default=1500)
    parser.add_argument("--depth", type=int, default=12)
    parser.add_argument("--sf-depth", type=int, default=12)
    parser.add_argument("--out", default="results.csv")
    parser.add_argument("--recorded", nargs="+", help="reuse saved batch outputs, in baseline then engine order")
    args = parser.parse_args()
    positions = args.positions.read_text().splitlines()
    programs = {"v3": args.engine}
    if args.baseline:
        programs = {"v2": args.baseline, **programs}
    if args.recorded and len(args.recorded) != len(programs):
        parser.error("Provide one recorded file per engine")
    results = {}
    for i, (name, exe) in enumerate(programs.items()):
        if args.recorded:
            output = Path(args.recorded[i]).read_text()
        else:
            output = subprocess.run([exe, "--batch", str(args.ms), str(args.depth)],
                                    input="\n".join(positions)+"\n", check=True,
                                    stdout=subprocess.PIPE, text=True).stdout
            Path(str(args.out)+"."+name+".txt").write_text(output)
        results[name] = output.splitlines()
        if len(results[name]) != len(positions):
            raise ValueError(f"{name}: incomplete batch")
    cmd = ["node", args.stockfish] if args.stockfish.endswith(".js") else [args.stockfish]
    limit = chess.engine.Limit(depth=args.sf_depth)
    rows = []
    with chess.engine.SimpleEngine.popen_uci(cmd) as sf, open(args.out, "w", newline="") as out:
        print(sf.id, flush=True)
        for i, line in enumerate(positions):
            board = chess.Board()
            for uci in line.split():
                board.push_uci(uci)
            def analyse(move=None):
                info = sf.analyse(board, limit, game=object(), root_moves=[move] if move else None)
                score = info["score"].pov(board.turn)
                return info["pv"][0], score.score(mate_score=100000), score.mate()
            ref, score, mate = analyse()
            cache = {ref: (score, mate)}
            for name, output in results.items():
                uci, cp, depth, nodes, us = output[i].split()
                move = board.parse_uci(uci)
                if move not in cache:
                    cache[move] = analyse(move)[1:]
                played, played_mate = cache[move]
                # Mate scores aren't centipawns. Report them separately.
                loss = max(0, score-played) if mate is None and played_mate is None else None
                row = dict(id=i+1, engine=name, fen=board.fen(), best=board.san(ref),
                           played=board.san(move), exact=int(ref == move),
                           sf_cp=score if mate is None else "", sf_mate=mate,
                           played_cp=played if played_mate is None else "", played_mate=played_mate,
                           loss_cp=loss, engine_white_cp=int(cp), depth=int(depth),
                           nodes=int(nodes), us=int(us))
                if not rows:
                    writer = csv.DictWriter(out, fieldnames=row)
                    writer.writeheader()
                writer.writerow(row)
                rows.append(row)
            out.flush()
    for name in programs:
        data = [r for r in rows if r["engine"]==name]
        losses = [r["loss_cp"] for r in data if r["loss_cp"] is not None]
        nps = sum(r["nodes"] for r in data)*1000000/max(1,sum(r["us"] for r in data))
        print(name, "exact", sum(r["exact"] for r in data), "/", len(data),
              "mean loss (cp)", round(statistics.mean(losses), 2) if losses else "n/a",
              "n", len(losses), "depth", statistics.mean(r["depth"] for r in data), "nps", round(nps))


if __name__ == "__main__":
    main()
