from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "evo_observe"))

import ford  # noqa: E402

TICK = 0.1


def write_seed(output: Path, seed: int, trips: list[dict], lineage: list[dict] | None = None,
               events: list[dict] | None = None) -> None:
    directory = output / f"seed-{seed}"
    directory.mkdir(parents=True)
    (directory / "run.json").write_text(json.dumps({"seed": seed, "tick_seconds": TICK}), encoding="utf-8")
    (directory / "trips.jsonl").write_text("".join(json.dumps(line) + "\n" for line in trips), encoding="utf-8")
    (directory / "lineage.jsonl").write_text("".join(json.dumps(line) + "\n" for line in lineage or []),
                                             encoding="utf-8")
    (directory / "events.jsonl").write_text("".join(json.dumps(line) + "\n" for line in events or []),
                                            encoding="utf-8")


def born(walker: int, generation: int = 1, role: str = "grazer") -> dict:
    return {"tick": walker, "event": "born", "id": walker, "parent": 1, "role": role, "generation": generation}


def died(walker: int, tick: int) -> dict:
    return {"tick": tick, "event": "died", "id": walker, "cause": "aged"}


def walk(walker: int, generation: int, directness: float, ford_name: str = "narrow") -> dict:
    return {**trip(generation, 100, 1, directness, ford_name), "id": walker}


def family(seed: int, then: float | None = 0.0, now: float | None = 0.8, trips: list[ford.Trip] | None = None,
           now_trips: list[ford.Trip] | None = None, died_out: bool = False) -> ford.Family:
    return ford.Family(seed, then, now, trips or [], now_trips or [], died_out)


def rule(number: int, found: list[ford.Family], control: list[ford.Family] | None = None) -> ford.Rule:
    return ford.judge(found, control or [])[number - 1]


def trip(generation: int, ticks: int, walked: float, shortest: float, ford_name: str = "narrow",
         knew: bool = False) -> dict:
    return {
        "id": generation,
        "generation": generation,
        "tribe": 0,
        "start_tick": 100,
        "end_tick": 100 + ticks,
        "walked": walked,
        "shortest": shortest,
        "ford": ford_name,
        "knew": knew,
    }


class FordTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def test_then_is_the_earliest_and_now_the_latest_generation_with_enough_trips(self):
        trips = [trip(2, 500, 40, 10, "wide")] * 3 + [trip(5, 100, 12, 10, "narrow", True)] * 4
        trips += [trip(9, 100, 20, 10)] * 2
        write_seed(self.output, 1, trips)
        [seed] = ford.seeds(self.output)
        self.assertEqual(seed.then.generation, 2)
        self.assertEqual(seed.now.generation, 5)
        self.assertAlmostEqual(seed.then.directness, 0.25)
        self.assertAlmostEqual(seed.now.seconds, 10.0)
        self.assertEqual(seed.then.narrow, 0)
        self.assertTrue(seed.learned(1.5))

    def test_a_line_that_walks_as_far_as_before_has_not_learned(self):
        write_seed(self.output, 1, [trip(2, 100, 20, 10)] * 3 + [trip(8, 100, 18, 10)] * 3)
        [seed] = ford.seeds(self.output)
        self.assertFalse(seed.learned(1.5))

    def test_a_seed_with_one_generation_of_trips_or_none_compares_nothing(self):
        write_seed(self.output, 1, [trip(3, 100, 20, 10)] * 5)
        write_seed(self.output, 2, [])
        found = ford.seeds(self.output)
        self.assertFalse(any(seed.learned(1.5) for seed in found))
        self.assertIsNone(found[1].then)
        text = ford.report(found)
        self.assertIn("0 of 2 seeds", text)

    def test_directness_stays_within_one_and_a_trip_not_walked_counts_as_direct(self):
        self.assertEqual(ford.trip_of(trip(1, 10, 9, 10), TICK).directness, 1.0)
        self.assertEqual(ford.trip_of(trip(1, 10, 0, 0), TICK).directness, 1.0)

    def test_the_report_splits_trips_by_whether_the_grazer_knew_across(self):
        write_seed(self.output, 1, [trip(2, 100, 20, 10)] * 3 + [trip(6, 50, 11, 10, knew=True)] * 3)
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(ford.main([str(self.output)]), 0)
        self.assertIn("did not know ACROSS: 3", out.getvalue())
        self.assertIn("knew ACROSS: 3", out.getvalue())
        self.assertIn("1 of 1 seeds", out.getvalue())

    def test_now_exactly_the_factor_times_as_direct_as_then_has_learned(self):
        write_seed(self.output, 1, [trip(2, 100, 20, 10)] * 3 + [trip(7, 100, 40, 30)] * 3)
        [seed] = ford.seeds(self.output)
        self.assertEqual(seed.then.directness, 0.5)
        self.assertEqual(seed.now.directness, 0.75)
        self.assertTrue(seed.learned(1.5))

    def test_half_of_now_through_the_narrow_ford_is_not_most_of_it(self):
        trips = [trip(2, 100, 40, 10)] * 3 + [trip(7, 100, 10, 10, "narrow")] * 2 + [trip(7, 100, 10, 10, "wide")] * 2
        write_seed(self.output, 1, trips)
        [seed] = ford.seeds(self.output)
        self.assertEqual(seed.now.narrow, 0.5)
        self.assertFalse(seed.learned(1.5))

    def test_a_generation_is_measured_by_its_median_trip_not_its_mean(self):
        trips = [trip(2, 100, 100, 10), trip(2, 300, 20, 10), trip(2, 800, 50, 30)]
        write_seed(self.output, 1, trips + [trip(6, 100, 10, 10)] * 3)
        [seed] = ford.seeds(self.output)
        self.assertAlmostEqual(seed.then.directness, 0.5)
        self.assertAlmostEqual(seed.then.seconds, 30.0)

    def test_without_a_control_the_options_still_set_the_trips_and_the_factor(self):
        write_seed(self.output, 1, [trip(2, 100, 40, 10)] * 3 + [trip(6, 100, 20, 10)] * 3)
        for options, learned in (([], 1), (["--least", "4"], 0), (["--factor", "2"], 1), (["--factor", "2.1"], 0)):
            out = io.StringIO()
            with self.subTest(options=options), redirect_stdout(out):
                self.assertEqual(ford.main([str(self.output), *options]), 0)
            self.assertIn(f"{learned} of 1 seeds", out.getvalue())

    def test_a_cut_last_line_is_left_out_and_a_broken_earlier_one_is_refused(self):
        lineage = [born(walker) for walker in (11, 12, 13)]
        trips = [walk(walker, 1, 0.5) for walker in (11, 12, 13)] + [walk(walker, 2, 0.8) for walker in (21, 22, 23)]
        run, control = self.output / "run", self.output / "control"
        for seed in (1, 2):
            write_seed(run, seed, trips, lineage, [crossed(300)])
        write_seed(control, 1, trips, lineage)
        whole = ford.seeds(run)[0], ford.families(run)[0]
        extra = {"trips": walk(24, 2, 0.1), "lineage": died(11, 400), "events": crossed(50)}
        for name, line in extra.items():
            with (run / "seed-2" / f"{name}.jsonl").open("a", encoding="utf-8") as file:
                file.write(json.dumps(line)[:-4])
        cut_seed, cut_family = ford.seeds(run)[1], ford.families(run)[1]
        self.assertEqual((cut_seed.trips, cut_seed.before, cut_seed.after),
                         (whole[0].trips, whole[0].before, whole[0].after))
        self.assertEqual((cut_family.then, cut_family.now, cut_family.after),
                         (whole[1].then, whole[1].now, whole[1].after))
        table = [str(run)]
        decision = [str(run), "--control", str(control)]
        for name, command, told in (("trips", table, "| 2 |"), ("events", table, "| 2 |"),
                                    ("lineage", decision, "| 2 of 2 seeds |")):
            printed = io.StringIO()
            with redirect_stdout(printed):
                self.assertEqual(ford.main(command), 0)
            self.assertIn(told, printed.getvalue())
            path = run / "seed-2" / f"{name}.jsonl"
            cut = path.read_bytes()
            path.write_bytes(cut + b"\n")
            with self.subTest(name), self.assertRaises(ValueError):
                ford.main(command)
            path.write_bytes(cut)

    def test_a_seed_stopped_in_its_first_lines_has_no_trips_in_the_run_and_in_the_control(self):
        trips = [walk(walker, 1, 0.5) for walker in (11, 12, 13)] + [walk(walker, 2, 0.8) for walker in (21, 22, 23)]
        run, control = self.output / "run", self.output / "control"
        write_seed(run, 1, trips, [born(walker) for walker in (11, 12, 13)])
        for output, seed in ((run, 2), (control, 1)):
            write_seed(output, seed, [])
            for name, start in (("trips", b'{"id":1'), ("lineage", b'{"tick":0,"ev'), ("events", b"{")):
                (output / f"seed-{seed}" / f"{name}.jsonl").write_bytes(start)
        table, decision = io.StringIO(), io.StringIO()
        with redirect_stdout(table):
            self.assertEqual(ford.main([str(run)]), 0)
        with redirect_stdout(decision):
            self.assertEqual(ford.main([str(run), "--control", str(control)]), 0)
        self.assertIn("| 1 | 6 | gen 1: 0.50, ", table.getvalue())
        self.assertIn("| 2 | 0 | — | — | no |", table.getvalue())
        self.assertIn("| 1. There is a picture | 1 of 2 seeds |", decision.getvalue())
        self.assertIn("6 trips on 1 of 2 seeds", decision.getvalue())
        self.assertIn("- Control: median then —, now —; 0 trips on 0 of 1 seeds", decision.getvalue())
        self.assertIn("higher on 0 of 0 pairs", decision.getvalue())

    def test_an_empty_output_is_an_error(self):
        with redirect_stderr(io.StringIO()):
            self.assertEqual(ford.main([str(self.output)]), 2)


