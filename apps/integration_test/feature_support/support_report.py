#!/usr/bin/env python3
"""Generates the Valdi feature support page from a manifest and integration suite results.

One config drives one layer. A config may `extends` another config: the extension adds
features, annotates base features, and may override a base status with a reason. The
open_source layer never extends anything and imports nothing outside this directory, so it
runs on its own. See the parity tracking plan for the design.

Usage:
  support_report.py --config config.json [--today YYYY-MM-DD] [--check]
"""

import argparse
import datetime
import json
import os
import re
import sys

SYMBOLS = {
    "supported": "✅",
    "partial": "⚠️",
    "unsupported": "❌",
    "wont-support": "⛔",
    "unknown": "❓",
    "not-applicable": "—",
}
STATUSES = set(SYMBOLS)
PLATFORMS = ("ios", "android", "web")
ASSUMED_MARK = "*"

# A public layer allowlists URL hosts instead of listing private ones, so this file never has
# to name a private host. Issue-tracker keys (ABC-123) are rejected outright.
ISSUE_KEY = re.compile(r"\b[A-Z][A-Z0-9]+-\d+\b")
URL = re.compile(r"\bhttps?://([^/\s\"'<>)]+)", re.IGNORECASE)
DEFAULT_PUBLIC_HOSTS = ("github.com",)
PUBLIC_ISSUE_URL = re.compile(r"^https://github\.com/")


def is_public_host(host, allowed):
    host = host.lower().split(":")[0]
    return any(host == a or host.endswith("." + a) for a in allowed)


class Config:
    def __init__(self, path, data, parent):
        self.path = os.path.abspath(path)
        self.dir = os.path.dirname(self.path)
        self.data = data
        self.parent = parent

    def chain(self):
        """Configs from the base layer to this one."""
        return (self.parent.chain() if self.parent else []) + [self]

    def resolve(self, relative):
        return os.path.normpath(os.path.join(self.dir, relative))


def read_text(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def load_json(path):
    with open(path, encoding="utf-8") as handle:
        return json.load(handle)


def load_config(path):
    data = load_json(path)
    parent = None
    if "extends" in data:
        parent = load_config(os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(path)), data["extends"])))
    return Config(path, data, parent)


def walk_strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for item in value.values():
            yield from walk_strings(item)
    elif isinstance(value, list):
        for item in value:
            yield from walk_strings(item)


def validate_layer(config, manifest, errors):
    rules = config.data.get("rules", {})
    ticket_rule = rules.get("tickets", "any")
    if ticket_rule == "public-url-only":
        allowed = tuple(h.lower() for h in rules.get("public_hosts", DEFAULT_PUBLIC_HOSTS))
        for text in walk_strings(manifest):
            match = ISSUE_KEY.search(text)
            if match:
                errors.append(f"{config.path}: issue key {match.group(0)!r} in a public layer: {text[:80]!r}")
            for url in URL.finditer(text):
                if not is_public_host(url.group(1), allowed):
                    errors.append(f"{config.path}: non-public host {url.group(1)!r} in a public layer: {text[:80]!r}")
    for feature in manifest.get("features", []):
        validate_platform_entries(f"feature {feature.get('id')}", feature.get("platforms", {}), ticket_rule, errors)
    for fid, override in manifest.get("override", {}).items():
        validate_platform_entries(f"override of {fid}", override.get("platforms", {}), ticket_rule, errors)


def validate_platform_entries(label, platforms, ticket_rule, errors):
    for platform, entry in platforms.items():
        if platform not in PLATFORMS:
            errors.append(f"{label}: unknown platform {platform!r}")
        if entry.get("status") not in STATUSES:
            errors.append(f"{label}: bad status {entry.get('status')!r} on {platform}")
        ticket = entry.get("ticket")
        if ticket and ticket_rule == "public-url-only" and not PUBLIC_ISSUE_URL.match(ticket):
            errors.append(f"{label}: ticket {ticket!r} is not a public issue URL")


