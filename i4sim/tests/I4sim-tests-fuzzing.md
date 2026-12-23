# Fuzzing i4sim's blueprints

Anyone may write a blueprint, and anyone makes mistakes. A broken file should give a clear message and never crash the program. You can think of ten ways to break a file, but a computer can try millions. That is *fuzzing*: a program makes up input, looks whether something goes wrong, and builds on what it finds.

## Table of contents

- [What is tried](#what-is-tried)
- [Running it](#running-it)
- [When it finds something](#when-it-finds-something)

[i4sim's tests](I4sim-tests) · [i4sim](I4sim) · [Documentation index](Home)

## What is tried

`blueprint_fuzz.cpp` hands every invented file to the four functions that read one: `load_blueprint`, `parse_blueprint`, `load_scenario` and `parse_motion_settings`. For bad input each has to end in a `std::runtime_error`. Anything else is a finding: a crash, another kind of exception, reading outside memory, a hang, or using up all memory. Two checkers built into the program, for memory and for undefined behavior, notice what would otherwise go wrong silently.

A floor that can be read is also written and read again. It has to come back equal, and has to open in [the editor](I4sim-editor).

The fuzzer does not start from nothing. It gets the bundled blueprints as examples, and a list with the names of properties and models. Otherwise it would spend its time discovering what JSON looks like.

It only reads files. It never starts a factory from them.

## Running it

```sh
cmake --workflow --preset fuzz
```

This builds the fuzzer and runs it for 20 seconds. It needs Clang; on Ubuntu also the package `libclang-rt-18-dev`. CI does the same on `main`, so run it yourself before you push a change to a loader.

For a longer search, start the program directly:

```sh
mkdir -p fuzz-corpus fuzz-findings
./build-fuzz/kinetra_i4sim_blueprint_fuzz -jobs=4 -workers=4 -max_total_time=1200 -timeout=10 \
    -rss_limit_mb=2048 -max_len=65536 -dict=labs/i4sim/tests/fuzz/blueprint.dict \
    -artifact_prefix=fuzz-findings/ fuzz-corpus labs/i4sim/blueprints
```

It writes useful new input to the first folder you name, so keep that one out of the source tree. `-max_len` is the largest file it tries. The loader accepts up to 8 MiB, and the largest example is about 9 KB.

## When it finds something

The input that went wrong is saved in the folder `fuzz-findings`, with a name that begins with `crash-`, `timeout-`, `oom-` or `leak-`. Give it to the program to see the mistake again:

```sh
./build-fuzz/kinetra_i4sim_blueprint_fuzz fuzz-findings/crash-<hash>
```

A finding is always a mistake in the loader. Fix it there, and add a case to `simulation_tests.cpp` that writes the same input and expects the message. A valid blueprint has to keep loading exactly as before.

One such mistake was a file with a million arrays inside each other. The loader called itself once per level, and the memory for that ran out. The fuzzer does not find this by itself, because its files stay too small; for that you have to give it a large example, or raise `-max_len` and add `-len_control=0`. After the repair, 2.7 million files gave no new finding (2026-12-03).
