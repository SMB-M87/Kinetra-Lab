# Logic file access check

`check_logic_io.py` keeps file access out of the applications' logic. Logic is headless and keeps no saved data: it hands out text, and a composition root or a presentation writes it through `kinetra_lab_storage` ([Lab boundaries](Work-agent-guide#lab-boundaries), [saved data](Shared-saved-data)). The script fails a pull request that adds a file stream, a C file function or a change to the file system to a logic target. The two cases from before the check, i4sim's blueprint and scenario readers, stand in [allowlist.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/logic_io/allowlist.txt) until [issue 492](https://github.com/SMB-M87/Kinetra-Lab/issues/492) turns them into text ([#1226](https://github.com/SMB-M87/Kinetra-Lab/pull/1226), step 1 of the plan in [#1225](https://github.com/SMB-M87/Kinetra-Lab/pull/1225)).

## Table of contents

- [Use](#use)
- [What it reads](#what-it-reads)
- [What counts as file access](#what-counts-as-file-access)
- [The allowlist](#the-allowlist)
- [When the check fails](#when-the-check-fails)
- [Where it runs](#where-it-runs)
- [Changing this tool](#changing-this-tool)
- [Tests](#tests)
- [Open points](#open-points)

[Agent rules](Work-agent-guide#lab-boundaries) · [Saved data](Shared-saved-data) · [Mathematics check](Tools-math_check)

## Use

```sh
python3 tools/logic_io/check_logic_io.py                      # the logic against its allowlist
python3 tools/logic_io/check_logic_io.py --base origin/main   # also: no line added or grown
python3 tools/logic_io/check_logic_io.py --list               # the logic files and every matching line
```

| Option | Effect |
| --- | --- |
| `--base REF` | Also compare the allowlist with the one at commit `REF`: a file and rule not there, or a count above it, fails. A commit without an allowlist is not compared |
| `--list` | Print every file the check reads, then every matching line as `path:line: rule: source`, and exit 0 |
| `--root DIR` | Read another checkout; the tests use it |

The exit status is 0 when nothing is new, 1 with one message per problem, and 2 on a usage or Git error. It needs Python 3, and Git only for `--base`; it reads only and takes less than a second.

## What it reads

```mermaid
flowchart LR
    CMake["labs/*/CMakeLists.txt"] -->|"add_library, target_sources<br/>of kinetra_*_logic"| Sources["the logic's sources"]
    Sources -->|"#include, quoted or angle"| Headers["headers under labs/"]
    Sources --> Scan["each line, without comments and strings"]
    Headers --> Scan
    Scan --> Count["a count per file and rule"]
    Count -->|"equal to"| Allow["allowlist.txt"]
```

*Takeaway:* the check follows the build, not a folder: what a logic target compiles, and every Lab header it reaches, is logic.

- **The targets.** Every `add_library(kinetra_<name>_logic …)` and `target_sources(kinetra_<name>_logic …)` in `labs/*/CMakeLists.txt` names its sources; a source under `${CMAKE_CURRENT_BINARY_DIR}` is generated and skipped. Any other `${…}`, or a name that is no file beside its `CMakeLists.txt`, fails, so a target cannot hide a source from the check.
- **The headers.** It follows each `#include`, quoted or in angle brackets, that resolves under `labs/` (beside the file, then each lab's `include/` and `src/`), so a header-only class of a logic target is read too. Kinetra's headers and the standard library are not.
- **The text.** Comments and string and character literals are blanked with `strip_code` of the [mathematics check](Tools-math_check), so a message that names a file is no access.

## What counts as file access

| Rule | A line that holds | Instead |
| --- | --- | --- |
| `stream` | `fstream`, `ifstream`, `ofstream`, their wide and `basic_` forms or `filebuf`, the include of `<fstream>` among them | Return the text, or take it as a parameter |
| `c_file` | A call of `fopen`, `freopen`, `fwrite`, `fputs`, `fprintf`, `fclose` or `rename` (and `_wfopen`) | Return the text, or take it as a parameter |
| `fs_write` | A call through `std::filesystem` (as `filesystem::`, `fs::` or any other alias of it in the same file) of `create_directory`, `create_directories`, a link, `remove`, `remove_all`, `rename`, `copy`, `copy_file`, `resize_file`, `permissions` or `last_write_time`; or `using namespace std::filesystem` | Let the composition root make it through `kinetra_lab_storage` |

Reading names is no access: `std::filesystem::path`, `exists` and `directory_iterator` stay allowed. A member call (`log.fprintf`) and another namespace's function do not count.

## The allowlist

[allowlist.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/logic_io/allowlist.txt) holds one line per file and rule; `#` starts a comment.

```text
<path> <rule> <count> <reason>
```

- **The reason is required**, and so are a known rule and a positive count; one line per file and rule.
- **The count must equal** the number of matching lines in the file. More fail as new file access; fewer fail as a stale line, so a pull request that removes a case lowers the count or removes the line.
- **The lines only shrink.** With `--base`, a line not at the base, or a count above the base's, fails. There is no kind of line that keeps a case for good: a case is waiting to become text.

Today it holds `labs/i4sim/src/blueprint/blueprint.cpp` and `labs/i4sim/src/blueprint/scenario.cpp`, `stream` 2 each: they read a bundled blueprint or scenario, or one named on the command line.

## When the check fails

| Message | Do |
| --- | --- |
| `<path>: N <rule> line(s) in logic, the allowlist has M` | Hand the text to the caller, or take it in, as [Evo's observatory](Evo-reference#observed-runs) and i4sim's summary do. The message lists every matching line of that file and rule |
| `` `<path>` has N `<rule>` line(s), not M `` | Lower the count in the allowlist, or remove the line at 0 |
| `` `<path>` `<rule>` counts N, and M at <base> `` | A line was added or raised. Remove the access instead |
| `… names <token>, which the check cannot read` | Name the logic target's source files themselves in its `CMakeLists.txt` |
| A message about the allowlist's form | Fix the line it names |

## Where it runs

CI's `changes` job runs `check_logic_io.py --base <merge base>` as the step *No file access in the applications' logic*, beside the mathematics check, on every pull request and push whether or not the build runs; a failure fails the required `checks` job ([continuous integration](Work-ci)). Locally `python3 tools/verify/verify_impact.py` runs it as *logic io* after the comments check ([verification tool](Tools-verify)), and the row `logic-io` of [the impact table](Tools-verify-impact) selects its tests for a change under `tools/logic_io/`. The script and the allowlist are the pull request's own, so a change to either is part of its diff and its review.

## Changing this tool

| Change | Where |
| --- | --- |
| A new pattern | A `Rule` in `RULES` with its hint, a case in the tests, the table above, and the allowlist lines for what it finds |
| A case that became text | Lower or remove its line in `allowlist.txt`, in the same pull request |
| Another kind of logic target | `LOGIC_TARGET`, and [What it reads](#what-it-reads) |

## Tests

`tests/test_check_logic_io.py`: each rule on lines it must find and lines that are no access; only logic targets and the `labs/` headers they include are read, generated sources skipped and unreadable ones failed; new access fails with its line, a stale count fails, an allowlist line needs a known rule, a count and a reason; `--base` from Git refuses a new line; this repository is clean. CTest runs them as `kinetra_logic_io_check` on Linux (`ctest --preset dev -R '^kinetra_logic_io_check$'`); directly:

```sh
python3 -B -m unittest discover -s tools/logic_io/tests -v
```

## Open points

- It does not see POSIX `open` and `write`, `std::remove(path)` (spelled like the algorithm), or an alias of `std::filesystem` declared in one header and used in another file.
- The script and the allowlist link [Lab boundaries](Work-agent-guide#lab-boundaries) for their format, since this page did not exist at the merge; they can point here instead.
