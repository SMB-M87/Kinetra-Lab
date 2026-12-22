# Checking that no lab writes its own mathematics

Turning a vector, measuring a distance, drawing a random number: every lab needs these. If each writes its own, there are soon four versions, and a fault that is repaired in one lives on in the others. So such mathematics exists once, in Kinetra. This check reads every pull request and fails when a lab starts to write its own again.

## Table of contents

- [An example](#an-example)
- [Use](#use)
- [What counts as mathematics](#what-counts-as-mathematics)
- [The allowlist](#the-allowlist)
- [When the check fails](#when-the-check-fails)
- [Changing this tool](#changing-this-tool)
- [Open points](#open-points)

[Lab's scope](Work-agent-guide#scope) · [Kinetra's math](https://github.com/SMB-M87/Kinetra/blob/main/include/kinetra/simulation/math.h) · [Tools](Tools) · [Documentation index](Home)

## An example

A lab wants to know how far an enemy is from the player:

```cpp
const float distance = std::sqrt(dx * dx + dy * dy);
```

The check reports a `root` and names what to use instead:

```cpp
const float gap = kinetra::distance(enemy, player);
```

It is shorter, it says what it means, and Kinetra tests it. There is another reason: Kinetra's `sin` and `cos` are made to give the same digits on every platform, which those of the standard library do not promise. Runs that must repeat exactly depend on that.

## Use

```sh
python3 tools/math_check/check_math.py                      # is anything new?
python3 tools/math_check/check_math.py --base origin/main   # also: did the old cases grow?
python3 tools/math_check/check_math.py --list               # show every line it finds
```

It only reads and takes less than a second. The exit code is 0 when nothing is new, 1 with a message per problem, and 2 when the command was wrong. `--root DIR` reads another checkout.

CI runs it on every pull request and on `main`, also when nothing has to be built, and the required check `checks` fails with it.

## What counts as mathematics

| Rule | Finds | Use from Kinetra |
| --- | --- | --- |
| `trig` | `sin`, `cos`, `tan` and their inverses | `unit_vector`, `rotated`, `signed_angle`, `lead_angle` |
| `root` | `sqrt`, `hypot`, `cbrt` | `length`, `distance`, `normalized` |
| `wrap` | `remainder`, `fmod` | `wrapped_angle` |
| `pi` | π, 2π or π/2, written out or by name | The angle functions above |
| `product` | A dot or cross product written out over `.x` and `.y` | `dot`, `cross` |
| `interpolation` | `a + (b - a) * t` and its variants | `lerp`, `lerp_angle` |
| `random` | A distribution or shuffle of the standard library, `rand()`, or `random() % n` | `uniform_unit`, `uniform_between`, `uniform_index` |
| `raster` | `floor`, `ceil`, `round` and their relatives | `SpatialGrid`, or the navigation grid |

A call to Kinetra, such as `kinetra::sin`, does not count, and neither does holding a random generator.

The check reads the source and the headers of every lab, without comments and texts. It does not read tests: a test that works out by hand what it expects is a second opinion on the engine, and should stay independent of it.

It looks at one line at a time, so it raises a suspicion and proves nothing. A formula spread over two lines slips through, and the reviewer has to notice that. A line that rounds a number for a label is found although it is no geometry, and gets an exception.

## The allowlist

[allowlist.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/math_check/allowlist.txt) lists what is there already, one line per file and rule:

```text
current   <path> <rule> <count>
exception <path> <rule> <count> <reason>
```

- **`current`** is old mathematics that still has to move to Kinetra. All `current` lines of a rule together may only get fewer. A case may move to another file when a class is split, but a new one may not be added as `current`.
- **`exception`** is a line that may stay, with the reason. A reviewer judges that reason.

The count must be exact in both. More lines fail as new mathematics. Fewer fail too, so that whoever cleans up also lowers the count and leaves no room for the next case. Only the number counts, not the place, so you can edit the rest of a file freely. For the same reason the script cannot say which line is the new one; it shows all that match in that file.

## When the check fails

| Message | Do |
| --- | --- |
| `<path>: N <rule> line(s), the allowlist has M` | Call the function that the message names. If Kinetra lacks it, add it there first |
| `<path> has N <rule> line(s), not M` | You removed some. Lower the count, or remove the line at 0 |
| `the current lines of <rule> count N, and M at <base>` | A `current` line was added or raised. Remove the case, or make it an `exception` with a reason |

Only a line that is no mathematics, or that really belongs in the lab, gets an exception.

## Changing this tool

A new pattern is a `Rule` in `RULES`, with a hint for the message, a test, a row in the table above, and `current` lines for what it finds today. Which folders are read is in `source_files`.

The tests, `kinetra_math_check` (Linux), try each rule on lines it must find and lines it must leave alone, and check this repository against its own list.

```sh
python3 -B -m unittest discover -s tools/math_check/tests -v
```

## Open points

- Only the labs are read. The launcher and the capture tool hold code of the same kind and are not checked.
- Some `current` lines in i4sim and Demo only round a number for a label or count steps. That is no geometry. Whoever gets to them decides whether each becomes an `exception` or a function in Kinetra.
