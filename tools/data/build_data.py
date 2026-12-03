#!/usr/bin/env python3
"""Builds Luftlinie's bundled geography from public-domain sources.

    python3 -I tools/data/build_data.py <download dir>

<download dir> must hold (all public domain):
  ne_10m_land.geojson, ne_10m_lakes.geojson   Natural Earth 1:10m  (github.com/nvkelso/natural-earth-vector)
  airports.csv, runways.csv                   OurAirports          (davidmegginson.github.io/ourairports-data)

Writes Resources/data/land.bin.gz, airports.tsv.gz, runways.tsv.gz.

land.bin: "LFLN" u32 version, u32 ring count, then per ring: u8 kind (0 land, 1 lake), u32 point count,
i32 first lon, i32 first lat (1e-5 deg), then zig-zag varint deltas. Rings are simplified (Douglas-Peucker,
0.0015 deg ~ 160 m) so a 1:10m coast stays light enough to redraw at 60 Hz.
"""
import csv, gzip, json, os, struct, sys

TOL = 0.0015


def dp(pts, tol):
    if len(pts) < 4:
        return pts
    keep = [False] * len(pts)
    keep[0] = keep[-1] = True
    stack = [(0, len(pts) - 1)]
    while stack:
        a, b = stack.pop()
        ax, ay = pts[a]; bx, by = pts[b]
        dx, dy = bx - ax, by - ay
        L = (dx * dx + dy * dy) ** 0.5
        best, bi = -1.0, -1
        for i in range(a + 1, b):
            px, py = pts[i]
            if L == 0:
                d = ((px - ax) ** 2 + (py - ay) ** 2) ** 0.5
            else:
                d = abs(dy * px - dx * py + bx * ay - by * ax) / L
            if d > best:
                best, bi = d, i
        if best > tol and bi > 0:
            keep[bi] = True
            stack.append((a, bi)); stack.append((bi, b))
    return [p for p, k in zip(pts, keep) if k]


def varint(v, out):
    v = (v << 1) ^ (v >> 63)  # zig-zag
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            out.append(b | 0x80)
        else:
            out.append(b)
            return


def rings(path):
    with open(path) as f:
        g = json.load(f)
    for feat in g["features"]:
        geom = feat["geometry"]
        if geom is None:
            continue
        polys = geom["coordinates"] if geom["type"] == "MultiPolygon" else [geom["coordinates"]]
        for poly in polys:
            for ring in poly:
                yield ring


def build_land(src, dst):
    out = bytearray()
    count = 0
    body = bytearray()
    for kind, name in ((0, "ne_10m_land.geojson"), (1, "ne_10m_lakes.geojson")):
        for ring in rings(os.path.join(src, name)):
            pts = dp([(p[0], p[1]) for p in ring], TOL)
            if len(pts) < 4:
                continue
            q = [(round(x * 1e5), round(y * 1e5)) for x, y in pts]
            body.append(kind)
            body += struct.pack("<Iii", len(q), q[0][0], q[0][1])
            for i in range(1, len(q)):
                varint(q[i][0] - q[i - 1][0], body)
                varint(q[i][1] - q[i - 1][1], body)
            count += 1
    out += b"LFLN" + struct.pack("<II", 1, count) + body
    with gzip.open(dst, "wb", 9) as f:
        f.write(out)
    print("land rings", count, "bytes", os.path.getsize(dst))


def build_airports(src, dst_ap, dst_rw):
    keep = {}
    rows = []
    with open(os.path.join(src, "airports.csv"), newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            t = r["type"]
            if t not in ("large_airport", "medium_airport"):
                if not (t == "small_airport" and r["scheduled_service"] == "yes"):
                    continue
            icao = r["icao_code"] or r["gps_code"] or r["ident"]
            if not icao:
                continue
            clean = lambda s: s.replace("\t", " ").replace("\n", " ").strip()
            rows.append("\t".join([icao, r["iata_code"], {"large_airport": "L", "medium_airport": "M"}.get(t, "S"),
                                   clean(r["name"]), clean(r["municipality"]), r["iso_country"],
                                   "%.5f" % float(r["latitude_deg"]), "%.5f" % float(r["longitude_deg"]),
                                   r["elevation_ft"] or "0"]))
            keep[r["ident"]] = icao
    with gzip.open(dst_ap, "wt", 9, encoding="utf-8") as f:
        f.write("\n".join(rows) + "\n")
    print("airports", len(rows), "bytes", os.path.getsize(dst_ap))
    rw = []
    with open(os.path.join(src, "runways.csv"), newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            if r["airport_ident"] not in keep or r["closed"] == "1":
                continue
            if not all(r[k] for k in ("le_latitude_deg", "le_longitude_deg", "he_latitude_deg", "he_longitude_deg")):
                continue
            rw.append("\t".join([keep[r["airport_ident"]], r["le_ident"], r["he_ident"],
                                 "%.5f" % float(r["le_latitude_deg"]), "%.5f" % float(r["le_longitude_deg"]),
                                 "%.5f" % float(r["he_latitude_deg"]), "%.5f" % float(r["he_longitude_deg"]),
                                 r["length_ft"] or "0", r["width_ft"] or "0"]))
    with gzip.open(dst_rw, "wt", 9, encoding="utf-8") as f:
        f.write("\n".join(rw) + "\n")
    print("runways", len(rw), "bytes", os.path.getsize(dst_rw))


if __name__ == "__main__":
    src = sys.argv[1]
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "..", "Resources", "data")
    os.makedirs(out, exist_ok=True)
    build_land(src, os.path.join(out, "land.bin.gz"))
    build_airports(src, os.path.join(out, "airports.tsv.gz"), os.path.join(out, "runways.tsv.gz"))