def build_effective_manifest(config, errors):
    """Merge layers base-first. Returns (features by id in order, overrides report)."""
    features = {}
    order = []
    overrides = []
    for layer in config.chain():
        manifest = load_json(layer.resolve(layer.data["manifest"]))
        validate_layer(layer, manifest, errors)
        is_base = layer.parent is None
        for feature in manifest.get("features", []):
            fid = feature["id"]
            if fid in features:
                errors.append(f"duplicate feature id {fid!r} in {layer.path}")
                continue
            features[fid] = dict(feature, layer=layer.path)
            order.append(fid)
        if is_base:
            continue
        for fid, annotation in manifest.get("annotate", {}).items():
            if fid not in features:
                errors.append(f"annotate targets unknown feature {fid!r} in {layer.path}")
                continue
            target = features[fid]
            if "note" in annotation:
                target["extra_notes"] = target.get("extra_notes", []) + [annotation["note"]]
            if "ticket" in annotation:
                target["tickets"] = target.get("tickets", []) + [annotation["ticket"]]
        for fid, override in manifest.get("override", {}).items():
            if fid not in features:
                errors.append(f"override targets unknown feature {fid!r} in {layer.path}")
                continue
            if not override.get("reason"):
                errors.append(f"override of {fid!r} in {layer.path} has no reason")
            platforms = features[fid].setdefault("platforms", {})
            for platform, entry in override.get("platforms", {}).items():
                platforms[platform] = dict(entry, overridden=True)
                overrides.append((fid, platform, entry.get("status"), override.get("reason", "")))
        for fid in manifest.get("remove", []):
            errors.append(f"extension {layer.path} tries to delete base feature {fid!r}")
    return [features[fid] for fid in order], overrides


def load_results(config):
    """Per platform: {case id: result}. Later layers add cases; they may not redefine a case."""
    merged = {platform: {} for platform in PLATFORMS}
    for layer in config.chain():
        for platform, relative in layer.data.get("results", {}).items():
            path = layer.resolve(relative)
            if not os.path.exists(path):
                continue
            for case in load_json(path).get("cases", []):
                merged[platform].setdefault(case["id"], case)
    return merged


def results_dates(config):
    """Per platform: the date of its oldest results file, from the file's `generatedAt`."""
    dates = {}
    for layer in config.chain():
        for platform, relative in layer.data.get("results", {}).items():
            path = layer.resolve(relative)
            if not os.path.exists(path):
                continue
            generated = load_json(path).get("generatedAt")
            if not generated:
                continue
            date = generated[:10]
            # The oldest file is what a column is only as fresh as.
            if platform not in dates or date < dates[platform]:
                dates[platform] = date
    return dates


def classify(result):
    if result.get("skipped"):
        return "skip"
    if result.get("status") == "passed":
        return "pass"
    if result.get("expectedFailure"):
        return "xfail"
    return "fail"


def derive_from_cases(case_ids, platform_results):
    outcomes = [classify(platform_results[c]) for c in case_ids if c in platform_results]
    if not outcomes:
        return None
    counted = [o for o in outcomes if o != "skip"]
    if not counted:
        return {"status": "not-applicable", "basis": "measured"}
    if "fail" in counted:
        return {"status": "partial", "basis": "measured", "regression": True}
    if all(o == "pass" for o in counted):
        return {"status": "supported", "basis": "measured"}
    if all(o == "xfail" for o in counted):
        return {"status": "unsupported", "basis": "measured"}
    return {"status": "partial", "basis": "measured"}


