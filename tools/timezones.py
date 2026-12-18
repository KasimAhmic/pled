"""Refresh the vendored database from a tzdata wheel, or emit its firmware tables."""
import argparse
import calendar
import datetime
import io
import json
from pathlib import Path
import re
from zipfile import ZipFile
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1] / "external" / "tzdb"
DATABASE = ROOT / "zones.json"


def verify_zone(zone, history, tail):
    """Compare encoded boundaries to CPython's ZoneInfo before publishing an update."""
    def expected(stamp):
        instant = datetime.datetime.fromtimestamp(stamp, datetime.timezone.utc)
        return int(instant.astimezone(zone).utcoffset().total_seconds())

    for index, (stamp, offset) in enumerate(history):
        if expected(stamp) != offset or (index and expected(stamp - 1) != history[index - 1][1]):
            raise ValueError(f"{zone}: invalid historical offset at {stamp}")

    last = history[-1][0]
    first_year = datetime.datetime.fromtimestamp(last, datetime.timezone.utc).year
    for year in range(first_year, first_year + 401):
        january = calendar.timegm((year, 1, 1, 0, 0, 0))
        shape = (datetime.date(year, 1, 1).weekday() + 1) % 7 + 7 * calendar.isleap(year)
        begin, end = tail[2 + shape * 2:4 + shape * 2]
        samples = {max(last + 1 - january, 0), begin - 1, begin, end - 1, end}
        for elapsed in samples:
            if january + elapsed <= last or not 0 <= elapsed < (365 + calendar.isleap(year)) * 86400:
                continue
            summer = begin <= elapsed < end if begin < end else elapsed >= begin or elapsed < end
            if expected(january + elapsed) != tail[int(summer)]:
                raise ValueError(f"{zone}: invalid recurring offset in {year} at {elapsed}")


def refresh(wheel):
    # These CPython TZif and POSIX parsers are used only when updating the data.
    from zoneinfo._common import load_data
    from zoneinfo._zoneinfo import _parse_tz_str

    epoch = datetime.datetime(1970, 1, 1, tzinfo=datetime.timezone.utc)
    years = {}
    for year in range(2400, 2800):
        january = datetime.date(year, 1, 1)
        years[(january.weekday() + 1) % 7 + 7 * calendar.isleap(year)] = year

    starts, offsets, tails, histories, zones = [], [], [], {}, {}
    verified = set()
    ROOT.mkdir(exist_ok=True)
    with ZipFile(wheel) as archive:
        version = re.search(r'IANA_VERSION = "(.*?)"', archive.read("tzdata/__init__.py").decode())[1]
        for path in archive.namelist():
            if "/licenses/" in path and not path.endswith("/"):
                (ROOT / Path(path).name).write_bytes(archive.read(path))
        for name in sorted(archive.read("tzdata/zones").decode().split()):
            raw = archive.read("tzdata/zoneinfo/" + name)
            indices, epochs, seconds, _, _, footer = load_data(io.BytesIO(raw))
            zone = ZoneInfo.from_file(io.BytesIO(raw))
            initial = int(epoch.astimezone(zone).utcoffset().total_seconds())
            history = ((0, initial),) + tuple((stamp, seconds[index]) for stamp, index in zip(epochs, indices) if stamp > 0)
            if history not in histories:
                histories[history] = len(starts)
                for stamp, offset in history:
                    assert stamp < 2**32
                    starts.append(stamp)
                    offsets.append(offset)
            rule = _parse_tz_str(footer.decode())
            if hasattr(rule, "transitions"):
                standard = int(rule.std.utcoff.total_seconds())
                daylight = int(rule.dst.utcoff.total_seconds())
                tail = [standard, daylight]
                for shape in range(14):
                    year = years[shape]
                    january = calendar.timegm((year, 1, 1, 0, 0, 0))
                    begin, end = rule.transitions(year)
                    tail.extend([begin - january - standard, end - january - daylight])
            else:
                standard = int(rule.utcoff.total_seconds())
                tail = [standard, standard] + [0] * 28
            if tail not in tails:
                tails.append(tail)
            key = (histories[history], len(history), tails.index(tail))
            if key not in verified:
                verify_zone(zone, history, tail)
                verified.add(key)
            zones[name] = key
    DATABASE.write_text(json.dumps(dict(version=version, zones=zones, starts=starts, offsets=offsets, tails=tails), separators=(",", ":")) + "\n")


def emit(header):
    data = json.loads(DATABASE.read_text())
    def numbers(values):
        return ",".join(map(str, values))
    rows = [f'{{"{name}",{numbers(values)}}}' for name, values in data["zones"].items()]
    header.write_text("\n".join([
        "// Generated from external/tzdb/zones.json.",
        "constexpr Zone zones[] = {" + ",\n".join(rows) + "};",
        "constexpr std::uint32_t starts[] = {" + numbers(data["starts"]) + "};",
        "constexpr std::int32_t offsets[] = {" + numbers(data["offsets"]) + "};",
        "constexpr std::int32_t tails[][30] = {" + ",\n".join("{" + numbers(row) + "}" for row in data["tails"]) + "};",
        "static_assert(std::size(starts) < 65536 && std::size(zones) < 65536);",
    ]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    command = parser.add_mutually_exclusive_group(required=True)
    command.add_argument("--wheel", type=Path)
    command.add_argument("--header", type=Path)
    args = parser.parse_args()
    if args.wheel:
        refresh(args.wheel)
    else:
        emit(args.header)
