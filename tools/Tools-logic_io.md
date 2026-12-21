# Logic file access check

The rules of a lab must work everywhere: in a test, in an experiment without a window, in a browser that has no ordinary files. So that part of the code, the *logic*, may not open or change files. It hands out text, and a program around it decides where the text goes. This check reads every pull request and fails when logic starts to do its own file work.

## Table of contents

- [An example](#an-example)
- [Use](#use)
- [What it reads](#what-it-reads)
- [What counts as file access](#what-counts-as-file-access)
- [The allowlist](#the-allowlist)
- [When the check fails](#when-the-check-fails)
- [Changing this tool](#changing-this-tool)
- [Open points](#open-points)

[Lab boundaries](Work-agent-guide#lab-boundaries) · [Saved data](Shared-saved-data) · [Tools](Tools) · [Documentation index](Home)

## An example

Suppose a lab should write a summary at the end of a run. The obvious way fails the check:

```cpp
void write_summary(const World &world, const std::filesystem::path &file) {
    std::ofstream out(file);
    out << world.population() << '\n';
}
```

The better way returns the text and leaves the rest to the caller:

```cpp
std::string summary(const World &world) {
    return std::to_string(world.population()) + "\n";
}
```

Now a test can compare the text directly, without a temporary folder. The program that starts the lab writes it with `kinetra_lab_storage`, which also knows what to do in a browser. Evo's [observed runs](Evo-reference#observed-runs) and i4sim's summary work this way.

## Use

```sh
python3 tools/logic_io/check_logic_io.py                      # is anything new?
python3 tools/logic_io/check_logic_io.py --base origin/main   # also: did the list of exceptions grow?
python3 tools/logic_io/check_logic_io.py --list               # show every file it reads and every line it finds
```

It only reads and takes less than a second. The exit code is 0 when nothing is new, 1 with a message per problem, and 2 when the command was wrong. `--root DIR` reads another checkout.

CI runs it on every pull request, also when nothing has to be built, and the required check `checks` fails with it. The [verification tool](Tools-verify) runs it on your machine.

## What it reads

```mermaid
flowchart LR
    Build["the labs' build files"] -->|"which sources are logic?"| Sources
    Sources -->|"what do they include?"| Headers["Lab's headers"]
    Sources --> Lines["every line, without<br/>comments and texts"]
    Headers --> Lines
    Lines --> Count["found lines per file"]
    Count -->|"must equal"| Allow["the allowlist"]
```

*Takeaway:* the check follows what is really built, not which folder a file lies in.

A lab's logic is a library in the build, `kinetra_<name>_logic`. The script reads its list of sources from `labs/*/CMakeLists.txt` and then follows every `#include` to a header under `labs/`. Kinetra and the standard library are not read.

A list that the script cannot follow, because it contains a variable or names a file that is not there, is an error. Otherwise a source could hide from the check. Sources that are made during the build are skipped.

## What counts as file access

| Rule | Finds | Instead |
| --- | --- | --- |
| `stream` | `ifstream`, `ofstream`, `fstream`, `filebuf` and the include of `<fstream>` | Return or accept text |
| `c_file` | `fopen`, `fwrite`, `fprintf`, `fclose`, `rename` and their relatives | Return or accept text |
| `fs_write` | Creating, copying, renaming or removing through `std::filesystem` | Let the program do it, through `kinetra_lab_storage` |

Looking at names is allowed: `std::filesystem::path`, `exists` and walking through a folder change nothing. A function of another class or namespace that happens to have such a name does not count.

The check does not see everything; a reviewer has to spot [the rest](#open-points).

## The allowlist

Two files did this before the check existed: i4sim's readers for factory floors and scenarios. They stand in [allowlist.txt](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/logic_io/allowlist.txt) until they are rewritten, one line per file and rule:

```text
<path> <rule> <count> <reason>
```

- **The count must be exact.** More lines mean new file access. Fewer mean that somebody cleaned up, and then the count goes down in the same pull request.
- **The list only gets shorter.** With `--base` a new line, or a higher count, fails. There is no way to allow a case for good.

## When the check fails

| Message | Do |
| --- | --- |
| `<path>: N <rule> line(s) in logic, the allowlist has M` | Move the file work to the caller, as in the example above |
| `<path> has N <rule> line(s), not M` | You removed some. Lower the count, or remove the line at 0 |
| `<path> <rule> counts N, and M at <base>` | The list grew. Remove the file access instead |
| `… names <token>, which the check cannot read` | Write the source files of the logic library out in its `CMakeLists.txt` |

## Changing this tool

A new pattern is a `Rule` in `RULES`, with a hint for the message, a test, a row in the table above, and lines in the allowlist for what it finds today. If another kind of library should count as logic, change `LOGIC_TARGET`.

The tests, `kinetra_logic_io_check` (Linux), try each rule on lines it must find and lines it must leave alone, and check that this repository is clean.

```sh
python3 -B -m unittest discover -s tools/logic_io/tests -v
```

## Open points

- The check misses the bare system calls `open` and `write`, `std::remove(path)`, which looks like the algorithm of that name, and a short name for `std::filesystem` that a header gives and another file uses.
- The script and the allowlist still send you to the [agent guide](Work-agent-guide#lab-boundaries) for their format. They could point to this page.