def between(start: int, end: int, directness: float, ford_name: str = "narrow", tribe: int = 0, **more) -> dict:
    return {**trip(3, 1, 100, 100 * directness, ford_name), "start_tick": start, "end_tick": end, "tribe": tribe,
            **more}


def crossed(tick: int, tribe: int = 0) -> dict:
    return {"tick": tick, "kind": "crossed", "tribe": tribe}


class CampTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def only(self, trips: list[dict], events: list[dict] | None = None) -> ford.Seed:
        write_seed(self.output, 1, trips, events=events)
        [seed] = ford.seeds(self.output)
        return seed

    def test_the_first_crossing_splits_the_trips_and_one_under_way_belongs_to_neither(self):
        seed = self.only([between(10, 200, 0.1), between(10, 201, 0.2), between(199, 300, 0.3),
                          between(200, 300, 0.4)], [crossed(500), crossed(200), {"tick": 5, "kind": "fire_lit", "tribe": 0}])
        self.assertEqual([round(made.directness, 1) for made in seed.before], [0.1])
        self.assertEqual([round(made.directness, 1) for made in seed.after], [0.4])
        self.assertIn("in neither: 2", ford.report([seed]))

    def test_a_camp_that_never_knew_a_ford_has_only_trips_before(self):
        seed = self.only([between(10, 200, 0.5)] * 4)
        self.assertEqual((len(seed.before), len(seed.after)), (4, 0))
        self.assertFalse(seed.compares_the_camp(3))
        self.assertIn("Trips after the camp knew a ford: 0", ford.report([seed]))

    def test_each_tribe_learns_from_its_own_crossing(self):
        seed = self.only([between(300, 400, 0.5, tribe=0), between(300, 400, 0.5, tribe=1)], [crossed(200, 1)])
        self.assertEqual([made.tribe for made in seed.before], [0])
        self.assertEqual([made.tribe for made in seed.after], [1])

    def test_a_line_learned_from_the_camp_by_the_same_factor_and_the_narrow_ford(self):
        for after, name, learned in ((0.6, "narrow", True), (0.59, "narrow", False), (0.9, "wide", False)):
            with self.subTest(after=after, ford=name):
                seed = ford.Seed(1, before=[ford.trip_of(between(1, 2, 0.4), TICK)] * 3,
                                 after=[ford.trip_of(between(3, 4, after, name), TICK)] * 3)
                self.assertEqual(seed.learned_from_the_camp(1.5, 3), learned)
                self.assertFalse(seed.learned_from_the_camp(1.5, 4))

    def test_the_walk_from_setting_out_is_scored_apart_from_the_walk_before_it(self):
        made = ford.trip_of(between(1, 500, 0.3, set_out_tick=400, set_out_walked=60, set_out_shortest=30, turns=2),
                            TICK)
        self.assertAlmostEqual(made.share_before, 0.6)
        self.assertAlmostEqual(made.straight, 0.75)
        text = ford.report([ford.Seed(1, trips=[made], after=[made])])
        self.assertIn("1 set out for the ford: 60% of the walk came before the last time they did, directness from there 0.75", text)
        self.assertIn("turned back 2 times (1 of 1 trips)", text)

    def test_a_trip_without_setting_out_is_read_as_before(self):
        made = ford.trip_of(between(1, 500, 0.3), TICK)
        self.assertIsNone(made.share_before)
        self.assertIsNone(made.straight)
        self.assertNotIn("set out for the ford", ford.report([ford.Seed(1, trips=[made], after=[made])]))

    def test_a_trip_that_turned_back_and_never_set_out_again_still_tells_it_turned_back(self):
        given_up = ford.trip_of(between(1, 500, 0.3, turns=1), TICK)
        self.assertRegex(ford.report([ford.Seed(1, trips=[given_up], after=[given_up])]), r"turned back 1\b")

    def test_a_line_without_trips_on_both_sides_is_never_compared_even_with_no_least(self):
        after = ford.trip_of(between(300, 400, 0.9), TICK)
        seed = ford.Seed(1, trips=[after], after=[after])
        self.assertFalse(seed.compares_the_camp(0))
        self.assertIn("0 of the 0 seeds", ford.report([seed], least=0))

    def test_the_least_trips_of_the_command_line_hold_for_the_camp_too(self):
        write_seed(self.output, 1, [between(10, 100, 0.2), between(300, 400, 0.9)], events=[crossed(200)])
        for least, answer in (("1", "1 of the 1 seeds with at least 1 trips"), ("2", "0 of the 0 seeds")):
            out = io.StringIO()
            with self.subTest(least=least), redirect_stdout(out):
                self.assertEqual(ford.main([str(self.output), "--least", least]), 0)
            self.assertIn(answer, out.getvalue())

    def test_with_a_control_the_trips_after_are_read_from_each_runs_own_crossing(self):
        run, control = self.output / "run", self.output / "control"
        write_seed(run, 1, [between(10, 90, 0.1)] * 3 + [between(200, 300, 0.8)] * 3, events=[crossed(100)])
        write_seed(control, 1, [between(200, 300, 0.1)] * 3 + [between(500, 600, 0.5)] * 3, events=[crossed(400)])
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(ford.main([str(run), "--control", str(control)]), 0)
        self.assertIn("After the camp knew a ford, over 1 seeds", out.getvalue())
        self.assertIn("median gain in directness +0.300, higher on 1 of 1 pairs", out.getvalue())


