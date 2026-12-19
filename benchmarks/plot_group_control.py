import csv
import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt

with open("results/group_control_benchmark.csv") as f:
    rows = list(csv.DictReader(f))

workers = [int(r["active_workers"]) for r in rows]
pause = [float(r["pause_ms"]) for r in rows]
resume = [float(r["resume_ms"]) for r in rows]

plt.figure(figsize=(10, 6))

plt.plot(workers, pause, marker="o",
         linewidth=2, label="Pause response")

plt.plot(workers, resume, marker="s",
         linewidth=2, label="Resume response")

plt.xlabel("Number of active image worker processes")
plt.ylabel("Mean response time (milliseconds)")
plt.title("Process Group Pause and Resume Performance")

plt.xticks(workers)
plt.grid(alpha=0.3)
plt.legend()
plt.tight_layout()

plt.savefig(
    "graphs/group_control_performance.png",
    dpi=200
)

print("PASS: Group performance graph generated.")
