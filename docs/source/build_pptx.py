"""Builds report-and-slides/final_slides.pptx and exports it to final_slides.pdf.

Positions are in pixels on a 1280 x 720 slide. Needs python-pptx, and Microsoft
PowerPoint on Windows for the PDF.
"""
import subprocess

from pptx import Presentation
from pptx.chart.data import CategoryChartData
from pptx.dml.color import RGBColor
from pptx.enum.chart import XL_LABEL_POSITION, XL_CHART_TYPE, XL_LEGEND_POSITION, XL_MARKER_STYLE
from pptx.enum.dml import MSO_LINE
from pptx.enum.shapes import MSO_CONNECTOR, MSO_SHAPE
from pptx.enum.text import MSO_ANCHOR, PP_ALIGN
from pptx.util import Emu, Pt

from build import cluster_ms, FREE, LOCK, NAMES, OUT, mpi

INK, SOFT, MUTE, LINE = "1f2a26", "4c483f", "776f60", "b9b09d"
G, R, A, P, T = "1f7a5a", "b9402e", "a8690f", "5b45a8", "1b7f96"
BRIGHT, SAND = "0e8a5f", "cfc7b5"

prs = Presentation()
prs.slide_width, prs.slide_height = Emu(1280 * 9525), Emu(720 * 9525)
slide = None


def px(v):
    return Emu(round(v * 9525))


def rgb(h):
    return RGBColor.from_string(h.upper())


def shape(kind, x, y, w, h, fill=None, line=None):
    s = slide.shapes.add_shape(kind, px(x), px(y), px(w), px(h))
    s.shadow.inherit = False
    if fill:
        s.fill.solid()
        s.fill.fore_color.rgb = rgb(fill)
    else:
        s.fill.background()
    if line:
        s.line.color.rgb = rgb(line)
        s.line.width = Pt(1.5)
    else:
        s.line.fill.background()
    return s


def write(s, lines, align=PP_ALIGN.LEFT, anchor=MSO_ANCHOR.TOP):
    """lines: one list of (text, size in pixels, colour, bold) runs per paragraph."""
    f = s.text_frame
    f.word_wrap = True
    f.vertical_anchor = anchor
    f.margin_left = f.margin_right = f.margin_top = f.margin_bottom = 0
    for i, runs in enumerate(lines):
        p = f.paragraphs[0] if i == 0 else f.add_paragraph()
        p.alignment = align
        for t, size, colour, bold in runs:
            r = p.add_run()
            r.text = t
            r.font.name, r.font.size, r.font.bold = "Times New Roman", Pt(size * .75), bold
            r.font.color.rgb = rgb(colour)
    return s


def label(x, y, w, h, *lines, **kw):
    return write(slide.shapes.add_textbox(px(x), px(y), px(w), px(h)), lines, **kw)


def link(x1, y1, x2, y2, colour=LINE, width=2.25):
    c = slide.shapes.add_connector(MSO_CONNECTOR.STRAIGHT, px(x1), px(y1), px(x2), px(y2))
    style = c._element.find("{http://schemas.openxmlformats.org/presentationml/2006/main}style")
    if style is not None:  # the default style adds a shadow
        c._element.remove(style)
    c.line.color.rgb = rgb(colour)
    c.line.width = Pt(width)


def card(x, y, w, h, colour):
    back = shape(MSO_SHAPE.ROUNDED_RECTANGLE, x, y, w, h, colour)
    front = shape(MSO_SHAPE.ROUNDED_RECTANGLE, x, y + 5, w, h - 5, "ffffff")
    back.adjustments[0] = front.adjustments[0] = 11 / min(w, h)


def dot(x, y, r, fill, line=None):
    return shape(MSO_SHAPE.OVAL, x - r, y - r, 2 * r, 2 * r, fill, line)


def columns(n, gap):
    w = (1136 - gap * (n - 1)) / n
    return [(72 + i * (w + gap), w) for i in range(n)]


def new(number, tag, title):
    global slide
    slide = prs.slides.add_slide(prs.slide_layouts[5])
    slide.background.fill.solid()
    slide.background.fill.fore_color.rgb = rgb("f6f1e7")
    head = slide.shapes.title
    head.left, head.top, head.width, head.height = px(72), px(74), px(1136), px(60)
    write(head, [[(title, 46, INK, True)]], anchor=MSO_ANCHOR.MIDDLE)
    if tag:
        label(72, 48, 700, 26, [(tag, 18, MUTE, False)])
    if number > 1:
        label(1008, 32, 200, 22, [("Group Sentinel", 15, MUTE, False)], align=PP_ALIGN.RIGHT)
    label(1108, 676, 100, 22, [(f"{number} / 7", 15, MUTE, False)], align=PP_ALIGN.RIGHT)


