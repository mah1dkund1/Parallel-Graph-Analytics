"""Builds the report and the research paper in report-and-slides from the HTML files here.

The slides are in build_pptx.py.

Charts and tables marked {{name}} in the HTML are made from the CSV files in docs/results.
Needs Python 3 and Google Chrome (or set CHROME to another Chromium browser).
"""
import csv
import os
import pathlib
import re
import subprocess
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
DOCS = HERE.parent
OUT = DOCS.parent / "report-and-slides"
CHROME = os.environ.get("CHROME", r"C:\Program Files\Google\Chrome\Application\chrome.exe")
GRAPHS = [("web-Google", "Google"), ("roadNet-CA", "Roads"),
          ("soc-LiveJournal1", "LiveJournal"), ("com-orkut", "Orkut")]


def ms(suite, **want):
    """Median time of the one CSV row that matches."""
    folder = "cluster" if suite in ("cluster", "onenode") else "i7-14700"
    with open(DOCS / "results" / folder / f"{suite}.csv", newline="") as f:
        rows = [r for r in csv.DictReader(f) if all(r[k] == str(v) for k, v in want.items())]
    assert len(rows) == 1, (suite, want, len(rows))
    return float(rows[0]["median_ms"])


def text(x, y, s, size, anchor="middle", extra=""):
    return (f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" '
            f'stroke="white" stroke-width="3" paint-order="stroke" {extra}>{s}</text>')


def line_chart(series, w, h, size, ink, grid):
    """series: (label, colour, dash, marker, values) at 1, 2, 4, 8 and 16 threads."""
    left, right, top, bottom = size * 3, size * 7.5, size, size * 3.6

    def px(i):
        return left + i * (w - left - right) / 4

    def py(v):
        return h - bottom - v * (h - top - bottom) / 8

    o = [f'<svg viewBox="0 0 {w} {h}" width="{w}" height="{h}" fill="{ink}">']
    for v in (0, 2, 4, 6, 8):
        o.append(f'<path d="M{left} {py(v):.1f}H{w - right}" stroke="{grid}"/>')
        o.append(text(left - size * .6, py(v) + size * .35, f"{v}x", size, "end"))
    for i, t in enumerate((1, 2, 4, 8, 16)):
        o.append(text(px(i), h - bottom + size * 1.5, t, size))
    o.append(text((left + w - right) / 2, h - size * .5, "Number of threads", size))
    for label, colour, dash, marker, vals in series:
        pts = [(px(i), py(v)) for i, v in enumerate(vals)]
        line = " ".join(f"{a:.1f},{b:.1f}" for a, b in pts)
        o.append(f'<polyline fill="none" stroke-width="2.5" stroke="{colour}" '
                 f'stroke-dasharray="{dash}" points="{line}"/>')
        for a, b in pts:
            if marker == "o":
                o.append(f'<circle cx="{a:.1f}" cy="{b:.1f}" r="4.5" fill="{colour}" stroke="white"/>')
            else:
                o.append(f'<rect x="{a - 4:.1f}" y="{b - 4:.1f}" width="8" height="8" '
                         f'fill="white" stroke="{colour}" stroke-width="2"/>')
        x, y = pts[-1]
        o.append(text(x + size * .8, y + size * .1, label, size, "start", 'font-weight="bold"'))
        o.append(text(x + size * .8, y + size * 1.25, f"{vals[-1]:.1f}x", size, "start"))
    return "".join(o) + "</svg>"


def bar_chart(groups, series, w, h, size, ink, grid, top_value=3, step=1, digits=2):
    """series: (label, fill, values); one bar per series in every group."""
    left, top, bottom = size * 2.6, size * 2.6, size * 1.8

    def py(v):
        return h - bottom - v * (h - top - bottom) / top_value

    o = [f'<svg viewBox="0 0 {w} {h}" width="{w}" height="{h}" fill="{ink}">']
    for v in range(0, top_value + 1, step):
        o.append(f'<path d="M{left} {py(v):.1f}H{w}" stroke="{grid}"/>')
        o.append(text(left - size * .5, py(v) + size * .35, f"{v}x", size, "end"))
    gw = (w - left) / len(groups)
    bw = gw * .78 / len(series)
    for g, name in enumerate(groups):
        o.append(text(left + gw * (g + .5), h - size * .4, name, size))
        for s, (_, fill, vals) in enumerate(series):
            x, y = left + gw * (g + .11) + s * bw, py(vals[g])
            o.append(f'<rect x="{x + 1:.1f}" y="{y:.1f}" width="{bw - 2:.1f}" '
                     f'height="{py(0) - y:.1f}" fill="{fill}"/>')
            o.append(text(x + bw / 2, y - 3, f"{vals[g]:.{digits}f}", size * .86))
    x = left
    for label, fill, _ in series:
        o.append(f'<rect x="{x}" y="2" width="{size}" height="{size}" fill="{fill}"/>')
        o.append(text(x + size * 1.4, size * .85 + 2, label, size, "start"))
        x += size * (2.6 + .52 * len(label))
    return "".join(o) + "</svg>"