def effective_platform_status(feature, platform, results, assumed):
    """Order: hand-set entry (override or non-suite) > measured from cases > assumed baseline > unknown.

    A hand-set entry still shows a regression from its cases, so a manual status cannot hide a newly
    failing case. Only an explicit override silences it."""
    entry = feature.get("platforms", {}).get(platform)
    derived = derive_from_cases(feature.get("cases", []), results[platform])
    if entry:
        status = dict(entry, basis=entry.get("basis", "manual"))
        if derived and derived.get("regression") and not entry.get("overridden"):
            status["regression"] = True
        return status
    if derived:
        return derived
    if platform in assumed:
        return {"status": assumed[platform], "basis": "assumed"}
    return {"status": "unknown", "basis": "none"}


CASE_ID_LINE = re.compile(r"""^\s*id:\s*['"]([^'"]+)['"]""")


def build_source_links(config, features, results, errors):
    """Maps case id to a URL at its definition. Layers are applied base-first and the last layer
    that defines a case wins, so an extension can point base cases at its own repository."""
    locations = {}
    for layer in config.chain():
        spec = layer.data.get("source_links")
        if not spec:
            continue
        root = layer.resolve(spec.get("root", "."))
        found = {}
        for relative in spec["files"]:
            path = layer.resolve(relative)
            if not os.path.exists(path):
                errors.append(f"source_links file not found: {path}")
                continue
            rel_path = os.path.relpath(path, root).replace(os.sep, "/")
            with open(path, encoding="utf-8") as handle:
                for number, line in enumerate(handle, start=1):
                    match = CASE_ID_LINE.match(line)
                    if match:
                        found.setdefault(match.group(1), []).append((rel_path, number))
        for case_id, places in found.items():
            locations[case_id] = (spec["url"], places)
    suite_cases = set()
    for platform in PLATFORMS:
        suite_cases.update(results[platform])
    links = {}
    if not locations:
        return links
    for feature in features:
        for case_id in feature.get("cases", []):
            if case_id not in locations:
                errors.append(f"case {case_id!r} (feature {feature['id']}) has no definition in the source_links files")
                continue
            url, places = locations[case_id]
            if len(places) > 1 and case_id in suite_cases:
                where = ", ".join(f"{p}:{n}" for p, n in places)
                errors.append(f"case id {case_id!r} is defined more than once: {where}")
                continue
            path, line = places[0]
            links[case_id] = url.format(path=path, line=line)
    return links


def check_rules(config, features, results, errors, warnings, today):
    suite_cases = set()
    for platform in PLATFORMS:
        suite_cases.update(results[platform])
    referenced = set()
    for feature in features:
        for case_id in feature.get("cases", []):
            referenced.add(case_id)
            if suite_cases and case_id not in suite_cases:
                errors.append(f"feature {feature['id']}: case {case_id!r} is not in the suite")
    unmapped = sorted(suite_cases - referenced)
    for case_id in unmapped:
        errors.append(f"suite case {case_id!r} is not referenced by any feature")
    stale_after = config.data.get("rules", {}).get("stale_after_days")
    for feature in features:
        for platform in PLATFORMS:
            entry = feature.get("platforms", {}).get(platform)
            if not entry or entry.get("status") in ("unknown", "not-applicable"):
                continue
            if not entry.get("evidence") or not entry.get("as_of"):
                errors.append(f"feature {feature['id']} ({platform}): hand-set status needs evidence and as_of")
                continue
            if stale_after:
                age = (today - datetime.date.fromisoformat(entry["as_of"])).days
                if age > stale_after:
                    warnings.append(f"feature {feature['id']} ({platform}): status is {age} days old")
            if entry.get("status") in ("unsupported", "partial") and not (entry.get("ticket") or feature.get("tickets")):
                warnings.append(f"feature {feature['id']} ({platform}): {entry['status']} with no ticket")