class CampGainTests(unittest.TestCase):
    def pair(self, seed: int, run: float, control: float, trips: int = 3) -> tuple[ford.Family, ford.Family]:
        made = [[ford.trip_of(between(1, 2, directness), TICK)] * trips for directness in (run, control)]
        first, second = family(seed), family(seed)
        first.after, second.after = made
        return first, second

    def gain(self, *pairs: tuple[ford.Family, ford.Family]) -> str:
        return ford.camp_gain([first for first, _ in pairs], [second for _, second in pairs])

    def test_the_trips_after_are_paired_with_the_controls_by_seed(self):
        text = self.gain(self.pair(1, 0.8, 0.5), self.pair(2, 0.7, 0.5), self.pair(3, 0.4, 0.5), self.pair(4, 0.5, 0.5))
        self.assertIn("over 4 seeds", text)
        self.assertIn("median gain in directness +0.100, higher on 2 of 3 pairs, p = 0.5000", text)

    def test_a_seed_with_too_few_trips_after_or_no_control_is_left_out(self):
        alone, _ = self.pair(2, 0.9, 0.1)
        few = self.pair(3, 0.9, 0.1, trips=2)
        whole = self.pair(1, 0.6, 0.5)
        text = ford.camp_gain([whole[0], alone, few[0]], [whole[1], few[1]])
        self.assertIn("over 1 seeds", text)

    def test_nothing_to_pair_says_so_without_failing(self):
        self.assertIn("over 0 seeds", ford.camp_gain([family(1)], []))


class GroupTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def observed(self, trips: list[dict], lineage: list[dict]) -> ford.Family:
        write_seed(self.output, 1, trips, lineage)
        [found] = ford.families(self.output)
        return found

    def test_a_life_without_a_trip_scores_nothing(self):
        found = self.observed([walk(2, 1, 0.9)], [born(2), born(3), born(4)])
        self.assertEqual(found.then, 0.0)
        found.trips.append(ford.Trip(3, 1, 10, 0.4, True, False))
        self.assertEqual(ford.first_lives([2, 3, 4], found.trips), [0.9, 0.4, 0.0])

    def test_a_life_is_scored_by_its_first_trip(self):
        trips = [walk(2, 1, 0.3), walk(2, 1, 0.9), walk(3, 1, 0.3), walk(3, 1, 0.9)]
        self.assertAlmostEqual(self.observed(trips, [born(2), born(3), born(4)]).then, 0.3)

    def test_then_is_the_first_eight_born_in_generation_one_and_no_other_generation(self):
        lineage = [born(20, 2)] + [born(walker) for walker in range(2, 13)]
        trips = [walk(walker, 1, 0.5) for walker in range(2, 6)] + [walk(walker, 1, 1.0) for walker in range(10, 13)]
        self.assertAlmostEqual(self.observed(trips, lineage).then, 0.25)

    def test_then_needs_three_lives(self):
        self.assertIsNone(self.observed([walk(2, 1, 0.5), walk(3, 1, 0.5)], [born(2), born(3)]).then)

    def test_the_founder_is_no_part_of_then(self):
        founder = {**born(1, 0), "event": "present"}
        self.assertIsNone(self.observed([walk(1, 0, 0.5)], [founder, born(2), born(3)]).then)

    def test_hunters_do_not_count(self):
        lineage = [born(2, role="hunter"), born(3), born(4), born(5), born(30, 4, "hunter"), born(31, 4)]
        trips = [walk(walker, 1, 0.6) for walker in (3, 4)] + [walk(2, 1, 0.1)]
        trips += [walk(30, 4, 0.1), walk(31, 4, 0.9), walk(31, 4, 0.9)]
        found = self.observed(trips, lineage)
        self.assertAlmostEqual(found.then, 0.6)
        self.assertIsNone(found.now)
        self.assertEqual(len(found.trips), 4)

    def test_hunters_take_no_place_among_the_first_eight_lives(self):
        lineage = [born(walker, role="hunter") for walker in range(2, 7)] + [born(walker) for walker in range(7, 15)]
        trips = [walk(walker, 1, 0.6) for walker in range(10, 15)]
        self.assertAlmostEqual(self.observed(trips, lineage).then, 0.6)

    def test_now_is_the_first_eight_trips_of_the_latest_generation_with_three(self):
        trips = [walk(20, 5, 0.2)] * 3 + [walk(30, 7, 0.8)] * 5 + [walk(31, 7, 0.6)] * 6 + [walk(40, 9, 1.0)] * 2
        found = self.observed(trips, [])
        self.assertEqual([made.generation for made in found.now_trips], [7] * 8)
        self.assertAlmostEqual(found.now, 0.8)

    def test_generation_one_and_the_founder_are_never_now(self):
        trips = [walk(1, 0, 0.9)] * 3 + [walk(2, 1, 0.9)] * 3
        self.assertIsNone(self.observed(trips, [born(2), born(3), born(4)]).now)

    def test_a_line_without_a_living_grazer_at_the_end_has_died_out(self):
        self.assertTrue(self.observed([], [born(2), died(2, 50)]).died_out)
        write_seed(self.output, 2, [], [born(2), born(3), died(2, 50)])
        self.assertFalse(ford.families(self.output)[1].died_out)


