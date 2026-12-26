"""Decode a frozen SmartHome trace and export CSV plus a scheduler SVG."""
import argparse
import csv
from pathlib import Path
import struct

TASKS = ("Gas", "Control", "UART", "DHT11", "Light", "LCD", "Idle", "Other")
KINDS = ("switch", "poll_begin", "poll_end")
COLORS = ("#bc3c29", "#295fa5", "#247c68", "#8550a3", "#94641c",
          "#397f9c", "#8794a5", "#555555")


def decode(data):
    if len(data) != 2064:
        raise ValueError("Expected 2064 bytes from RAM")
    state, magic, hz, count = struct.unpack_from("<4I", data)
    if (state, magic, count) != (2, 0x31544853, 256) or not hz:
        raise ValueError("Capture is incomplete or address/firmware is incorrect")
    rows = []
    total = 0
    last = struct.unpack_from("<I", data, 16)[0]
    for cycles, event in struct.iter_unpack("<II", data[16:]):
        total += (cycles - last) & 0xFFFFFFFF
        last = cycles
        kind, task = divmod(event, 256)
        if kind > 2 or task > 7 or (kind and task > 5):
            raise ValueError("Invalid event")
        rows.append((total * 1e6 / hz, kind, task))
    return rows


def export(rows, output):
    with output.with_suffix(".csv").open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerow(("time_us", "event", "task"))
        writer.writerows((f"{t:.3f}", KINDS[k], TASKS[i]) for t, k, i in rows)
    switches = [(t, i) for t, k, i in rows if k == 0]
    width, left, span = 1100, 92, 980
    end = max(rows[-1][0], 1)
    def x(t):
        return left + span * t / end
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="375">',
           '<rect width="100%" height="100%" fill="white"/>',
           '<g font-family="sans-serif" font-size="13" fill="#182d43">',
           '<text x="20" y="25" font-size="18">SmartHome FreeRTOS scheduler trace</text>',
           '<text x="20" y="48">Bars show selected tasks. Triangles show poll boundaries. ISR time is included.</text>']
    for j in range(11):
        t = end * j / 10
        pos = x(t)
        svg.append(f'<path d="M{pos:.2f} 65V318" stroke="#dce2e9"/>')
        svg.append(f'<text x="{pos:.2f}" y="338" text-anchor="middle">{t/1000:.2f}</text>')
    for i, task in enumerate(TASKS):
        svg.append(f'<text x="18" y="{85 + i*30}">{task}</text>')
    for (start, task), (stop, _) in zip(switches, switches[1:]):
        svg.append(f'<rect x="{x(start):.2f}" y="{71+task*30}" width="{x(stop)-x(start):.2f}" height="18" fill="{COLORS[task]}"/>')
    for t, kind, task in rows:
        if kind:
            pos, y = x(t), 79 + task * 30
            direction = 1 if kind == 1 else -1
            svg.append(f'<path d="M{pos:.2f} {y+4}l{direction*4} -4l{-direction*4} -4z" fill="#111"/>')
    svg.append('<text x="580" y="360" text-anchor="middle">Time (ms)</text></g></svg>')
    output.with_suffix(".svg").write_text("\n".join(svg), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump", type=Path)
    parser.add_argument("--output", type=Path, default=Path("trace"))
    args = parser.parse_args()
    try:
        export(decode(args.dump.read_bytes()), args.output)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
