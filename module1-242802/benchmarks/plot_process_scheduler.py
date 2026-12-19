import csv
import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt

jobs = []
fcfs = []
sjf = []

with open("results/process_scheduler_benchmark.csv") as file:
    reader = csv.DictReader(file)

    for row in reader:
        jobs.append(int(row["jobs"]))
        fcfs.append(float(row["fcfs_seconds"]))
        sjf.append(float(row["sjf_seconds"]))

plt.figure(figsize=(10, 6))

plt.plot(
    jobs,
    fcfs,
    marker="o",
    linewidth=2.5,
    markersize=7,
    label="FCFS"
)

plt.plot(
    jobs,
    sjf,
    marker="s",
    linewidth=2.5,
    markersize=7,
    label="SJF"
)

plt.title(
    "Module 1: FCFS vs SJF Performance Comparison",
    fontsize=15,
    fontweight="bold"
)

plt.xlabel("Number of Image Jobs", fontsize=12)
plt.ylabel("Total Completion Time (seconds)", fontsize=12)

plt.xticks(jobs)
plt.grid(True, linestyle="--", alpha=0.4)
plt.legend(fontsize=11)

plt.figtext(
    0.5,
    0.01,
    "3 concurrent workers | Debug build | Mean of 3 runs per algorithm",
    ha="center",
    fontsize=9
)

plt.tight_layout(rect=[0, 0.04, 1, 1])

plt.savefig(
    "graphs/process_scheduler_comparison.png",
    dpi=300,
    bbox_inches="tight"
)

plt.close()

print("SUCCESS: FCFS vs SJF graph generated.")
