#!/usr/bin/env python3
"""Turn a LUMAX_TRACE file into a self-contained flamechart page plus a stage summary.

usage: flamechart.py trace.json [out.html]
The raw trace can also be opened in https://ui.perfetto.dev for the full timeline.
"""
import html
import json
import sys

STAGES = ["compositor -> Lumax", "wait for encoder", "convert", "VideoToolbox encode",
          "wait for sender", "packetize + send"]
COLORS = {"frame": "#8a8f98", "compositor -> Lumax": "#d1495b", "wait for encoder": "#edae49",
          "convert": "#66a182", "VideoToolbox encode": "#2e86ab", "wait for sender": "#9d6b9e",
          "packetize + send": "#00798c", "FEC": "#c97b3d", "send batch": "#3b8ea5"}


def load(path):
    events = []
    with open(path) as f:
        for line in f:
            line = line.strip().rstrip(",")
            if line.startswith("{"):
                try:
                    events.append(json.loads(line))
                except ValueError:
                    pass  # a line cut off while the host was still writing
    return events


def pct(values, q):
    values = sorted(values)
    return values[min(len(values) - 1, int(q * len(values)))]


def main():
    trace = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else trace + ".html"
    events = load(trace)
    # Frame numbers restart with every stream, so a frame's spans are matched by number and by time.
    by_number = {}
    for e in events:
        if e["args"]["frame"] >= 0:
            by_number.setdefault(e["args"]["frame"], []).append(e)
    frames, roots = {}, {}
    for e in events:
        if e["name"] == "frame":
            key = len(roots)
            roots[key] = e
            frames[key] = [x for x in by_number[e["args"]["frame"]]
                           if e["ts"] - 1 <= x["ts"] and x["ts"] + x["dur"] <= e["ts"] + e["dur"] + 1]
    if not roots:
        sys.exit("no complete frames in trace")

    rows = []
    for name in ["frame"] + STAGES + ["FEC", "send batch"]:
        totals = [sum(e["dur"] for e in frames[n] if e["name"] == name) / 1000
                  for n in roots if any(e["name"] == name for e in frames[n])]
        if totals:
            rows.append((name, pct(totals, 0.5), pct(totals, 0.95), pct(totals, 0.99), max(totals), len(totals)))
    inputs = [e["dur"] / 1000 for e in events if e["name"] == "input inject"]
    if inputs:
        rows.append(("input inject", pct(inputs, 0.5), pct(inputs, 0.95), pct(inputs, 0.99), max(inputs), len(inputs)))

    ordered = sorted(roots, key=lambda n: roots[n]["dur"])
    picks = [("Median frame", ordered[len(ordered) // 2]),
             ("95th percentile frame", ordered[min(len(ordered) - 1, int(0.95 * len(ordered)))]),
             ("Worst frame", ordered[-1])]
    scale = max(roots[n]["dur"] for _, n in picks)

    def flame(number):
        root = roots[number]
        bars = []
        for e in frames[number]:
            depth = 0 if e["name"] == "frame" else (2 if e["name"] in ("FEC", "send batch") else 1)
            left = (e["ts"] - root["ts"]) / scale * 100
            width = max(e["dur"] / scale * 100, 0.15)
            label = f'{html.escape(e["name"])} {e["dur"] / 1000:.2f} ms'
            bars.append(f'<div class="bar" title="{label}" style="left:{left:.3f}%;width:{width:.3f}%;'
                        f'top:{depth * 26}px;background:{COLORS.get(e["name"], "#666")}">{label}</div>')
        return f'<div class="flame">{"".join(bars)}</div>'

    body = [f"<h1>Game to Moonlight: host pipeline</h1><p>{len(roots)} frames. Hover a bar for its time. "
            "Not visible from the host: the game's own render before the compositor, network transit, "
            "and client decode and display.</p>"]
    for title, number in picks:
        body.append(f"<h2>{title} (#{roots[number]['args']['frame']}, {roots[number]['dur'] / 1000:.2f} ms)</h2>{flame(number)}")
    body.append("<h2>All frames, milliseconds</h2><table><tr><th>stage</th><th>p50</th><th>p95</th>"
                "<th>p99</th><th>max</th><th>n</th></tr>")
    for name, p50, p95, p99, worst, n in rows:
        body.append(f"<tr><td>{html.escape(name)}</td><td>{p50:.2f}</td><td>{p95:.2f}</td>"
                    f"<td>{p99:.2f}</td><td>{worst:.2f}</td><td>{n}</td></tr>")
        print(f"{name:22} p50 {p50:8.2f}  p95 {p95:8.2f}  p99 {p99:8.2f}  max {worst:8.2f}  n {n}")
    body.append("</table>")
    style = ("body{font:14px system-ui;margin:24px;background:#fff;color:#111}"
             ".flame{position:relative;height:80px}.bar{position:absolute;height:24px;overflow:hidden;"
             "white-space:nowrap;color:#fff;font-size:11px;line-height:24px}"
             "table{border-collapse:collapse}td,th{padding:3px 12px;text-align:right;border-bottom:1px solid #ddd}"
             "td:first-child{text-align:left}")
    with open(out, "w") as f:
        f.write(f"<!doctype html><meta charset=utf-8><title>Stream flamechart</title><style>{style}</style>" + "".join(body))
    print("wrote", out)


if __name__ == "__main__":
    main()
