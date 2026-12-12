# SPDX-License-Identifier: GPL-3.0-or-later
"""Pure-data tests for the public pacing trace analyzer, including its CLI."""
import contextlib
import dataclasses
import importlib.util
import io
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch


SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "analyze-pacing.py"
spec = importlib.util.spec_from_file_location("flvr_pacing_analyzer", SCRIPT)
analysis = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = analysis
spec.loader.exec_module(analysis)
START = 60_000_000_000
END = START + 30*analysis.NS
MS = 1_000_000


def pair(t, serial, rig=1, profile=3):
    head = (rig, profile, serial, serial, serial+200, serial+201, 1500, 1100)
    offered = analysis.Event("offered", t-2*MS, *head, t-5*MS, t-4*MS, t-3*MS, t-3*MS, 0)
    # The worker can enter WaitGetPoses before the game starts this particular pair.
    accepted = analysis.Event("accepted", t, *head, t-5*MS, t-2*MS, t-12*MS, t-MS, t-MS)
    return [offered, accepted]


def marker(kind, t):
    return analysis.Event(kind, t, *([0]*13))


def fixture(rows=(), start=START, end=END, dropped=0, complete=1):
    header = f"FLVR_PACING_V1\t{start}\t{end}\t{dropped}\t{complete}"
    fields = ["\t".join(str(x) for x in dataclasses.astuple(r)) for r in rows]
    return "\n".join([header, "\t".join(analysis.COLUMNS), *fields])+"\n"


def read(text):
    return analysis.analyze(*analysis.parse(io.StringIO(text)))


