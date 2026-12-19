import csv
import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt

jobs = []
static_times = []
dynamic_times = []

with open("results/thread_pool_benchmark.csv", "r") as file:
    reader = csv.DictReader(file)

    for row in reader:
        jobs.append(int(row["jobs"]))
        static_times.append(float(row["static_seconds"]))
        dynamic_times.append(float(row["dynamic_seconds"]))

plt.figure(figsize=(11, 7))

plt.plot(
    jobs,
    static_times,
    marker="o",
    linewidth=2.5,
    label="Static Scheduling"
)

plt.plot(
    jobs,
    dynamic_times,
    marker="s",
    linewidth=2.5,
    label="Dynamic Scheduling"
)

plt.title(
    "Module 2: Static vs Dynamic Thread Scheduling",
    fontsize=16,
    fontweight="bold"
)

plt.xlabel("Number of Image Jobs", fontsize=12)
plt.ylabel("Average Completion Time (seconds)", fontsize=12)

plt.xticks(jobs)
plt.ylim(bottom=0)

plt.grid(True, linestyle="--", alpha=0.4)
plt.legend(fontsize=11)

plt.figtext(
    0.5,
    0.02,
    "4 worker threads | 2 logical CPUs | Debug build | Mean of 3 runs",
    ha="center",
    fontsize=10
)

plt.tight_layout(rect=[0, 0.05, 1, 1])

plt.savefig(
    "graphs/thread_pool_comparison.png",
    dpi=300,
    bbox_inches="tight"
)

plt.close()

print("GRAPH GENERATED SUCCESSFULLY")
print("Saved: graphs/thread_pool_comparison.png")
