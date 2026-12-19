# Mathematics check

`check_math.py` keeps mathematics out of Lab's applications. Geometry, interpolation, random draws and raster functions exist once, in Kinetra ([Lab's scope](Work-agent-guide#scope)); the script fails a pull request that adds a case to `labs/*/src` or `labs/*/include`. The cases from before the check stand in [allowlist.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/math_check/allowlist.txt), which empties as the [refactor program](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program) moves them to Kinetra.

## Table of contents

- [Use](#use)
- [What counts as mathematics](#what-counts-as-mathematics)
- [The allowlist](#the-allowlist)
- [When the check fails](#when-the-check-fails)
- [Where it runs](#where-it-runs)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)
- [Open points](#open-points)

[Agent rules](Work-agent-guide#scope) · [Kinetra's math](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/math.h) · [Design](https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#the-program)

## Use

```sh
python3 tools/math_check/check_math.py                      # the tree against its allowlist
python3 tools/math_check/check_math.py --base origin/main   # also: the current cases did not grow
python3 tools/math_check/check_math.py --list               # every matching line, and the lines for them
```

| Option | Effect |
| --- | --- |
| `--base REF` | Also compare the `current` lines with the allowlist at commit `REF`: their total per rule may not be larger. A commit without an allowlist is not compared |
| `--list` | Print every matching line as `path:line: rule: source`, then a `current` line per file and rule, and exit 0 |
| `--root DIR` | Read another checkout; the tests use it |

The exit status is 0 when nothing is new, 1 with one message per problem, and 2 on a usage or Git error. The script needs Python 3, and Git only for `--base`; it reads only and takes less than a second.

## What counts as mathematics

The script reads every `.h`, `.hpp`, `.cpp` and `.inl` file under `labs/<name>/src` and `labs/<name>/include`, `labs/shared` included, with comments and string and character literals blanked. Tests are not read: a test that computes its expected value by hand checks the engine independently. A line counts once for each rule whose pattern it holds:

| Rule | A line that holds | Use from Kinetra |
| --- | --- | --- |
| `trig` | A call of `sin`, `cos`, `tan`, `asin`, `acos`, `atan` or `atan2`, from `std::` or C | `unit_vector`, `rotated`, `signed_angle`, `lead_angle` |
| `root` | A call of `sqrt`, `hypot` or `cbrt` | `length`, `distance`, `normalized`, `distance_to_segment` |
| `wrap` | A call of `remainder` or `fmod` | `wrapped_angle`; a position along a loop belongs with `loop_length` |
| `pi` | A literal of π, 2π or π/2, `std::numbers::pi` or `M_PI` | `unit_vector`, `rotated`, `wrapped_angle`, `lerp_angle` |
| `product` | A dot product, squared length or cross product written out over `.x` and `.y` | `dot`, `cross`, `length` |
| `interpolation` | `a + (b - a) * t`, `a * (1 - t) + b * t`, `std::lerp`, `std::midpoint` or `smoothstep` | `lerp`, `lerp_angle` |
| `random` | A `std::…_distribution`, `std::shuffle`, `std::sample`, `rand()`, or a generator's draw reduced by hand (`random() % n`) | `uniform_unit`, `uniform_signed_unit`, `uniform_between`, `uniform_index` |
| `raster` | A call of `floor`, `ceil`, `round`, `lround`, `llround`, `trunc`, `nearbyint` or `rint` | `SpatialGrid` and the navigation grid for a position's cell |

A call qualified with another namespace, such as `kinetra::sin`, and a member call, such as `tile.floor()`, do not count; holding a `std::mt19937` or seeding one from `std::random_device` does not either. The patterns are suspects, not proof: they are regular expressions over one line, so an expression split over two lines can pass, and a line that only rounds a number for a label counts as `raster`. The review judges the first, and an `exception` line records the second.

## The allowlist

[allowlist.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/math_check/allowlist.txt) holds one line per file and rule; `#` starts a comment.

```text
current   <path> <rule> <count>
exception <path> <rule> <count> <reason>
```

- **`current`** is a case from before the check, 2026-12-01. It has no reason: the refactor program moves it to Kinetra, and the line goes in the pull request that does.
- **`exception`** is a case that stays in Lab. Its reason is required, and the review judges it.
- **The count must equal** the number of matching lines in the file. More lines fail as new mathematics; fewer fail as a stale line, so a pull request that removes a case lowers the count or removes the line, and the list cannot keep room for a later case.
- **The `current` lines only shrink.** With `--base`, their total per rule may not be larger than at the base. A case can move to another file with its line, as a class split does; a new case cannot become `current`.

The script compares counts, not line numbers, so editing a file around a case changes nothing. It also cannot tell which line of a file is the new one: on a higher count it prints every matching line of that file and rule.

## When the check fails

| Message | Do |
| --- | --- |
| `<path>: N <rule> line(s), the allowlist has M` | Call the Kinetra function the message names. When Kinetra lacks it, add it there first, by the [boundary rule](https://github.com/SMB-M87/Kinetra/wiki/Work-agent-guide#architecture-boundaries). Only a line that is no mathematics, or that has to stay in Lab, gets an `exception` line with its reason |
| `<path> has N <rule> line(s), not M` | Lower the count in the allowlist, or remove the line at 0 |
| `the current lines of <rule> count N, and M at <base>` | A `current` line was added or raised. Remove the case, or make it an `exception` with its reason |
| A message about the allowlist's form | Fix the line it names |

## Where it runs

CI's `changes` job runs `check_math.py --base <merge base>` on every pull request and on every push to `main`, also on a pull request whose build is skipped; a failure fails the required `checks` job. The script and the allowlist are the pull request's own, so a change to either is part of its diff and its review. Locally, run it after changing an application's sources ([Verification in Lab](Work-agent-guide#verification-in-lab)); the tool's CTest case also runs it on the tree.

## Changing this tool

| Change | Where |
| --- | --- |
| A new suspect pattern | A `Rule` in `RULES` with its hint, a case in the tests, the table above, and the `current` lines for what it finds |
| A case that moved to Kinetra | Lower or remove its line in `allowlist.txt`, in the same pull request |
| Another directory to read | `source_files`, and [What counts as mathematics](#what-counts-as-mathematics) |

## Tests

`tests/test_check_math.py` holds the unit tests: each rule on a line it must find and on lines it must not, comments and literals, the allowlist's form and its errors, new and stale counts in a temporary tree, the comparison with a base in a temporary Git repository, and this tree against its own allowlist. CTest runs them as `kinetra_math_check` on Linux (`ctest --preset dev -R '^kinetra_math_check$'`); directly:

```sh
python3 -B -m unittest discover -s tools/math_check/tests -v
```

## Open points

- The check reads `labs/` only, as the program decided. `tools/capture/src` and `launcher/` hold application code too and are not read.
- The `current` lines of rounding for a label and of step counts from a horizon (`raster` in i4sim and Demo) are not geometry; the lane that reaches them decides whether each becomes an `exception` or a Kinetra function.