def section(y, s):
    label(72, y, 900, 26, [(s, 19, MUTE, True)])


def footer(start, rest, colour):
    link(72, 644, 1150, 644, "e0d8c7", 1)
    label(72, 654, 1030, 32, [(start + " ", 22, colour, True), (rest, 22, INK, False)])


def style_chart(c, size):
    c.font.name, c.font.size = "Times New Roman", Pt(size)
    c.font.color.rgb = rgb(INK)
    c.has_title = False
    v = c.value_axis
    v.minimum_scale = 0
    v.major_gridlines.format.line.color.rgb = rgb("e6dfd0")
    v.format.line.fill.background()
    v.tick_labels.number_format, v.tick_labels.number_format_is_linked = '0"x"', False
    c.category_axis.format.line.color.rgb = rgb(LINE)


# 1. Title
new(1, "PARALLEL AND DISTRIBUTED COMPUTING  |  FINAL PROJECT", "")
t = slide.shapes.title
t.top, t.width, t.height = px(188), px(720), px(176)
t.text_frame.clear()
write(t, [[("One Algorithm,", 76, INK, True)], [("Every Backend", 76, INK, True)]], anchor=MSO_ANCHOR.MIDDLE)
label(72, 378, 690, 72, [("Write a graph program once, then run it on one core, many cores, or many computers", 28, SOFT, False)])
link(72, 474, 242, 474, G, 3)
label(72, 496, 800, 32, [("Syed Ahmar Ali  |  Abdul Mahid  |  Ahmed Ijaz", 24, INK, True)])
label(72, 534, 800, 28, [("Group Sentinel, Section D, Paper 10", 20, MUTE, False)])
paper = label(72, 570, 800, 26, [("Our research paper: ", 18, MUTE, False), ("zenodo.org/records/24908126", 18, G, False)])
paper.text_frame.paragraphs[0].runs[1].hyperlink.address = "https://zenodo.org/records/24908126"
at = [(165, 165), (60, 70), (270, 60), (295, 200), (190, 290), (50, 230)]
at = [(865 + a, 190 + b) for a, b in at]
for i, j in ((0, 1), (0, 2), (0, 3), (0, 4), (0, 5), (1, 5), (2, 3), (4, 5)):
    link(*at[i], *at[j], "c9c0ad", 3)
for k, colour in enumerate((G, P, R, A, T, SAND)):
    dot(*at[k], 25 if k else 38, colour)

# 2. Research paper
new(2, "", "Research Paper")
label(72, 140, 1136, 34, [("A good idea, but only partly built", 24, SOFT, False)])
card(72, 194, 1136, 112, G)
label(98, 216, 1084, 80, [("Essentials of Parallel Graph Analytics", 30, G, True)],
      [("Osama, Porumbescu and Owens, University of California, Davis, 2022", 23, SOFT, False)])
card(72, 328, 1136, 104, T)
label(98, 350, 1084, 70, [("The paper's idea", 27, T, True)],
      [("Write the algorithm ", 24, SOFT, False), ("once", 24, SOFT, True),
       (", then run it on any kind of parallel hardware.", 24, SOFT, False)])
section(464, "WHAT THE PAPER LEFT OPEN")
for (x, w), (a, b, colour) in zip(columns(4, 16), (
        ("1 algorithm", "We built 4", R), ("1 computer only", "We added MPI", A),
        ("1 shared lock", "We removed it", P), ("0 measurements", "We tested 704 settings", T))):
    card(x, 500, w, 122, colour)
    label(x + 22, 526, w - 34, 76, [(a, 26, colour, True)], [(b, 24, SOFT, False)])

# 3. Problem
new(3, "", "Problem")
label(72, 140, 1136, 34, [("Graphs are huge, and hard to process in parallel", 24, SOFT, False)])
card(72, 194, 1136, 182, G)
label(98, 222, 660, 130, [("What is a graph?", 30, G, True)],
      [("Points joined by links, such as road maps, web pages and social networks. "
        "With millions of links, one core is slow.", 25, SOFT, False)])