def scaling(backend):
    t = [ms("h1", dataset="soc-LiveJournal1", algorithm="sssp", backend=backend, threads=n)
         for n in (1, 2, 4, 8, 16)]
    return [t[0] / v for v in t]


def mpi(part):
    q = dict(algorithm="pagerank", partition=part)
    return [ms("h7", dataset=d, ranks=1, **q) / ms("h7", dataset=d, ranks=4, **q) for d, _ in GRAPHS]


def speedup_table():
    out = ""
    for d, name in GRAPHS:
        out += f"<tr><td>{name}</td>"
        for a in ("bfs", "sssp", "pagerank", "cc"):
            q = dict(dataset=d, algorithm=a)
            value = ms("h2", backend="baseline", **q) / ms("h2", backend="omp", threads=8, **q)
            out += f"<td class=n>{value:.2f}x</td>"
        out += "</tr>"
    return out


def cells(values):
    return "".join(f"<td class=n>{v:.2f}</td>" for v in values) + "</tr>"


def lock_table():
    out = ""
    for d, name in GRAPHS:
        out += f"<tr><td>{name}</td>" + cells(
            ms("h1", dataset=d, algorithm=a, backend="mutex", threads=t)
            / ms("h1", dataset=d, algorithm=a, backend="omp", threads=t)
            for a in ("bfs", "sssp") for t in (1, 8, 16))
    return out


def optimisation_table():
    out = ""
    for d, name in GRAPHS:
        bfs = dict(dataset=d, algorithm="bfs")
        values = [ms("h4", direction="push", **bfs) / ms("h4", direction="auto", **bfs)]
        for a in ("sssp", "cc"):
            q = dict(dataset=d, algorithm=a)
            values.append(ms("h5", backend="omp", **q) / ms("h5", backend="async", **q))
        values.append(ms("h6", dataset=d, backend="omp") / ms("h6", dataset=d, backend="simd"))
        out += f"<tr><td>{name}</td>" + cells(values)
    return out


def metis_gain(suite):
    q = dict(algorithm="pagerank", ranks=3)
    return [ms(suite, dataset=d, partition="block", **q) / ms(suite, dataset=d, partition="metis", **q)
            for d, _ in GRAPHS[:3]]


def weak_table():
    out = ""
    for ranks, scale in ((1, 18), (2, 19), (4, 20), (8, 21)):
        out += f"<tr><td class=n>{ranks}</td><td class=n>{2 ** scale:,}</td>" + "".join(
            f"<td class=n>{ms('weak', dataset=f'kron{scale}', algorithm=a, ranks=ranks, partition=p):.0f}</td>"
            for a in ("pagerank", "bfs") for p in ("block", "metis")) + "</tr>"
    return out


def full_cluster_table():
    out = ""
    with open(DOCS / "results" / "cluster" / "cluster.csv", newline="") as f:
        share = {(r["dataset"], r["algorithm"]): float(r["comm_share"]) for r in csv.DictReader(f)
                 if r["ranks"] == "3" and r["partition"] == "metis"}
    for d, name in GRAPHS[:3]:
        for k, (a, label) in enumerate((("bfs", "BFS"), ("sssp", "SSSP"), ("cc", "CC"), ("pagerank", "PR"))):
            q = dict(dataset=d, algorithm=a, ranks=3)
            times = [cluster_ms(d, a, 1), cluster_ms(d, a, 2), ms("cluster", partition="block", **q),
                     cluster_ms(d, a, 3), ms("onenode", partition="metis", **q)]
            out += "<tr>" + (f"<td rowspan=4>{name}</td>" if k == 0 else "") + f"<td>{label}</td>"
            out += "".join(f"<td class=n>{t:,.0f}</td>" for t in times) + f"<td class=n>{share[d, a]:.0%}</td></tr>"
    return out


def waves():
    spot = {"A": (12, 38), "B": (40, 16), "C": (40, 60), "D": (72, 16), "E": (72, 60), "F": (97, 38)}
    o = ['<svg viewBox="0 0 346 98" width="340" height="98">']
    for k, (title, active, done) in enumerate((("Start", "A", ""), ("After 1 superstep", "BC", "A"),
                                               ("After 2 supersteps", "DE", "ABC"))):
        x0 = 3 + 115 * k
        for a, c in ("AB", "AC", "BC", "BD", "CE", "DF", "EF"):
            o.append(f'<path d="M{x0 + spot[a][0]} {spot[a][1]}L{x0 + spot[c][0]} {spot[c][1]}" stroke="#999"/>')
        for v, (x, y) in spot.items():
            fill = BLUE if v in active else "#cfe2f8" if v in done else "white"
            ink = "white" if v in active else "black"
            o.append(f'<circle cx="{x0 + x}" cy="{y}" r="10" fill="{fill}" stroke="#777"/>'
                     f'<text x="{x0 + x}" y="{y + 3.5}" font-size="10.5" text-anchor="middle" fill="{ink}">{v}</text>')
        o.append(f'<text x="{x0 + 54}" y="92" font-size="10.5" text-anchor="middle">{title}</text>')
    return "".join(o) + "</svg>"