class PacingTest(unittest.TestCase):
    def test_desktop_present_in_theatre_and_backward_compatibility(self):
        self.assertIsNone(read(fixture())["desktop_present"])
        rows = [
            dataclasses.replace(marker("present", START + i*10*MS),present=i+400)
            for i in range(3000)
        ]
        r = read(fixture(reversed(rows)))
        self.assertEqual(r["desktop_present"]["per_second"],100)
        self.assertEqual(r["desktop_present"]["intervals"]["p95_ms"],10)
        self.assertEqual(r["accepted_pairs"],0)
        self.assertEqual(r["integrity_issues"],{})
        r = read(fixture(rows[:20]+rows[21:]))
        self.assertEqual(r["integrity_issues"],{"discontinuous_present_trace":1})
    def test_regular_fixed_window_and_empty_edges(self):
        rows = []
        for i in range(3750):
            rows.extend(pair(START+(4+8*i)*MS,i+1))
        rows.reverse()
        r = read(fixture(rows))
        self.assertTrue(r["mean_rate_reached_120"])
        self.assertTrue(r["stable_application_120"])
        self.assertEqual(r["accepted_pairs_per_second"],125)
        self.assertEqual(r["accepted_intervals"]["p99_ms"],8)
        self.assertEqual(r["accepted_intervals"]["count"],3749)
        self.assertEqual((r["leading_gap_ms"],r["trailing_gap_ms"]),(4,4))
        self.assertEqual(r["matched_offers"],3750)
        self.assertEqual(r["positive_nonunit_steps"],{"eye":0,"update":0,"present":0})

    def test_high_average_can_miss_many_deadlines(self):
        rows = []
        for i in range(3750):
            t = START+4*MS+(i//2)*16*MS+(4*MS if i%2 else 0)
            rows.extend(pair(t,i+1))
        r = read(fixture(rows))
        self.assertTrue(r["mean_rate_reached_120"])
        self.assertFalse(r["stable_application_120"])
        self.assertEqual(r["accepted_intervals"]["over_budget"],1874)
        self.assertEqual(r["accepted_intervals"]["longest_consecutive_over_budget"],1)
        self.assertEqual(r["accepted_intervals"]["p95_ms"],12)
        self.assertIn("accepted_interval_over_budget",r["stable_disqualifiers"])

    def test_exact_integer_budget_and_run_length(self):
        g = analysis.summarize_gaps([8_333_333,8_333_334,8_333_334,1,9_000_000])
        self.assertEqual(g["over_budget"],3)
        self.assertEqual(g["longest_consecutive_over_budget"],2)
        self.assertAlmostEqual(g["over_budget_fraction"],.6)

    def test_window_membership_stage_clocks_and_cross_boundary(self):
        first = pair(START+MS,1)
        second = pair(START+9*MS,2)
        gpu1 = dataclasses.replace(first[1],kind="gpu",ns=START+10*MS,
                                   a=900_000,b=901_000,c=904_000,d=907_000,e=910_000)
        gpu2 = dataclasses.replace(second[1],kind="gpu",ns=START+18*MS,
                                   a=2_910_000,b=2_911_000,c=2_914_000,d=2_917_000,e=2_920_000)
        rows = [gpu2, marker("error",END), second[1], gpu1, first[1], first[0], second[0]]
        r = read(fixture(rows))
        self.assertEqual(r["outside_window_events"],2)  # Early offer and event exactly at end.
        self.assertEqual((r["matched_offers"],r["cross_window_offers"],r["matched_gpu_samples"]),(1,1,2))
        self.assertFalse(r["integrity_issues"])
        self.assertEqual(r["stage_ms"]["accepted"]["wait_get_poses"]["p50_ms"],11)
        self.assertAlmostEqual(r["stage_ms"]["gpu"]["all_instrumented_work"]["mean_ms"],.01)
        self.assertEqual(r["stage_ms"]["gpu"]["between_observed_work_includes_other_work_and_idle"]["mean_ms"],2)
        self.assertIn("trailing_gap_over_budget",r["stable_disqualifiers"])

    def test_gpu_optional_and_lost_boundaries_are_visible(self):
        r = read(fixture([marker("theatre",START),marker("skipped",START+2),marker("error",START+3)],
                         complete=0,dropped=7))
        self.assertEqual(r["seconds"],30)
        self.assertEqual(r["longest_observed_gap_ms"],30000)
        self.assertIsNone(r["leading_gap_ms"])
        self.assertIsNone(r["accepted_intervals"]["p99_ms"])
        self.assertEqual(r["accepted_pairs_per_second"],0)
        self.assertEqual((r["events"]["skipped"],r["dropped_records"]),(1,7))
        for reason in ("capture_incomplete","trace_records_dropped","theatre_in_window","error_in_window"):
            self.assertIn(reason,r["stable_disqualifiers"])

    def test_nonmonotone_source_switches_duplicates_and_wrong_join(self):
        p = pair(START+5*MS,1)
        second = [dataclasses.replace(e,update=1,eye=201,width=960,height=704)
                  for e in pair(START+13*MS,3)]
        third = pair(START+21*MS,1,rig=2,profile=9)
        bad_offer = dataclasses.replace(third[0],eye=999)
        rows = p+second+[bad_offer,third[1],p[1]]
        r = read(fixture(rows))
        self.assertEqual(r["rig_or_profile_changes"],1)
        self.assertEqual(r["events"]["accepted"],4)
        self.assertEqual(r["accepted_pairs"],3)
        self.assertEqual(r["unique_source_pairs"],2)
        self.assertEqual(r["positive_nonunit_steps"]["present"],1)
        self.assertEqual(set(r["source_resolutions"]),{"1500x1100","960x704"})
        for name in ("duplicate_accepted_key","repeated_eye_epoch_in_rig","nonadvancing_update_in_rig",
                     "accepted_offered_disagreement"):
            self.assertEqual(r["integrity_issues"][name],1)
        self.assertFalse(r["stable_application_120"])

    def test_invalid_stages_and_missing_in_window_offers(self):
        bad = dataclasses.replace(pair(START+5*MS,1)[1],e=START+6*MS)
        good = pair(START+13*MS,2)[1]
        r = read(fixture([bad,good]))
        self.assertEqual(r["integrity_issues"],{"accepted_stage_order":1,"missing_offer_inside_window":1})
        self.assertFalse(r["stable_application_120"])

    def test_gpu_skip_profile_changes_and_overlaps(self):
        rows = []
        for n, profile in enumerate((7,8,7,7), start=1):
            p = pair(START+n*8*MS,n,profile=profile)
            # The final input starts before the previous conversion ended.
            g = dataclasses.replace(p[1],kind="gpu",ns=p[1].ns+10,
                                    a=9,b=15,c=17,d=19,e=21)
            rows.extend([*p,g])
        r = read(fixture(rows))
        self.assertEqual(r["rig_or_profile_changes"],2)
        self.assertEqual(r["integrity_issues"]["gpu_order_overlap_or_clock_change"],1)
        self.assertNotIn("between_observed_work_includes_other_work_and_idle",r["stage_ms"]["gpu"])

    def test_truncated_interval_reports_real_duration(self):
        r = read(fixture(pair(START+4*MS,1),end=START+10*MS,complete=0))
        self.assertAlmostEqual(r["seconds"],.010)
        self.assertEqual(r["accepted_pairs_per_second"],100)
        self.assertIn("not_a_fixed_30_second_window",r["stable_disqualifiers"])

    def test_gaps_cover_capture_even_if_successes_form_one_tight_burst(self):
        rows = []
        for i in range(1000):
            rows.extend(pair(START+(5000+i)*MS,i+1))
        r = read(fixture(rows))
        self.assertEqual(r["accepted_intervals"]["pairs_per_second"],1000)
        self.assertEqual(r["leading_gap_ms"],5000)
        self.assertEqual(r["trailing_gap_ms"],24001)
        self.assertAlmostEqual(r["accepted_pairs_per_second"],1000/30)
        self.assertFalse(r["mean_rate_reached_120"])
        self.assertIn("leading_gap_over_budget",r["stable_disqualifiers"])

    def test_rejects_old_heartbeat_or_corrupt_schema(self):
        with self.assertRaisesRegex(ValueError,"Heartbeats"):
            read("[FirstLightSceneStereo] live ready HMD acceptedPairs=3600\n")
        for broken in (fixture().replace("kind\t","id\t"),
                       fixture().replace("\t0\t1\n","\t-1\t1\n",1),fixture()+"error\t0\n"):
            with self.assertRaises(ValueError):
                read(broken)

    def test_cli_json_and_text_write_stdout_only(self):
        for options in (["--json","example.tsv"],["example.tsv"]):
            out = io.StringIO()
            with patch.object(Path,"open",return_value=io.StringIO(fixture(pair(START+7*MS,1)))), contextlib.redirect_stdout(out):
                self.assertEqual(analysis.main(options),0)
            if "--json" in options:
                r = json.loads(out.getvalue())
                self.assertEqual(r["matched_offers"],1)
                self.assertFalse(r["stable_application_120"])
            else:
                self.assertIn("Physical headset refresh",out.getvalue())
                self.assertIn("longest consecutive run",out.getvalue())


if __name__ == "__main__":
    unittest.main()
