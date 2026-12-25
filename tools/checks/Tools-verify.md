# Which tests a change needs

You changed three files. Which tests do you have to run? All of them takes long, and guessing misses some. This tool looks at your changes, looks them up in one table, and prints the commands for exactly what they can affect. If you ask, it runs them too.

## Table of contents

- [Use](#use)
- [What it prints](#what-it-prints)
- [How it decides](#how-it-decides)
- [When Kinetra moves along](#when-kinetra-moves-along)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)
- [Open points](#open-points)

[The table](Tools-verify-impact) · [Verification in Lab](Work-agent-guide#verification-in-lab) · [Tools](Tools) · [Documentation index](Home)

## Use

```sh
python3 tools/verify/verify_impact.py                 # what should I run?
python3 tools/verify/verify_impact.py --run           # run it
python3 tools/verify/verify_impact.py --files labs/dotio/src/simulation.cpp   # what if I changed this?
```

| Option | Effect |
| --- | --- |
| `--base REF` | Compare with another branch than `main`; for a branch on top of another, give the one below |
| `--files PATH ...` | Look up these files instead of your changes |
| `--run` | Build and test; it stops at the first build that fails, and exits with 1 when a check failed |
| `--graphics` | With `--run`: also build and run the tests that draw. They are optional, a quick look before CI does them; without this option they are not even compiled |
| `--fuzz` | With `--run`: also build and run the fuzz tests, which need Clang with libFuzzer |
| `--preset NAME` | Another preset for the ordinary tests, such as `release` to get through the long ones faster |
| `--term TEXT` | Look for an old wording that should be gone everywhere; may be repeated |

## What it prints

For each file it names the rows of the table that apply. Then follow the *level* and the commands. There are three levels:

- **Docs**: only text changed. Nothing is built.
- **Targeted**: one part changed. Build and test that part.
- **Full**: more than one part changed, or something that everything rests on. Also wait for CI.

Before the builds and tests come the checks that only read files and take little time. Every change gets those on links, on repeated texts, on comments in code, and on files and streams in a lab's logic. Above the Docs level comes the check that no test [fills in an `Input` by hand](Work-agent-guide-verification#writing-tests), over the same folders as in CI. Run each one as printed: CI stops on it too, and then costs you a round.

Most changes get one `ctest` command per preset, which selects the tests of all matching rows with one pattern. A change that touches many areas can get several commands for the same preset: CTest refuses a pattern with more than 31 groups in parentheses, so the tool splits it there. Run all of them. A test that two of the commands select runs twice, which does no harm.

At the end come two reminders that no table can replace. Search for the words you changed, in Kinetra too, because the same thing may be described elsewhere. And at the Full level read what CI says.

A command marked `# optional` runs only with the option named behind it. With `--run` you get a list at the end of what passed, what failed and what did not run.

## How it decides

```mermaid
flowchart TD
    File["a changed file"] --> Text{"only text?"}
    Text -->|yes| Docs
    Text -->|no| Rows{"in the table?"}
    Rows -->|no| Full
    Rows -->|yes| Level["the highest level<br/>of its rows"]
```

*Takeaway:* a file that nobody thought of gets everything. The tool rather runs too much than too little.

**Which files.** Everything that differs from the point where your branch left `main`, including what you have not committed or added yet. A renamed file counts under both names.

**Only text?** The tool asks the same script that CI asks, [needs_build.sh](Tools-release-zip#does-this-change-need-a-build). So it says "Docs" exactly when CI would skip its build. A file that a row names exactly is looked up in the table all the same.

**The level** of the whole change is the highest of all its files. If rows of two different parts apply, it becomes Full, because then the parts together may fail where each alone works.

## When Kinetra moves along

If your branch also moves Lab to another Kinetra, the tool looks at what changed between the two revisions there. If that is only text, it stays Docs. Otherwise it is Full, and Kinetra's own table says which of Kinetra's tests to run.

Those run in the checkout of Kinetra, not in Lab's build, because Lab does not build them. Changes in the submodule that you have not committed there do not count.

## Changing this tool

| Change | Where |
| --- | --- |
| A new program, test or part | A row in the [table](Tools-verify-impact), in the same commit |
| When a level applies | `classify` in `verify_impact.py`, the table's [reading rules](Tools-verify-impact#reading-the-table) and [Verification in Lab](Work-agent-guide#verification-in-lab) |
| The folders whose tests may not fill in an `Input` | `TEST_INPUT` in `verify_impact.py` and the command in `ci.yml`, in the same commit |
| What counts as only text | `needs_build.sh`, and nothing here |

If you rename one of the four lists in `needs_build.sh`, change `PATTERN_NAMES` too. The tests fail until both agree.

## Tests

`kinetra_verify_impact` (Linux) checks the decisions on made-up changes, and that the test input check covers the same folders as in `ci.yml`. It also checks the table itself:

- **Nothing is forgotten.** Every target the table names must exist, every program and test of Lab must be in it, and in a finished build every test except the soak tests must be reached by some row.
- **A row selects only the test suites it builds.** The commands of a row must pass in a fresh build tree. A suite that is selected but not built fails there, although nothing is wrong with the change.

The second mistake is easy to make, because a row's pattern matches the beginning of a name. `^kinetra_i4sim_control` is meant for i4sim's control tests, but also selects its controller tests, `kinetra_i4sim_controller:`. End the name in the pattern: `^kinetra_i4sim_control[:_]`.

A suite that is not built also has another name. CTest then lists it once, by its target, as `kinetra_evo_control_tests_NOT_BUILT`, so a pattern that ends in `control_` finds it. The check tries both names, reads the suites from the CMake files and needs no build. It covers suites added with `kinetra_add_doctest`; for a plain `add_test`, compare the row's targets with its pattern yourself.

```sh
python3 -B -m unittest discover -s tools/verify/tests -v
```

## Open points

- A file's name does not tell that it holds code for Windows only (`#ifdef _WIN32`), or that the Windows settings of the build changed. Look up the Windows row of the table by hand for those.
