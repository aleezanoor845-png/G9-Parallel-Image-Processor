import csv
import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
from pathlib import Path

Path("graphs").mkdir(exist_ok=True)

with open("results/buffer_allocator_benchmark.csv") as file:
    rows = list(csv.DictReader(file))

requests = [
    int(row["requests"]) for row in rows
]

first_time = [
    float(row["first_fit_microseconds"])
    for row in rows
]

best_time = [
    float(row["best_fit_microseconds"])
    for row in rows
]

first_unused = [
    float(row["first_fit_unused_bytes"]) / (1024 ** 2)
    for row in rows
]

best_unused = [
    float(row["best_fit_unused_bytes"]) / (1024 ** 2)
    for row in rows
]

def create_graph(first, best, ylabel, title, filename):

    plt.figure(figsize=(10, 6))

    plt.plot(
        requests,
        first,
        marker="o",
        linewidth=2,
        markersize=7,
        color="#2563EB",
        label="First Fit"
    )

    plt.plot(
        requests,
        best,
        marker="s",
        linewidth=2,
        markersize=7,
        color="#EA580C",
        label="Best Fit"
    )

    plt.suptitle(
        title,
        fontsize=16,
        fontweight="bold"
    )

    plt.title(
        "Module 3 - Batch Pipeline | Mean of 5 runs",
        fontsize=10
    )

    plt.xlabel("Number of Allocation Requests")
    plt.ylabel(ylabel)

    plt.legend()

    plt.grid(
        True,
        linestyle="--",
        alpha=0.4
    )

    plt.tight_layout(rect=[0, 0, 1, 0.93])

    plt.savefig(
        filename,
        dpi=300,
        bbox_inches="tight"
    )

    plt.close()

    print("Graph saved:", filename)

create_graph(
    first_time,
    best_time,
    "Total Allocation Time (microseconds)",
    "First Fit vs Best Fit - Allocation Time",
    "graphs/buffer_allocation_time.png"
)

create_graph(
    first_unused,
    best_unused,
    "Cumulative Unused Memory (MiB)",
    "First Fit vs Best Fit - Unused Memory",
    "graphs/buffer_unused_memory.png"
)

print("ALL BUFFER ALLOCATION GRAPHS GENERATED")