def architecture():
    """The algorithm on top, joined to one box per backend."""
    o = ['<svg viewBox="0 0 340 92" width="340" height="92">']
    for k in range(5):
        o.append(f'<path d="M170 30V45H{34 + 68 * k}V58" fill="none" stroke="#888"/>')
    o.append(f'<rect x="75" y="4" width="190" height="27" rx="4" fill="{BLUE}"/>'
             '<text x="170" y="22" font-size="12" text-anchor="middle" fill="white">Algorithm, written once</text>')
    for k, (name, note) in enumerate((("Serial", "1 core"), ("OpenMP", "many cores"), ("Async", "no barriers"),
                                      ("SIMD", "vectors"), ("MPI", "computers"))):
        o.append(f'<rect x="{3 + 68 * k}" y="57" width="62" height="32" rx="4" fill="#eaf2fc" stroke="{BLUE}"/>'
                 f'<text x="{34 + 68 * k}" y="70" font-size="11" font-weight="bold" text-anchor="middle">{name}</text>'
                 f'<text x="{34 + 68 * k}" y="83" font-size="10" text-anchor="middle">{note}</text>')
    return "".join(o) + "</svg>"


BLUE, ORANGE, GREEN, PURPLE = "#2a78d6", "#eb6834", "#1baf7a", "#4a3aa7"
def cluster_ms(dataset, algorithm, computers):
    return ms("cluster", dataset=dataset, algorithm=algorithm, ranks=computers,
              partition="metis" if computers > 1 else "block")


def cluster_table():
    out = ""
    for a, label, d in (("pagerank", "PageRank", "web-Google"), ("pagerank", "PageRank", "soc-LiveJournal1"),
                        ("bfs", "BFS", "roadNet-CA"), ("bfs", "BFS", "soc-LiveJournal1")):
        times = [cluster_ms(d, a, n) for n in (1, 2, 3)]
        times.append(ms("onenode", dataset=d, algorithm=a, ranks=3, partition="metis"))
        out += f"<tr><td>{label}</td><td>{dict(GRAPHS)[d]}</td>"
        out += "".join(f"<td class=n>{t:,.0f}</td>" for t in times) + "</tr>"
    return out


NAMES = [n for _, n in GRAPHS]
FREE, LOCK = scaling("omp"), scaling("mutex")
PARTS = {
    "r_lock": line_chart([("Lock free", BLUE, "", "o", FREE), ("One lock", ORANGE, "6 4", "s", LOCK)],
                         600, 225, 13, "black", "#e2e2e2"),
    "r_mpi": bar_chart(NAMES, [("Block", BLUE, mpi("block")), ("Random", ORANGE, mpi("hash")),
                               ("Equal edges", GREEN, mpi("degree")), ("METIS", PURPLE, mpi("metis"))],
                       640, 215, 12, "black", "#e2e2e2"),
    "r_speed": speedup_table(),
    "r_cluster": cluster_table(),
    "p_arch": architecture(),
    "p_wave": waves(),
    "p_weak": weak_table(),
    "p_cluster": full_cluster_table(),
    "p_lock": line_chart([("Lock free", BLUE, "", "o", FREE), ("One lock", ORANGE, "6 4", "s", LOCK)],
                         340, 145, 11, "black", "#e2e2e2"),
    "p_mpi": bar_chart(NAMES, [("Block", BLUE, mpi("block")), ("Random", ORANGE, mpi("hash")),
                               ("Equal edges", GREEN, mpi("degree")), ("METIS", PURPLE, mpi("metis"))],
                       340, 128, 10.5, "black", "#e2e2e2", digits=1),
    "p_metis": bar_chart(NAMES[:3], [("On the desktop", BLUE, metis_gain("onenode")),
                                     ("Over the network", ORANGE, metis_gain("cluster"))],
                         340, 112, 10.5, "black", "#e2e2e2", top_value=12, step=3, digits=1),
    "p_h1": lock_table(),
    "p_opt": optimisation_table(),
}


def build(name):
    page = (HERE / f"{name}.html").read_text(encoding="utf-8")
    page = re.sub(r"\{\{(\w+)\}\}", lambda m: PARTS[m[1]], page)
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        src = pathlib.Path(tmp) / "page.html"
        src.write_text(page, encoding="utf-8")
        subprocess.run([CHROME, "--headless", "--disable-gpu", "--no-pdf-header-footer",
                        f"--user-data-dir={tmp}/profile", f"--print-to-pdf={OUT / (name + '.pdf')}",
                        src.as_uri()], check=True, capture_output=True)
    print("wrote", OUT / f"{name}.pdf")


if __name__ == "__main__":
    build("final_report")
    build("research_paper")
