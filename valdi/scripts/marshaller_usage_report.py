#!/usr/bin/env python3
"""Summarize Valdi Android marshaller delegate usage from logcat.

Reads the "ValdiMarshallerUsage" events logged by JavaClassDelegateUsageStats (builds with
VALDI_MARSHALLER_USAGE_STATS=1) and reports, per process and per delegate kind, how many delegates
were created during schema resolution and how many were ever used through a platform entry point.

  adb logcat -d -v threadtime -s ValdiMarshallerUsage > usage.txt
  marshaller_usage_report.py usage.txt [--until-ms T] [--list-unused]
"""

import argparse
import collections
import re
import sys

EVENT_RE = re.compile(
    r"^\S+\s+\S+\s+(?P<pid>\d+)\s+\d+\s+\w\s+ValdiMarshallerUsage\s*:\s+"
    r"(?P<event>create|use) t=(?P<t>\d+) kind=(?P<kind>\S+)"
    r"(?: use=(?P<use>\d+) entry=(?P<entry>\S+))? class=(?P<cls>\S+)"
)

USE_MARSHALL = 1
USE_UNMARSHALL = 2
USE_PROXY = 4

KINDS = ["class", "interface", "string_enum", "int_enum", "function_class", "untyped"]


def parse(lines, until_ms):
    processes = collections.OrderedDict()
    for line in lines:
        m = EVENT_RE.match(line)
        if not m:
            continue
        t = int(m.group("t"))
        if until_ms is not None and t > until_ms:
            continue
        proc = processes.setdefault(m.group("pid"), {"created": {}, "uses": collections.defaultdict(int)})
        cls = m.group("cls")
        if m.group("event") == "create":
            proc["created"][cls] = m.group("kind")
        else:
            proc["uses"][cls] |= int(m.group("use"))
    return processes


def report(pid, proc, list_unused):
    created = proc["created"]
    uses = proc["uses"]
    rows = []
    totals = collections.Counter()
    for kind in KINDS:
        names = [c for c, k in created.items() if k == kind]
        if not names:
            continue
        used = [c for c in names if uses.get(c, 0) & (USE_MARSHALL | USE_UNMARSHALL)]
        marshall_only = [c for c in used if uses[c] & (USE_MARSHALL | USE_UNMARSHALL) == USE_MARSHALL]
        unmarshall = [c for c in used if uses[c] & USE_UNMARSHALL]
        row = {
            "kind": kind,
            "created": len(names),
            "used": len(used),
            "unused": len(names) - len(used),
            "marshall_only": len(marshall_only),
            "unmarshall": len(unmarshall),
        }
        if kind == "interface":
            row["proxy_used"] = len([c for c in names if uses.get(c, 0) & USE_PROXY])
        rows.append(row)
        for key in ("created", "used", "unused", "marshall_only", "unmarshall"):
            totals[key] += row[key]

    print(f"pid {pid}")
    header = f"  {'kind':<16}{'created':>9}{'used':>7}{'unused':>8}{'unused%':>9}{'K->JS only':>12}{'JS->K':>7}{'proxy':>7}"
    print(header)
    for row in rows + [dict(totals, kind="TOTAL")]:
        pct = 100.0 * row["unused"] / row["created"] if row["created"] else 0.0
        proxy = row.get("proxy_used", "")
        print(
            f"  {row['kind']:<16}{row['created']:>9}{row['used']:>7}{row['unused']:>8}{pct:>8.1f}%"
            f"{row['marshall_only']:>12}{row['unmarshall']:>7}{proxy!s:>7}"
        )
    if list_unused:
        for cls, kind in sorted(created.items()):
            if not uses.get(cls, 0) & (USE_MARSHALL | USE_UNMARSHALL):
                print(f"    unused {kind:<16}{cls}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("logcat", nargs="?", help="logcat dump (threadtime); stdin if omitted")
    parser.add_argument("--until-ms", type=int, help="ignore events after this steady-clock timestamp")
    parser.add_argument("--pid", help="only report this process")
    parser.add_argument("--list-unused", action="store_true", help="list delegates that were never used")
    args = parser.parse_args()

    stream = open(args.logcat, encoding="utf-8", errors="replace") if args.logcat else sys.stdin
    processes = parse(stream, args.until_ms)
    if not processes:
        print("no ValdiMarshallerUsage events found", file=sys.stderr)
        return 1
    for pid, proc in processes.items():
        if args.pid and pid != args.pid:
            continue
        report(pid, proc, args.list_unused)
    return 0


if __name__ == "__main__":
    sys.exit(main())