net = [(850, 285), (930, 235), (945, 335), (1035, 285), (1120, 235), (1130, 335)]
for a, b in ((0, 1), (0, 2), (1, 3), (2, 3), (3, 4), (3, 5), (4, 5)):
    link(*net[a], *net[b])
for k, colour in enumerate((P, R, A, G, T, SAND)):
    dot(*net[k], 24 if k == 3 else 17, colour)
section(410, "WHY IT IS HARD")
for (x, w), (a, b, colour) in zip(columns(3, 22), (
        ("Slow memory", "Neighbours are scattered, so the processor waits for data.", R),
        ("Uneven work", "A few points have thousands of links. Most have only a few.", A),
        ("Clashes", "Two threads may update the same point at once.", P))):
    card(x, 448, w, 166, colour)
    label(x + 26, 472, w - 46, 38, [(a, 30, colour, True)])
    label(x + 26, 518, w - 46, 80, [(b, 25, SOFT, False)])

# 4. Algorithm
new(4, "", "Algorithm")
label(72, 140, 1136, 34, [("Explore the graph in waves. ", 24, SOFT, False),
                          ("Points in the same wave are processed together.", 24, G, True)])
spot = {"A": (40, 85), "B": (125, 35), "C": (125, 135), "D": (220, 35), "E": (220, 135), "F": (300, 85)}
for (x, w), (title, active, done) in zip(columns(3, 22), (
        ("Start: A", "A", ""), ("Wave 1: B and C", "BC", "A"), ("Wave 2: D and E", "DE", "ABC"))):
    card(x, 190, w, 242, G)
    label(x, 206, w, 32, [(title, 23, INK, True)], align=PP_ALIGN.CENTER)
    ox, oy = x + (w - 340) / 2, 244
    for a, b in ("AB", "AC", "BD", "CE", "BC", "DF", "EF"):
        link(ox + spot[a][0], oy + spot[a][1], ox + spot[b][0], oy + spot[b][1])
    for k, (a, b) in spot.items():
        d = dot(ox + a, oy + b, 22, G if k in active else "cfe5d9" if k in done else "ffffff", LINE)
        write(d, [[(k, 20, "ffffff" if k in active else INK, True)]], PP_ALIGN.CENTER, MSO_ANCHOR.MIDDLE)
section(454, "FOUR ALGORITHMS, EACH WRITTEN ONCE")
for (x, w), (a, b, colour) in zip(columns(4, 16), (
        ("BFS", "Fewest steps", G), ("Shortest paths", "Cheapest route", A),
        ("Components", "Connected groups", T), ("PageRank", "Most important points", P))):
    card(x, 488, w, 94, colour)
    label(x + 18, 506, w - 26, 64, [(a, 23, colour, True)], [(b, 22, SOFT, False)])
label(72, 612, 1000, 32, [("The first three use waves. PageRank updates every point in every round.", 22, SOFT, False)])

# 5. Implementation
new(5, "", "Implementation")
label(72, 140, 1136, 34, [("Same algorithm, five ways to run it", 24, SOFT, False)])
five = columns(5, 16)
mid = [x + w / 2 for x, w in five]
link(640, 238, 640, 286)
link(mid[0], 262, mid[4], 262)
for m in mid:
    link(m, 262, m, 286)
top = shape(MSO_SHAPE.ROUNDED_RECTANGLE, 430, 184, 420, 56, G)
write(top, [[("Algorithm, written once", 28, "ffffff", True)]], PP_ALIGN.CENTER, MSO_ANCHOR.MIDDLE)
for (x, w), (a, b, colour) in zip(five, (
        ("Serial", "One core", G), ("OpenMP", "Many cores, in steps", T), ("Async", "Many cores, no waiting", P),
        ("SIMD", "Many numbers at once", A), ("MPI", "Many processes", R))):
    card(x, 286, w, 136, colour)
    label(x + 10, 304, w - 20, 108, [(a, 30, INK, True)], [(b, 25, SOFT, False)], align=PP_ALIGN.CENTER)
