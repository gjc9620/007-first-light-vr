# SPDX-License-Identifier: GPL-3.0-or-later
"""Analyze a 30-second First Light VR FLVR_PACING_V1 application trace."""
import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
import json
from pathlib import Path
import sys


NS = 1_000_000_000
HZ = 120
COLUMNS = "kind ns rig profile present update eye renderer width height a b c d e".split()
KINDS = ("offered", "gpu", "accepted", "skipped", "theatre", "error", "present")


@dataclass(frozen=True)
class Event:
    kind: str
    ns: int
    rig: int
    profile: int
    present: int
    update: int
    eye: int
    renderer: int
    width: int
    height: int
    a: int
    b: int
    c: int
    d: int
    e: int

    @property
    def key(self):
        return self.rig, self.profile, self.present

    @property
    def source(self):
        return self.update, self.eye, self.renderer, self.width, self.height


def numbers(fields, line):
    if not all(s.isascii() and s.isdecimal() for s in fields):
        raise ValueError(f"Line {line}: expected unsigned decimal integers.")
    values = [int(s) for s in fields]
    if any(v.bit_length() > 64 for v in values):
        raise ValueError(f"Line {line}: field exceeds the recorder's unsigned 64-bit range.")
    return values


def parse(stream):
    first = stream.readline().rstrip("\r\n").split("\t")
    if len(first) != 5 or first[0] != "FLVR_PACING_V1":
        raise ValueError("Expected FLVR_PACING_V1 TSV. Heartbeats do not contain individual pair times.")
    start, end, dropped, complete = numbers(first[1:], 1)
    if end <= start or complete not in (0, 1):
        raise ValueError("Invalid capture bounds or complete flag.")
    if stream.readline().rstrip("\r\n").split("\t") != COLUMNS:
        raise ValueError("Line 2: incorrect FLVR_PACING_V1 column header.")
    rows = []
    for line, text in enumerate(stream, 3):
        fields = text.rstrip("\r\n").split("\t")
        if len(fields) != len(COLUMNS) or fields[0] not in KINDS:
            raise ValueError(f"Line {line}: incorrect event kind or number of columns.")
        rows.append(Event(fields[0], *numbers(fields[1:], line)))
    return start, end, dropped, bool(complete), rows