def render(config, features, results, overrides, dates, links):
    assumed = {}
    for layer in config.chain():
        assumed.update(layer.data.get("assumed", {}))
    title = config.data.get("title", "Valdi feature support")
    lines = [
        "<!-- Generated by apps/integration_test/feature_support/support_report.py. Do not edit. -->",
        "",
        f"# {title}",
        "",
        config.data.get("intro", ""),
        "",
        results_line(dates),
        "",
        "Legend: ✅ supported · ⚠️ partial · ❌ not supported · ⛔ will not be supported · "
        "❓ not yet assessed · — not applicable. A `*` means the status is assumed, not measured by a run.",
        "",
    ]
    groups = []
    for feature in features:
        if feature["group"] not in groups:
            groups.append(feature["group"])
    for group in groups:
        lines += [f"## {group}", "", "| Feature | Cases | iOS | Android | Web | Notes |", "| --- | --- | --- | --- | --- | --- |"]
        for feature in features:
            if feature["group"] != group:
                continue
            cells = []
            for platform in PLATFORMS:
                status = effective_platform_status(feature, platform, results, assumed)
                cell = SYMBOLS.get(status.get("status"), SYMBOLS["unknown"])
                if status.get("basis") == "assumed":
                    cell += ASSUMED_MARK
                if status.get("regression"):
                    cell += " (regression)"
                cells.append(cell)
            notes = [feature.get("note", "")] if feature.get("note") else []
            notes += feature.get("extra_notes", [])
            for platform in PLATFORMS:
                entry = feature.get("platforms", {}).get(platform)
                if entry and entry.get("note"):
                    notes.append(f"{platform}: {entry['note']}")
            for ticket in feature.get("tickets", []):
                notes.append(ticket)
            for platform in PLATFORMS:
                entry = feature.get("platforms", {}).get(platform)
                if entry and entry.get("ticket"):
                    notes.append(entry["ticket"])
            case_text = ", ".join(f"[`{c}`]({links[c]})" if c in links else f"`{c}`" for c in feature.get("cases", [])) or "—"
            lines.append(f"| {feature['name']} | {case_text} | {cells[0]} | {cells[1]} | {cells[2]} | {'; '.join(n for n in notes if n)} |")
        lines.append("")
    if overrides:
        lines += ["## Overrides of the base layer", "", "| Feature | Platform | Status | Reason |", "| --- | --- | --- | --- |"]
        for fid, platform, status, reason in overrides:
            lines.append(f"| {fid} | {platform} | {SYMBOLS.get(status, status)} | {reason} |")
        lines.append("")
    return "\n".join(lines)


def results_line(dates):
    # Dated by the results, not the run, so regenerating without new results is a no-op.
    if not dates:
        return "No measured results yet."
    labels = {"ios": "iOS", "android": "Android", "web": "Web"}
    parts = [f"{labels[p]} {dates[p]}" for p in PLATFORMS if p in dates]
    return f"Measured results: {', '.join(parts)}."


def run(config_path, today, check):
    config = load_config(config_path)
    errors, warnings = [], []
    features, overrides = build_effective_manifest(config, errors)
    if errors:
        # A malformed manifest cannot be rendered meaningfully; report it instead.
        return errors, warnings
    results = load_results(config)
    check_rules(config, features, results, errors, warnings, today)
    links = build_source_links(config, features, results, errors)
    page = render(config, features, results, overrides, results_dates(config), links)
    page_path = config.resolve(config.data["output"]["page"])
    if check:
        existing = read_text(page_path) if os.path.exists(page_path) else ""
        if existing != page:
            errors.append(f"{page_path} is out of date; regenerate it")
    elif not errors:
        os.makedirs(os.path.dirname(page_path), exist_ok=True)
        with open(page_path, "w", encoding="utf-8") as handle:
            handle.write(page)
    return errors, warnings


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--config", required=True)
    parser.add_argument(
        "--today",
        default=datetime.date.today().isoformat(),
        help="date used for staleness warnings; the page itself is dated by its results",
    )
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args(argv)
    errors, warnings = run(args.config, datetime.date.fromisoformat(args.today), args.check)
    for warning in warnings:
        print(f"warning: {warning}", file=sys.stderr)
    for error in errors:
        print(f"error: {error}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