section(450, "OUR MAIN IMPROVEMENTS")
for (x, w), (a, b, colour) in zip(columns(3, 22), (
        ("No lock", "Each thread keeps its own list, so threads never queue.", G),
        ("Smart direction", "The search changes direction when that saves work.", T),
        ("Always checked", "89 tests pass. Every answer is compared with serial code.", P))):
    card(x, 484, w, 150, colour)
    label(x + 26, 504, w - 46, 38, [(a, 30, colour, True)])
    label(x + 26, 548, w - 46, 72, [(b, 25, SOFT, False)])

# 6. Results
new(6, "", "Results")
three = columns(3, 18)
for (x, w), (a, b, colour) in zip(three, (
        ("13.5x", "faster BFS than serial, 8 cores", T), ("4.2x", "faster PageRank than serial, 8 cores", P),
        ("0 wrong", "answers in 704 tested settings", G))):
    card(x, 144, w, 112, colour)
    label(x + 22, 158, w - 30, 52, [(a, 42, colour, True)])
    label(x + 22, 212, w - 30, 34, [(b, 20, SOFT, False)])


def result_card(i, colour, title, sub):
    x, w = three[i]
    card(x, 274, w, 354, colour)
    label(x + 20, 290, w - 30, 32, [(title, 24, colour, True)])
    label(x + 20, 320, w - 30, 28, [(sub, 18, SOFT, False)])
    return x, w


def legend_on_top(c):
    c.has_legend = True
    c.legend.position, c.legend.include_in_layout = XL_LEGEND_POSITION.TOP, False


x, w = result_card(0, G, "No lock scales better", "Speedup of shortest paths")
data = CategoryChartData()
data.categories = ["1", "2", "4", "8", "16"]
data.add_series("Our design", [round(v, 2) for v in FREE])
data.add_series("Paper's lock", [round(v, 2) for v in LOCK])
c = slide.shapes.add_chart(XL_CHART_TYPE.LINE_MARKERS, px(x + 8), px(346), px(w - 16), px(274), data).chart
style_chart(c, 12)
c.value_axis.maximum_scale, c.value_axis.major_unit = 10, 2
c.category_axis.has_title = True
name = c.category_axis.axis_title.text_frame
name.text = "Number of threads"
font = name.paragraphs[0].runs[0].font
font.name, font.size, font.bold = "Times New Roman", Pt(12), False
legend_on_top(c)
for s, colour in zip(c.plots[0].series, (BRIGHT, "8d8573")):
    s.smooth = False
    s.format.line.color.rgb, s.format.line.width = rgb(colour), Pt(2.5)
    s.marker.style, s.marker.size = XL_MARKER_STYLE.CIRCLE, 7
    s.marker.format.fill.solid()
    s.marker.format.fill.fore_color.rgb = rgb(colour)
    s.marker.format.line.color.rgb = rgb("ffffff")
    last = s.points[4].data_label
    last.position = XL_LABEL_POSITION.ABOVE
    last.has_text_frame = True
    last.text_frame.text = f"{list(s.values)[-1]:.1f}x"
    font = last.text_frame.paragraphs[0].runs[0].font
    font.name, font.size, font.bold = "Times New Roman", Pt(13), True
c.plots[0].series[1].format.line.dash_style = MSO_LINE.DASH

x, w = result_card(1, T, "MPI on one computer", "PageRank speedup, 4 processes against 1")
data = CategoryChartData(number_format="0.0")
data.categories = NAMES
data.add_series("Simple split", [round(v, 2) for v in mpi("block")])
data.add_series("Smart split (METIS)", [round(v, 2) for v in mpi("metis")])
c = slide.shapes.add_chart(XL_CHART_TYPE.COLUMN_CLUSTERED, px(x + 8), px(346), px(w - 16), px(274), data).chart
style_chart(c, 12)
c.value_axis.maximum_scale, c.value_axis.major_unit = 3, 1
c.category_axis.tick_labels.font.size = Pt(10)
c.category_axis.tick_labels.font.name = "Times New Roman"
c.category_axis._element.find("{http://schemas.openxmlformats.org/drawingml/2006/chart}txPr")[0].set("rot", "0")
legend_on_top(c)
plot = c.plots[0]
plot.gap_width, plot.overlap = 45, 0
plot.has_data_labels = True
plot.data_labels.position = XL_LABEL_POSITION.OUTSIDE_END
plot.data_labels.font.size = Pt(11)
for s, colour in zip(plot.series, (SAND, BRIGHT)):
    s.format.fill.solid()
    s.format.fill.fore_color.rgb = rgb(colour)

