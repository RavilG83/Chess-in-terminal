"""Summarize paired runs. Mate rows never count as centipawns."""
import csv
import statistics
import sys

with open(sys.argv[1], newline="") as src:
    rows = list(csv.DictReader(src))
paired = {}
for r in rows:
    paired.setdefault(r["engine"], {})[int(r["id"])] = r
common = set.intersection(*({i for i, r in group.items() if r["loss_cp"]}
                            for group in paired.values()))
print("Positions with numeric scores in every run:", len(common))
for name, group in paired.items():
    data = list(group.values())
    loss = [int(group[i]["loss_cp"]) for i in common]
    print(name, "best moves:", sum(int(r["exact"]) for r in data), "/", len(data),
          "depth:", round(statistics.mean(int(r["depth"]) for r in data), 2),
          "NPS:", round(sum(int(r["nodes"]) for r in data) * 1e6 /
                        max(1, sum(int(r["us"]) for r in data))))
    if loss:
        print("Mean loss:", round(statistics.mean(loss), 2), "cp; >=100 cp:", sum(v >= 100 for v in loss))
    for i, r in group.items():
        if i not in common:
            print("  id", i, r["best"], "vs", r["played"], "mate distances (reference/played)",
                  r["sf_mate"] or "-", r["played_mate"] or "-")
