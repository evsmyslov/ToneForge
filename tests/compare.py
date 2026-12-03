"""Alternate baseline and candidate on the same runner and summarize DSP wall time."""
import pathlib
import re
import statistics
import subprocess
import sys
import tempfile

row = re.compile(r"^(.+? \d+ Hz \d+ frames), peak [^,]+, p50/p99 DSP budget ([\d.eE+-]+)% / ([\d.eE+-]+)%$")
runs = [{}, {}]
with tempfile.TemporaryDirectory() as folder:
    for index in [0, 1, 1, 0, 0, 1]:
        exe = pathlib.Path(sys.argv[index + 1]).resolve()
        subprocess.run([exe, "--self-test"], cwd=folder, check=True, timeout=250)
        report = (pathlib.Path(folder) / "toneforge-check.txt").read_text()
        assert report.endswith("PASS\n")
        for line in report.splitlines():
            if match := row.match(line):
                name, p50, p99 = match.groups()
                runs[index].setdefault(name, []).append((float(p50), float(p99)))
assert runs[0].keys() <= runs[1].keys() and len(runs[0]) == 70
with open("performance.md", "w", encoding="utf8") as out:
    print("# Windows x64 Release DSP comparison\n", file=out)
    print("Three runs per executable, alternating on one runner. Values are percentages of one block deadline. The aggregate is the median across 70 preset/rate/buffer combinations. Offline DSP only. Physical I/O latency and UI load during live play are unmeasured.\n", file=out)
    results = {}
    for name in runs[0]:
        results[name] = [statistics.median(row[col] for row in run[name]) for run in runs for col in (0, 1)]
    print("| Condition | Previous p50 | Previous p99 | Studio p50 | Studio p99 |\n|---|---:|---:|---:|---:|", file=out)
    for name, values in [("Median", list(map(statistics.median, zip(*results.values())))), *results.items()]:
        print("|", name, "|", " | ".join(f"{x:.3f}" for x in values), "|", file=out)
