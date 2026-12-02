"""Writes tz_expected.inc: UTC offsets of the world clock zones from Python's
zoneinfo (IANA tzdata), every 6 h for 2026-2031 plus both sides of every
transition. Used by test_time.c."""
import datetime as dt
import sys
import zoneinfo

ZONES = ["Europe/Istanbul", "Europe/London", "America/New_York", "Asia/Tokyo", "Asia/Dubai"]
start = int(dt.datetime(2026, 1, 1, tzinfo=dt.timezone.utc).timestamp())
end = int(dt.datetime(2032, 1, 1, tzinfo=dt.timezone.utc).timestamp())
out = []
for zi, name in enumerate(ZONES):
    tz = zoneinfo.ZoneInfo(name)
    prev = None
    for t in range(start, end, 1800):
        off = int(dt.datetime.fromtimestamp(t, tz).utcoffset().total_seconds() // 60)
        if prev is not None and off != prev:
            out.append(f"{{{zi}, {t - 1}LL, {prev}}},")
            out.append(f"{{{zi}, {t}LL, {off}}},")
        elif (t - start) % (6 * 3600) == 0:
            out.append(f"{{{zi}, {t}LL, {off}}},")
        prev = off
open(sys.argv[1] if len(sys.argv) > 1 else "tz_expected.inc", "w").write("\n".join(out) + "\n")