def distribution(values):
    """All distributions use nearest-rank percentiles and report milliseconds."""
    if not values:
        return {"count": 0, "mean_ms": None, "p50_ms": None, "p95_ms": None,
                "p99_ms": None, "max_ms": None}
    ordered = sorted(values)
    n = len(ordered)
    result = {"count": n, "mean_ms": sum(ordered) / n / 1_000_000}
    for p in (50, 95, 99):
        result[f"p{p}_ms"] = ordered[(p * n + 99) // 100 - 1] / 1_000_000
    result["max_ms"] = ordered[-1] / 1_000_000
    return result


def exceeds_budget(ns):
    # Avoid silently rounding up 1/120 second to 8,333,334 ns.
    return ns * HZ > NS


def summarize_gaps(values):
    late = run = longest = 0
    for ns in values:
        if exceeds_budget(ns):
            late += 1
            run += 1
            longest = max(longest, run)
        else:
            run = 0
    result = distribution(values)
    result.update(over_budget=late, over_budget_fraction=late / len(values) if values else None,
                  longest_consecutive_over_budget=longest)
    return result


def stage_values(event):
    a, b, c, d, e, ns = event.a, event.b, event.c, event.d, event.e, event.ns
    if event.kind == "offered" and a <= b <= c <= d <= ns and e == 0:
        return {"draw_to_offer": b-a, "offer_lock": c-b, "lock_to_record": d-c,
                "record_execute_signal": ns-d, "draw_to_queue": ns-a}
    if event.kind == "accepted" and a <= b <= e <= ns and c <= d <= e:
        return {"draw_to_queue": b-a, "queue_to_submit_start": e-b, "wait_get_poses": d-c,
                "after_queue_and_pose_ready": e-max(b,d), "both_submits": ns-e, "draw_to_accept": ns-a}
    if event.kind == "gpu" and a <= b <= c <= d <= e:
        return {"witness": b-a, "exposure": c-b, "reference_meter": d-c, "eye_conversion": e-d,
                "all_instrumented_work": e-a}
    return None


def analyze(start, end, dropped, complete, rows):
    duration = end-start
    events = [r for r in rows if start <= r.ns < end]
    # ns is CPU time for all kinds, including GPU completion observation.
    # GPU samples a..e have their own clock.
    counts = Counter(r.kind for r in events)
    issues = Counter()
    by_kind = {kind: {} for kind in ("accepted", "offered", "gpu")}
    stages = {kind: defaultdict(list) for kind in by_kind}
    for r in sorted(events, key=lambda v: (v.ns, v.present)):
        if r.kind not in by_kind:
            continue
        sample = stage_values(r)
        if sample is None:
            issues[f"{r.kind}_stage_order"] += 1
            continue
        if not all((r.rig, r.profile, r.present)) or (r.kind == "accepted" and
                not all((r.update, r.eye, r.width, r.height))):
            issues[f"{r.kind}_invalid_identity"] += 1
            continue
        if r.key in by_kind[r.kind]:
            issues[f"duplicate_{r.kind}_key"] += 1
            continue
        by_kind[r.kind][r.key] = r
        for name, delta in sample.items():
            stages[r.kind][name].append(delta)

    presents = sorted((r for r in events if r.kind=="present"), key=lambda r: (r.ns,r.present))
    present_gaps = [b.ns-a.ns for a,b in zip(presents, presents[1:])]
    if any(not r.present for r in presents):
        issues["invalid_present_serial"] += 1
    for a,b in zip(presents, presents[1:]):
        if b.present!=a.present+1 or b.ns<=a.ns:
            issues["discontinuous_present_trace"] += 1
    desktop = None
    if presents:
        desktop = {
            "count": len(presents),
            "per_second": len(presents)*NS/duration,
            "intervals": distribution(present_gaps),
            "first_serial": presents[0].present,
            "last_serial": presents[-1].present,
        }

    accepted = list(by_kind["accepted"].values())
    offers, gpu = by_kind["offered"], by_kind["gpu"]
    matched_offers = matched_gpu = outside_offer = 0
    for r in accepted:
        if r.key in offers:
            match = offers[r.key]
            matched_offers += 1
            if (r.a, r.b, r.source) != (match.a, match.ns, match.source):
                issues["accepted_offered_disagreement"] += 1
        elif r.b < start:
            outside_offer += 1
        else:
            issues["missing_offer_inside_window"] += 1
        if r.key in gpu:
            matched_gpu += 1
            if r.source != gpu[r.key].source:
                issues["accepted_gpu_identity_disagreement"] += 1
    # Native presents determine submission order, independently of delayed CPU
    # observation. A change of rig or profile breaks the GPU timing sequence.
    gpu_groups = defaultdict(list)
    for r in gpu.values():
        gpu_groups[r.rig].append(r)
    for group in gpu_groups.values():
        group.sort(key=lambda v: v.present)
        for old, new in zip(group, group[1:]):
            if new.profile != old.profile:
                continue
            if new.a < old.e:
                issues["gpu_order_overlap_or_clock_change"] += 1
            else:
                stages["gpu"]["between_observed_work_includes_other_work_and_idle"].append(new.a-old.e)
                stages["gpu"]["observed_completion_to_completion"].append(new.e-old.e)

    gaps = [b.ns-a.ns for a, b in zip(accepted, accepted[1:])]
    adjacent = summarize_gaps(gaps)
    if gaps and sum(gaps):
        adjacent["pairs_per_second"] = len(gaps)*NS/sum(gaps)
    else:
        adjacent["pairs_per_second"] = None
    first = accepted[0].ns-start if accepted else None
    last = end-accepted[-1].ns if accepted else None
    previous = {}
    jumps = Counter()
    unique_eyes = set()
    changes = 0
    last_session = None
    for r in accepted:
        session = (r.rig, r.profile)
        if last_session is not None and session != last_session:
            changes += 1
        last_session = session
        if (r.rig, r.eye) in unique_eyes:
            issues["repeated_eye_epoch_in_rig"] += 1
        unique_eyes.add((r.rig, r.eye))
        if r.rig in previous:
            old = previous[r.rig]
            for attr in ("eye", "update", "present"):
                delta = getattr(r, attr)-getattr(old, attr)
                if delta <= 0:
                    issues[f"nonadvancing_{attr}_in_rig"] += 1
                elif delta > 1:
                    jumps[attr] += 1
        previous[r.rig] = r
    if any(g == 0 for g in gaps):
        issues["tied_accept_timestamp"] = gaps.count(0)
    extents = Counter(f"{r.width}x{r.height}" for r in accepted)
    reasons = []
    if not complete: reasons.append("capture_incomplete")
    if dropped: reasons.append("trace_records_dropped")
    if duration != 30*NS: reasons.append("not_a_fixed_30_second_window")
    if issues: reasons.append("event_integrity")
    if counts["theatre"]: reasons.append("theatre_in_window")
    if counts["error"]: reasons.append("error_in_window")
    if changes: reasons.append("rig_or_profile_changed")
    if len(extents) > 1: reasons.append("source_resolution_changed")
    if len(accepted) < 2: reasons.append("insufficient_pairs")
    if len(unique_eyes)*NS < HZ*duration: reasons.append("unique_source_rate_below_120")
    if adjacent["over_budget"]: reasons.append("accepted_interval_over_budget")
    if first is not None and exceeds_budget(first): reasons.append("leading_gap_over_budget")
    if last is not None and exceeds_budget(last): reasons.append("trailing_gap_over_budget")
    rate = len(accepted)*NS/duration
    return {
        "protocol": "FLVR_PACING_V1", "start_ns": start, "end_ns_exclusive": end,
        "seconds": duration/NS, "capture_complete": complete, "dropped_records": dropped,
        "outside_window_events": len(rows)-len(events),
        "events": {k:counts[k] for k in KINDS}, "accepted_pairs": len(accepted),
        "accepted_pairs_per_second": rate, "unique_source_pairs": len(unique_eyes),
        "unique_source_pairs_per_second":len(unique_eyes)*NS/duration,
        "mean_rate_reached_120":len(accepted)*NS >= HZ*duration,
        "stable_application_120":not reasons, "stable_disqualifiers":reasons,
        "budget_ms":1000/HZ, "leading_gap_ms":None if first is None else first/1_000_000,
        "trailing_gap_ms":None if last is None else last/1_000_000,
        "longest_observed_gap_ms":max(gaps+[first,last])/1_000_000 if accepted else duration/1_000_000,
        "accepted_intervals":adjacent, "rig_or_profile_changes":changes, "source_resolutions":dict(extents),
        "positive_nonunit_steps":{name:jumps[name] for name in ("eye","update","present")},
        "integrity_issues":dict(issues), "matched_offers":matched_offers, "matched_gpu_samples":matched_gpu,
        "cross_window_offers":outside_offer,
        "stage_ms":{kind:{name:distribution(vals) for name,vals in samples.items()} for kind,samples in stages.items()},
        "desktop_present":desktop,
        "scope":"Application Present callbacks and stereo submissions. GPU timings cover only recorded commands. Physical headset refresh, scanout and reprojection are unmeasured."
    }


def text_report(data):
    def fmt(v):
        return "n/a" if v is None else f"{v:.6f}"
    lines = [f"Application stereo pacing, {data['seconds']:.6f} s",
             f"Window: {data['accepted_pairs']} accepted pairs, {data['accepted_pairs_per_second']:.3f}/s; "
             f"{data['unique_source_pairs']} unique source pairs, {data['unique_source_pairs_per_second']:.3f}/s",
             "Mean reached 120/s: "+str(data["mean_rate_reached_120"]),
             "Strict sustained application 120/s: "+str(data["stable_application_120"]),
             "Disqualifiers: "+(", ".join(data["stable_disqualifiers"]) or "none"),
             f"Leading/trailing gaps (ms): {fmt(data['leading_gap_ms'])} / {fmt(data['trailing_gap_ms'])}",
             f"Capture complete: {data['capture_complete']}; dropped records: {data['dropped_records']}; "
             f"outside-window events: {data['outside_window_events']}",
             "Events: "+", ".join(f"{k}={v}" for k,v in data["events"].items()),
             f"Rig/profile changes: {data['rig_or_profile_changes']}; resolutions: {data['source_resolutions']}",
             f"Non-unit forward steps: {data['positive_nonunit_steps']}; integrity issues: {data['integrity_issues']}",
             f"Accepted pairs matched to offer / GPU: {data['matched_offers']} / {data['matched_gpu_samples']}; "
             f"queued before window: {data['cross_window_offers']}"]
    desktop = data["desktop_present"]
    if desktop is not None:
        p95 = fmt(desktop["intervals"]["p95_ms"])
        lines.append(f"Game Present callbacks: {desktop['count']} in the window, "
                     f"{desktop['per_second']:.3f}/s, P95 interval {p95} ms.")
    gaps = data["accepted_intervals"]
    lines.extend([f"Adjacent success rate: {fmt(gaps['pairs_per_second'])}/s",
                  f"Intervals strictly over 1/120 s: {gaps['over_budget']}/{gaps['count']}; "
                  f"longest consecutive run: {gaps['longest_consecutive_over_budget']}",
                  "Stage (ms)                                          count     mean       P50       P95       P99       max"])
    def row(label, dist):
        return f"{label:<52}{dist['count']:>6} "+' '.join(
            f"{fmt(dist[k]):>9}" for k in ("mean_ms","p50_ms","p95_ms","p99_ms","max_ms"))
    lines.append(row("accepted intervals",gaps))
    for kind,names in data["stage_ms"].items():
        for label,dist in names.items():
            lines.append(row(kind+"."+label,dist))
    lines.append(data["scope"])
    return "\n".join(lines)


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__, epilog="The fixed-window rate includes leading and trailing silence. "
        "Nearest-rank interval percentiles describe adjacent successful submissions; physical display timing is outside this trace.")
    cli.add_argument("trace",type=Path,help="UTF-8 FLVR_PACING_V1 TSV")
    cli.add_argument("--json",action="store_true",help="Print the full report as JSON to standard output.")
    args=cli.parse_args(argv)
    try:
        with args.trace.open(encoding="utf-8-sig",newline="") as stream:
            data=analyze(*parse(stream))
    except (OSError,UnicodeError,ValueError) as err:
        cli.exit(2,f"{cli.prog}: {err}\n")
    print(json.dumps(data,indent=2,allow_nan=False) if args.json else text_report(data))
    return 0


if __name__ == "__main__":
    sys.exit(main())