class RuleTests(unittest.TestCase):
    def test_the_thresholds_are_the_plans(self):
        self.assertEqual(
            (ford.PLANNED_SEEDS, ford.GROUP_LEAST, ford.GROUP_MOST, ford.LEAST_PICTURES, ford.TIMES_THEN,
             ford.LEAST_SHARE_DIFFERING, ford.LEAST_NOW, ford.LEAST_GAIN, ford.BELOW_P, ford.LEAST_PAIRS),
            (150, 3, 8, 75, 1.5, 0.80, 0.70, 0.10, 0.01, 40))

    def test_both_groups_exist_on_75_seeds_or_there_is_no_picture(self):
        half = [family(seed, then=None) for seed in range(40)] + [family(seed, now=None) for seed in range(40, 75)]
        self.assertTrue(rule(1, half + [family(seed) for seed in range(75, 150)]).met)
        self.assertFalse(rule(1, half + [family(75, now=None)] + [family(seed) for seed in range(76, 150)]).met)

    def test_now_is_one_and_a_half_times_then_and_above_nothing(self):
        self.assertTrue(family(1, then=0.4, now=0.6).differs)
        self.assertTrue(family(1, then=0.2, now=0.3).differs)
        self.assertFalse(family(1, then=0.4, now=0.599).differs)
        self.assertTrue(family(1, then=0.0, now=0.01).differs)
        self.assertFalse(family(1, then=0.0, now=0.0).differs)

    def test_four_in_five_pictured_seeds_differ(self):
        same = [family(seed, then=0.8) for seed in range(20)]
        absent = [family(seed, then=None) for seed in range(200, 250)]
        self.assertTrue(rule(2, same + absent + [family(seed) for seed in range(20, 100)]).met)
        self.assertFalse(rule(2, same + absent + [family(seed) for seed in range(20, 99)]).met)

    def test_the_median_now_of_the_pictured_seeds_is_straight(self):
        other = [family(1, now=0.1), family(2, now=1.0), family(4, then=None, now=0.1)]
        self.assertTrue(rule(3, other + [family(3, now=0.70)]).met)
        self.assertFalse(rule(3, other + [family(3, now=0.699)]).met)

    def pairs(self, higher: int, lower: int, tied: int = 0, gain: float = 0.2) -> ford.Rule:
        count = higher + lower + tied
        base = [0.5 - gain] * higher + [0.7] * lower + [0.5] * tied
        return rule(4, [family(seed, now=0.5) for seed in range(count)],
                    [family(seed, now=base[seed]) for seed in range(count)])

    def test_28_of_40_pairs_are_learned_and_27_are_not(self):
        self.assertTrue(self.pairs(28, 12).met)
        self.assertFalse(self.pairs(27, 13).met)
        self.assertLess(ford.sign_test(28, 40), 0.01)
        self.assertGreater(ford.sign_test(27, 40), 0.01)

    def test_the_sign_test_is_one_sided_and_exact(self):
        self.assertEqual(ford.sign_test(5, 5), 1 / 32)
        self.assertEqual(ford.sign_test(4, 5), 6 / 32)
        self.assertEqual(ford.sign_test(0, 5), 1.0)

    def test_a_control_that_walks_straighter_is_no_proof_of_learning(self):
        worse = self.pairs(0, 40)
        self.assertFalse(worse.met)
        self.assertIn("median gain -0.200; higher on 0 of 40 pairs, 0 ties left out, p = 1.0000", worse.measured)

    def test_fewer_than_40_pairs_are_never_learned(self):
        self.assertTrue(self.pairs(40, 0).met)
        self.assertFalse(self.pairs(39, 0).met)

    def test_ties_are_left_out_of_the_pairs_and_stay_in_the_median(self):
        self.assertFalse(self.pairs(39, 0, 1).met)
        self.assertTrue(self.pairs(40, 0, 39).met)
        tied = self.pairs(40, 0, 41)
        self.assertFalse(tied.met)
        self.assertIn("higher on 40 of 40 pairs, 41 ties left out", tied.measured)

    def test_the_median_gain_is_a_tenth(self):
        self.assertTrue(self.pairs(40, 0, gain=0.1).met)
        self.assertFalse(self.pairs(40, 0, gain=0.099).met)

    def test_pairs_match_by_seed_and_a_seed_without_a_control_now_is_no_pair(self):
        found = [family(1, now=0.9), family(2, now=0.5), family(3, now=0.7), family(4, now=None), family(6, then=None)]
        control = [family(3, now=None), family(2, now=0.4), family(1, now=0.6), family(4), family(5),
                   family(6, now=0.6)]
        for gain, expected in zip(ford.gains(found, control), (0.3, 0.1, 0.2), strict=True):
            self.assertAlmostEqual(gain, expected)

    def test_nothing_observed_meets_no_rule(self):
        self.assertFalse(any(judged.met for judged in ford.judge([family(1, None, None)], [family(1, None, None)])))


class VerdictTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.output = Path(self.temporary.name)

    def tearDown(self):
        self.temporary.cleanup()

    def test_all_four_rules_held_allow_the_picture(self):
        text = ford.verdict([family(seed) for seed in range(150)], [family(seed, now=0.6) for seed in range(150)])
        self.assertEqual(text.count("| met |"), 4)
        self.assertIn("4 of 4 rules met: THEN AND NOW may be drawn.", text)
        self.assertNotIn("without a control run", text)

    def test_one_rule_missed_forbids_the_picture(self):
        text = ford.verdict([family(seed) for seed in range(150)], [family(seed) for seed in range(150)])
        self.assertEqual(text.count("| not met |"), 1)
        self.assertIn("3 of 4 rules met: THEN AND NOW is not drawn.", text)

    def test_a_seed_the_control_lacks_is_named(self):
        text = ford.verdict([family(1), family(2), family(7)], [family(1)])
        self.assertIn("Seeds without a control run, left out of rule 4: 2, 7\n", text)

    def test_the_figures_that_do_not_decide(self):
        made = [ford.Trip(1, 3, 10, directness, True, False) for directness in [0.2] * 5 + [0.5] + [0.9] * 5]
        wide = [ford.Trip(1, 3, 10, 0.5, False, False)]
        text = "\n".join(ford.figures("Run", [
            family(1, 0.1, 0.8, made, made[:3] + wide, died_out=True), family(2, None, 0.6, made[:9])]))
        self.assertIn("median then 0.100, now 0.700; 20 trips on 2 of 2 seeds", text)
        self.assertIn("narrow ford 75%; lines that died out 1 of 2", text)
        self.assertIn("first 5 trips 0.200, its last 5 0.900, over 1 lines with at least 10 trips", text)

    def test_the_tool_reads_both_directories(self):
        run, control = self.output / "run", self.output / "control"
        for seed in (1, 2):
            write_seed(run, seed, [walk(9, 4, 0.8)] * 3, [born(2), born(3), born(4)])
            write_seed(control, seed, [walk(9, 4, 0.5)] * 3, [born(2), born(3), born(4)])
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(ford.main([str(run), "--control", str(control)]), 0)
        self.assertIn("| 2 of 2 seeds |", out.getvalue())
        self.assertIn("median gain +0.300; higher on 2 of 2 pairs", out.getvalue())

    def decide(self, run: Path, control: Path) -> str:
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(ford.main([str(run), "--control", str(control)]), 0)
        return out.getvalue()

    def test_the_least_evidence_that_allows_the_picture_is_read_from_the_runs(self):
        births = [born(2), born(3), born(4)]
        for higher, answer in ((28, "4 of 4 rules met: THEN AND NOW may be drawn."),
                               (27, "3 of 4 rules met: THEN AND NOW is not drawn.")):
            run, control = self.output / f"run-{higher}", self.output / f"control-{higher}"
            for seed in range(1, 151):
                write_seed(run, seed, [walk(9, 4, 0.8)] * 3 if seed <= 75 else [], births)
                straight = 0.5 if seed <= higher else 0.9
                write_seed(control, seed, [walk(20, 6, straight)] * 3 if seed <= 40 else [], births)
            with self.subTest(higher=higher):
                text = self.decide(run, control)
                self.assertIn("| 75 of 150 seeds |", text)
                self.assertIn(f"median gain +0.300; higher on {higher} of 40 pairs, 0 ties left out", text)
                self.assertIn(answer, text)

    def test_runs_without_a_birth_or_a_trip_are_decided_and_not_drawn(self):
        run, control = self.output / "run", self.output / "control"
        write_seed(run, 1, [])
        write_seed(control, 1, [])
        text = self.decide(run, control)
        self.assertIn("0 of 4 rules met: THEN AND NOW is not drawn.", text)
        self.assertIn("0 trips on 0 of 1 seeds", text)

    def test_seeds_without_a_control_are_named_in_the_order_of_their_numbers(self):
        run, control = self.output / "run", self.output / "control"
        for seed in (10, 2, 1, 100):
            write_seed(run, seed, [])
        for seed in (1, 5):
            write_seed(control, seed, [])
        self.assertIn("left out of rule 4: 2, 10, 100\n", self.decide(run, control))

    def test_a_missing_control_or_a_changed_threshold_is_an_error(self):
        run = self.output / "run"
        write_seed(run, 1, [], [])
        error = io.StringIO()
        with redirect_stderr(error):
            self.assertEqual(ford.main([str(run), "--control", str(self.output / "gone")]), 2)
            for option in ("--least", "--factor"):
                with self.assertRaises(SystemExit) as stopped:
                    ford.main([str(run), "--control", str(run), option, "1"])
                self.assertEqual(stopped.exception.code, 2)
        self.assertIn("No observed seeds in", error.getvalue())


class DocumentedCommandTests(unittest.TestCase):
    def test_both_commands_on_the_large_world_run_without_carcasses(self):
        commands = [line for line in (ford.__doc__ or "").splitlines() if "--habitat regions" in line]
        self.assertEqual(len(commands), 2)
        for command in commands:
            self.assertIn("--carcasses off", command)


if __name__ == "__main__":
    unittest.main()