x, w = result_card(2, A, "MPI on three computers", "Slower: 96% of the time is messages")
cx = x + w / 2
for dx in (-112, 0, 112):
    link(cx, 376, cx + dx, 420)
write(shape(MSO_SHAPE.ROUNDED_RECTANGLE, cx - 50, 360, 100, 32, G), [[("Router", 17, "ffffff", False)]],
      PP_ALIGN.CENTER, MSO_ANCHOR.MIDDLE)
for dx, a, b in ((-112, "Desktop", "6 cores"), (0, "Acer", "4 cores"), (112, "Dell", "4 cores")):
    write(shape(MSO_SHAPE.ROUNDED_RECTANGLE, cx + dx - 49, 414, 98, 50, "f6f1e7", A),
          [[(a, 16, INK, True)], [(b, 16, INK, False)]], PP_ALIGN.CENTER, MSO_ANCHOR.MIDDLE)
times = [cluster_ms("soc-LiveJournal1", "pagerank", n) for n in (1, 2, 3)]
rows = [("Computers", "Time", "Speedup")]
rows += [(str(n), f"{t / 1000:.1f} s", "1.0x" if n == 1 else f"{times[0] / t:.2f}x") for n, t in enumerate(times, 1)]
table = slide.shapes.add_table(4, 3, px(x + 18), px(478), px(w - 36), px(136)).table
table.horz_banding = table.first_row = False
for i, row in enumerate(rows):
    table.rows[i].height = px(34)
    for j, value in enumerate(row):
        cell = table.cell(i, j)
        cell.margin_top = cell.margin_bottom = 0
        cell.fill.solid()
        cell.fill.fore_color.rgb = rgb("ffffff")
        cell.vertical_anchor = MSO_ANCHOR.MIDDLE
        r = cell.text_frame.paragraphs[0].add_run()
        r.text = value
        r.font.name, r.font.size, r.font.bold = "Times New Roman", Pt(14), i == 0
        r.font.color.rgb = rgb(INK)
label(72, 642, 1000, 48, [("One computer tests: Intel Core i7 14700, 8 cores. "
                           "Left chart, top speedups and right table (PageRank): LiveJournal, 68 million links.", 17, MUTE, False)])

# 7. Limitations
new(7, "", "Limitations")
label(72, 140, 1136, 34, [("What our project does not do well yet, and what we learned", 24, SOFT, False)])
for (x, w), (a, b, colour) in zip(columns(4, 16), (
        ("Road maps", "Finding connected groups is slower than serial.", R),
        ("Messages", "Sending them limits the MPI speedup.", A),
        ("Memory", "Each MPI process stores a value for every point.", P),
        ("Speed", "Expert code (GAP) is still faster than ours.", T))):
    card(x, 190, w, 186, colour)
    label(x + 22, 212, w - 34, 38, [(a, 28, colour, True)])
    label(x + 22, 256, w - 34, 106, [(b, 24, SOFT, False)])
section(404, "OUR 7 PREDICTIONS")
for (x, w), (n, a, b, colour) in zip(columns(3, 22), (
        ("1", "Confirmed", "Removing the lock lets the program scale", G),
        ("3", "Partly true", "Multicore speedup, smart direction, MPI speedup", A),
        ("3", "Wrong", "Equal edge split, async on road maps, SIMD speedup", R))):
    card(x, 438, w, 176, colour)
    label(x + 26, 456, w - 46, 58, [(n + "  ", 46, colour, True), (a, 28, colour, True)])
    label(x + 26, 526, w - 46, 70, [(b, 23, SOFT, False)])
footer("Conclusion:", "the paper's idea works. Four algorithms, each written once, ran correctly in all five ways.", G)

prs.core_properties.title = "One Algorithm, Every Backend"
prs.core_properties.author = "Group Sentinel"
pptx, pdf = OUT / "final_slides.pptx", OUT / "final_slides.pdf"
prs.save(pptx)
subprocess.run(["powershell", "-NoProfile", "-Command", f"""
$ErrorActionPreference = 'Stop'
$app = New-Object -ComObject PowerPoint.Application
$deck = $app.Presentations.Open('{pptx}', -1, 0, 0)
$deck.SaveAs('{pdf}', 32)
$deck.Close()
if ($app.Presentations.Count -eq 0) {{ $app.Quit() }}
"""], check=True)
print("wrote", pptx, "and", pdf)
