#!/usr/bin/env python3
"""Line and function coverage of src/** from a -DBX_COVERAGE=ON build.

Uses only gcov (gcc's own tool) so nothing extra has to be installed.
Run ctest in the coverage build first, then:

    scripts/coverage_report.py --build build-cov --source . --output build-cov/coverage.md
    scripts/coverage_report.py --build build-cov --source . --update-doc docs/coverage.md

--update-doc replaces the text between the markers
<!-- coverage:begin --> and <!-- coverage:end --> in an existing document and
keeps the hand-written parts around them.
"""
import argparse
import collections
import json
import os
import subprocess
import sys

CHAT_PARTS = ("chat", "history", "conversation", "message", "notification", "pull",
              "unread", "composer", "workspace", "desktop_notification")


def gcno_files(build):
    for root, _dirs, files in os.walk(build):
        for name in files:
            if name.endswith(".gcno"):
                yield os.path.join(root, name)


def run_gcov(build, objects):
    by_dir = collections.defaultdict(list)
    for path in objects:
        by_dir[os.path.dirname(path)].append(path)
    for directory, files in sorted(by_dir.items()):
        for start in range(0, len(files), 50):
            chunk = files[start:start + 50]
            result = subprocess.run(
                ["gcov", "--json-format", "--stdout", "--demangled-names",
                 "--object-directory", directory] + chunk,
                cwd=build, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=False)
            for line in result.stdout.decode("utf-8", "replace").splitlines():
                line = line.strip()
                if line.startswith("{"):
                    yield json.loads(line)


def collect(build, source):
    src_root = os.path.realpath(os.path.join(source, "src")) + os.sep
    lines = collections.defaultdict(dict)       # file -> line -> count
    functions = collections.defaultdict(dict)   # file -> (name, line) -> count
    for doc in run_gcov(build, list(gcno_files(build))):
        cwd = doc.get("current_working_directory", build)
        for item in doc.get("files", []):
            path = item["file"]
            if not os.path.isabs(path):
                path = os.path.join(cwd, path)
            path = os.path.realpath(path)
            if not path.startswith(src_root):
                continue
            rel = os.path.relpath(path, os.path.realpath(source))
            file_lines = lines[rel]
            for entry in item.get("lines", []):
                number = entry["line_number"]
                file_lines[number] = max(file_lines.get(number, 0), entry["count"])
            file_functions = functions[rel]
            for entry in item.get("functions", []):
                key = (entry.get("demangled_name") or entry["name"], entry["start_line"])
                file_functions[key] = max(file_functions.get(key, 0), entry["execution_count"])
    return lines, functions


def summarize(lines, functions):
    rows = []
    for rel in sorted(lines):
        counts = lines[rel]
        total = len(counts)
        hit = sum(1 for value in counts.values() if value > 0)
        funcs = functions.get(rel, {})
        rows.append({
            "file": rel,
            "lines": total,
            "hit": hit,
            "miss": total - hit,
            "functions": len(funcs),
            "functions_hit": sum(1 for value in funcs.values() if value > 0),
            "missed_functions": sorted(key for key, value in funcs.items() if value == 0),
            "missed_lines": sorted(number for number, value in counts.items() if value == 0),
        })
    return rows


def percent(part, whole):
    return 100.0 * part / whole if whole else 100.0


