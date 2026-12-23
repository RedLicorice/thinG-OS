"""The places and the forecasts of WEATHER for the golden frames: the files that the app keeps in /data/weather
(apps/weather/wx_data.inc: places.txt, and cache.bin with a wx_t for each place). The simulator has no network, so the
app shows this cache. The struct format follows wx_t with the alignment of the PC (WX_FILE_V: its version)."""
import math
import struct

VERSION = 3
NH, NM, ND = 48, 16, 10
WX = (f"@I2f2qi12fhBqh{9 * NH}f{2 * NH}Bqh{NM}fh{3 * ND}q{6 * ND}f{ND}Bh2f0q")
PLACES = [
    # name, region, latitude, longitude, offset from UTC (s), mean temperature, the codes of the next hours
    ("Milano", "Italia", 45.4642, 9.1900, 7200, 22.0, [2, 2, 3, 61, 63, 80, 2, 1, 0, 0, 0, 1]),
    ("Reykjavik", "Iceland", 64.1466, -21.9426, 0, 7.0, [71, 73, 71, 3, 3, 45, 45, 3, 2, 1, 1, 2]),
    ("Tokyo", "Japan", 35.6762, 139.6503, 32400, 27.0, [95, 65, 63, 61, 3, 3, 2, 2, 1, 0, 0, 0]),
]
WET = {61: 0.6, 63: 1.8, 65: 4.0, 71: 0.4, 73: 0.9, 80: 1.0, 95: 3.2}


def forecast(place, now):
    _, _, lat, lon, off, mean, codes = place
    h0 = now - now % 3600
    hours = [h0 + 3600 * i for i in range(NH)]
    local = [(t + off) % 86400 / 3600 for t in hours]
    code = [codes[i % len(codes)] for i in range(NH)]
    temp = [mean + 6 * math.sin((h - 9) / 24 * 2 * math.pi) for h in local]
    pop = [70.0 + i % 3 * 10 if c in WET else 5.0 for i, c in enumerate(code)]
    day0 = now - (now + off) % 86400
    days = [day0 + 86400 * d for d in range(ND)]
    dcode = [codes[(d * 3 + 1) % len(codes)] for d in range(ND)]
    f = [VERSION, lat, lon, now - 300, now, off,
         temp[0], temp[0] + 1, 56, 9, 14, 230, 27, 1012, 45, WET.get(code[0], 0), 18000, 6.4, code[0], 1,
         h0, NH, *temp, *[t + 1 for t in temp], *pop, *[WET.get(c, 0) for c in code],
         *[8.0 + i % 7 for i in range(NH)], *[230.0] * NH, *[45.0] * NH, *[3.0] * NH, *[56.0] * NH,
         *code, *[int(6 <= h < 21) for h in local],
         h0, NM, *[WET.get(code[i // 4], 0) / 4 + i % 4 * 0.1 * (code[i // 4] in WET) for i in range(NM)],
         ND, *days, *[t + 5 * 3600 + 2100 for t in days], *[t + 21 * 3600 + 900 for t in days],
         *[mean + 6 + 3 * math.sin(d) for d in range(ND)], *[mean - 6 + 2 * math.sin(d * 1.7) for d in range(ND)],
         *[80.0 if c in WET else 10.0 for c in dcode], *[WET.get(c, 0) * 4 for c in dcode],
         *[6.0] * ND, *[20.0] * ND, *dcode, 42, 8.0, 15.0]
    return struct.pack(WX, *f)


def write(folder, now):
    folder.mkdir(parents=True)
    lines = [f"{p[2]:.4f}|{p[3]:.4f}|{int(i == 0)}|{p[0]}|{p[1]}\n" for i, p in enumerate(PLACES)]
    (folder / "places.txt").write_text("".join(lines), encoding="utf-8")
    (folder / "cache.bin").write_bytes(b"".join(forecast(p, now) for p in PLACES))