def render(rows):
    total = sum(row["lines"] for row in rows)
    hit = sum(row["hit"] for row in rows)
    ftotal = sum(row["functions"] for row in rows)
    fhit = sum(row["functions_hit"] for row in rows)
    out = []
    out.append("Lines: **%.1f %%** (%d of %d), functions: **%.1f %%** (%d of %d), files: %d."
               % (percent(hit, total), hit, total, percent(fhit, ftotal), fhit, ftotal, len(rows)))
    out.append("")
    out.append("### Modules by uncovered lines")
    out.append("")
    modules = collections.defaultdict(lambda: [0, 0])
    for row in rows:
        module = "/".join(row["file"].split("/")[:2])
        modules[module][0] += row["lines"]
        modules[module][1] += row["hit"]
    out.append("| Module | Lines | Covered | Uncovered |")
    out.append("|---|---:|---:|---:|")
    for module, (lines_total, lines_hit) in sorted(modules.items(), key=lambda kv: -(kv[1][0] - kv[1][1])):
        out.append("| %s | %d | %.1f %% | %d |" % (module, lines_total, percent(lines_hit, lines_total),
                                                 lines_total - lines_hit))
    out.append("")
    out.append("### Files under 50 %, by uncovered lines")
    out.append("")
    out.append("| File | Lines | Covered | Uncovered | Functions covered |")
    out.append("|---|---:|---:|---:|---:|")
    for row in sorted(rows, key=lambda r: -r["miss"]):
        if percent(row["hit"], row["lines"]) >= 50.0:
            continue
        out.append("| %s | %d | %.1f %% | %d | %d/%d |" % (
            row["file"], row["lines"], percent(row["hit"], row["lines"]), row["miss"],
            row["functions_hit"], row["functions"]))
    out.append("")
    out.append("### All files, by uncovered lines")
    out.append("")
    out.append("<details><summary>Table</summary>")
    out.append("")
    out.append("| File | Lines | Covered | Uncovered | Functions covered |")
    out.append("|---|---:|---:|---:|---:|")
    for row in sorted(rows, key=lambda r: -r["miss"]):
        out.append("| %s | %d | %.1f %% | %d | %d/%d |" % (
            row["file"], row["lines"], percent(row["hit"], row["lines"]), row["miss"],
            row["functions_hit"], row["functions"]))
    out.append("")
    out.append("</details>")
    out.append("")
    out.append("### Never-run functions in chats, history, notifications and pull")
    out.append("")
    for row in sorted(rows, key=lambda r: r["file"]):
        name = os.path.basename(row["file"])
        if not any(part in name for part in CHAT_PARTS) or not row["missed_functions"]:
            continue
        out.append("- `%s`: %s" % (row["file"], ", ".join(
            "`%s`:%d" % (fname.split("(")[0], line) for fname, line in row["missed_functions"])))
    out.append("")
    return "\n".join(out)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--output")
    parser.add_argument("--update-doc")
    parser.add_argument("--json", help="write per-file data including uncovered line numbers")
    parser.add_argument("--file", help="print uncovered lines of files whose path contains this text")
    args = parser.parse_args()
    lines, functions = collect(os.path.realpath(args.build), os.path.realpath(args.source))
    rows = summarize(lines, functions)
    if not rows:
        print("no coverage data under %s" % args.build, file=sys.stderr)
        return 1
    if args.file:
        for row in rows:
            if args.file in row["file"]:
                print("%s %.1f%% missed %s" % (row["file"], percent(row["hit"], row["lines"]),
                                               ",".join(map(str, row["missed_lines"]))))
        return 0
    text = render(rows)
    if args.json:
        with open(args.json, "w", encoding="utf-8") as handle:
            json.dump(rows, handle, indent=1, default=list)
    if args.output:
        with open(args.output, "w", encoding="utf-8") as handle:
            handle.write("# Coverage of src/**\n\n" + text)
    if args.update_doc:
        with open(args.update_doc, encoding="utf-8") as handle:
            doc = handle.read()
        begin, end = "<!-- coverage:begin -->", "<!-- coverage:end -->"
        if begin not in doc or end not in doc:
            print("markers missing in %s" % args.update_doc, file=sys.stderr)
            return 1
        head, rest = doc.split(begin, 1)
        _old, tail = rest.split(end, 1)
        with open(args.update_doc, "w", encoding="utf-8") as handle:
            handle.write(head + begin + "\n" + text + "\n" + end + tail)
    if not args.output and not args.update_doc:
        print(text)
    total = sum(row["lines"] for row in rows)
    hit = sum(row["hit"] for row in rows)
    print("lines %.1f%% (%d/%d)" % (percent(hit, total), hit, total), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
