# Continuous integration

Why Lab's GitHub workflows in [.github/workflows](https://github.com/SMB-M87/Kinetra-Lab/tree/main/.github/workflows) are built the way they are. Each section takes one workflow file and gives the reasons behind its triggers, permissions, concurrency groups and steps, and the traps they avoid. What a workflow checks, and which checks a pull request needs, is in [Verification in Lab](Work-agent-guide#verification-in-lab). Read this page before you change a workflow, so that a fix for one run does not bring back a fault that an earlier run found.

## Table of contents

- [Rules for every workflow](#rules-for-every-workflow)
- [ci.yml](#ciyml)
- [after-ci.yml](#after-ciyml)
- [site.yml](#siteyml)
- [release.yml](#releaseyml)
- [tour.yml](#touryml)
- [shorts.yml](#shortsyml)
- [record.yml](#recordyml)
- [labeler.yml](#labeleryml)
- [alert-mirror.yml](#alert-mirroryml)
- [discussion.yml](#discussionyml)
- [prune-branches.yml](#prune-branchesyml)
- [wiki-history.yml](#wiki-historyyml)

[Documentation index](Home) · [Agent rules](Work-agent-guide) · [Windows](Shared-windows) · [CI tools](Tools-ci) · [Release tools](Tools-release)

## Rules for every workflow

Lab follows Kinetra's rules for its workflows ([Kinetra's triggers and tokens](https://github.com/SMB-M87/Kinetra/wiki/Work-automation#triggers-and-tokens), SMB-M87/Kinetra#231, #1107):

- **Least privilege**: a workflow that writes with its own token (`alert-mirror`, `discussion`, `prune-branches`, `wiki-history`) sets `permissions: {}` at the top and grants what it needs on its job, so a job added later starts with no rights. Every other workflow grants only `contents: read` at the top and more per job, as `release.yml` does. A caller of a reusable workflow, such as `after-ci.yml` and `release.yml` calling `site.yml`, grants on the calling job what the callee's jobs need.
- **Pins**: an action from outside GitHub is pinned to a commit SHA with its version after it (`uses: msys2/setup-msys2@<sha> # v2.35.0`), the form Dependabot moves; GitHub's own (`actions/*`, `github/codeql-action`) stay on tags. Kinetra's `check_comments.py` allows that version comment.
- **actionlint** checks every workflow in CI's [changes](#changes) job.

`tools/ci/tests/test_workflow_hardening.py` holds these rules ([CI tools](Tools-ci#tests)).

## ci.yml

[ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/ci.yml) checks every pull request, and `main` after each merge, on Ubuntu 24.04 LTS with the distribution's GCC, CMake and SDL2, and on Windows in MSYS2. A pull request runs the fast gate. A push to `main` and a manual run (`workflow_dispatch`) run everything: the gate plus the sanitizers, the fuzzer, coverage, the soak and slow tests and the standard experiments. A failure that only `main` runs find turns `main` red and is fixed in the next pull request; it does not block the gate. The [watch of `main`](Tools-ci) in [after-ci.yml](#after-ciyml) turns a red run of `main` into one issue.

### Triggers and settings

- Keep the workflow name `CI` and the job name `checks` stable: branch protection requires the status `checks`, and other workflows find CI's runs by its name.
- `push` on `main` fills the compiler cache that pull requests read, and checks the merge commit.
- `concurrency`: a newer push to a pull request or a branch cancels the run before it. On `main` every run has its own group, so each merge commit's run finishes (#915). With one shared group and no cancelling, a third merge would still replace the second's waiting run.
- `CLANG_FORMAT_VERSION`: formatting uses a pinned clang-format from PyPI. Update it in both CI workflows, Lab's and Kinetra's, and `clang_format_version` in Kinetra's `tools/cloud_setup.sh` together. Lab's `tools/cloud_setup.sh` reads the version from this file, with its two-space indent, so keep that line's form.
- `GCOVR_VERSION`: gcovr is pinned like clang-format, so the coverage report reads the same from run to run.
- ccache keeps compiled objects between runs. Every run restores the newest cache of `main`, and only a run on `main` saves one. GitHub shows a pull request's cache to that pull request only, and caches of pull requests would push `main`'s out of the repository's 10 GB.
- Package installation uses Azure's mirror with a bounded fallback to the image's sources; see [Installing Ubuntu's packages](#installing-ubuntus-packages).

### changes

`changes` decides whether a pull request, or a push to `main`, can change the build or the tests. It uses the same decision as the release workflow, [`tools/release/needs_build.sh`](Tools-release). When the answer is no, the jobs `linux`, `windows` and `web` are skipped, only the documentation check runs in this job, and `checks` passes on this job's result.

- Not a build: Lab changed only Markdown, `docs/`, `.agents/` or the issue forms, apart from `README.md`, `docs/media/` and the blueprints, which a test reads or the build copies. A moved Kinetra pointer brings only Markdown, `docs/`, `.agents/`, `.claude/`, `.codex/config.toml`, `.github/` or `tools/`, apart from Kinetra's `README.md` and `docs/media/`, which a test reads.
- Any doubt, such as a failed fetch of Kinetra, means a full run. An early exit leaves `skip_build` empty, which the jobs below read as a full run.
- The docs check (`Documentation links`) checks the links of the pages that stay on `main`. It fetches Lab's `wiki` branch, so links into Lab's wiki resolve against it (with a warning, not a failure, when origin has none), and Kinetra's `wiki` branch through the submodule, which it passes as `--other-pages`. `linux (build)` runs the same step (#1078). The pages of the `wiki` branch have a check of their own there, `docs-check.yml` ([where a page lives](Work-agent-guide#documentation-in-lab)).
- `Workflows pass actionlint`: actionlint 1.7.12, downloaded and checked against its pinned SHA-256 before it runs, with its shellcheck and pyflakes passes off, checks all workflows when the pull request or push changes `.github/workflows/`, or when *Decide* cannot tell. *Decide* writes its `workflows` output right after it finds the merge base, before any of its early exits, so an exit for another reason does not hide a workflow change; no merge base leaves it unset, which runs actionlint (#1107).
- A failure of this job (its docs check, a broken decision or a broken script) fails `checks` too, and the full run still runs to show the build.
- `fetch-depth: 0`: the decision needs commits and trees, not the contents of old files such as the tour videos that were once in `docs/media`.
- `Name the commit under test`: the commit comes from the checkout, not from the event. On a pull request the checkout is GitHub's merge commit, whose first parent (`HEAD^1`) is the base and whose second parent (`HEAD^2`) is the pull request's head; on a push or a manual run it is the commit itself. Nothing outside the checkout is fetched by a name the pull request controls, so no step runs code that a run with the default branch's cache scope did not check out itself (CodeQL `actions/cache-poisoning/poisonable-step`, #812).
- `BASE`: on a push to `main` it is `github.event.before`, the commit before the push.
- `git diff --no-renames`, as in `needs_build.sh`: a rename lists both its old and its new path.
- A pointer-only pull request merges without review. A pull request that only moves the pointer to a commit off Kinetra `main` is not one: a Lab pull request that follows a Kinetra pull request in review can hold only the pointer, so it builds in full, with a warning, and merges after Kinetra ([Git with the engine submodule](Work-agent-guide#git-with-the-engine-submodule)).
- The base branch's tip decides: the step copies `needs_build.sh` from it to `$RUNNER_TEMP` and runs that copy. It is merged and the newest, so a pull request cannot skip its own build with a changed script, and an older branch does not keep its fork point's filter.
- A pull request that changes `needs_build.sh` must make its own copy decide to build, since the script is not documentation. Otherwise a broken copy would decide every pull request after the merge.
- `No new mathematics in the applications`: new mathematics in an application fails here; it belongs in Kinetra ([math check](Tools-math_check)). The script and the allowlist are the pull request's own, and the allowlist's `current` lines may not count more than at the merge base. The step runs whether or not the decision succeeded, on every pull request and push: it needs no build and no submodule.
- `No file access in the applications' logic`: Lab's `check_logic_io.py --base <merge base>` ([logic file access check](Tools-logic_io)): a file stream, C file function or file system change new to a `kinetra_*_logic` target fails here. Like the mathematics check, the script and the allowlist are the pull request's own, no allowlist line may be added or grow against the merge base, and the step runs whether or not the decision succeeded ([#1226](https://github.com/SMB-M87/Kinetra-Lab/pull/1226)).
- `Explain cards are current`: the explain cards compiled into Demo, i4sim, Dotio and Evo come from the card blocks of `labs/<lab>/docs/cards.md`, through Kinetra's `tools/make_cards.py`. A card change that leaves the generated header stale fails here, whether or not the build runs.
- `No comments in own source`: Kinetra's `check_comments.py --root .` over the whole tree, on every run that is not cancelled, so a docs-only pull request is gated too; its exceptions live in that script ([rule](Work-agent-guide#documentation-in-lab)). It needs no build, only the submodule, which it initialises itself.

### linux

`linux` builds and checks on Ubuntu as parallel entries of one matrix that share the package installation; each entry has its own compiler cache, and `checks` requires every entry that runs. A pull request runs `build` and `clang-tidy`; a push to `main` and a manual run run all five.

- `build`: formatting, documentation links, the test-input rule, the `headless` preset and the `ci` preset (every application, the graphics tests and the smoke runs), and their tests without the soak and slow ones. On `main` and by hand it adds those (`ci-slow`).
- `sanitizers`: the `asan` preset, AddressSanitizer and UndefinedBehaviorSanitizer over the headless code and every test of it but the soak runs.
- `fuzz`: the `fuzz` preset, Clang's libFuzzer on i4sim's blueprint loaders for 20 seconds from the catalog, so a loader that crashes on a blueprint fails here.
- `coverage`: the `coverage` preset's logic suites, with gcovr's line and branch coverage of Lab's own code in the run's summary and as an artifact, which [site.yml](#siteyml) publishes at `/coverage/` for `main` ([coverage](Tools-coverage)). It reports; it sets no minimum.
- `clang-tidy`: `.clang-tidy`'s checks on the C++ files the pull request changes ([tidy](Tools-tidy)); any finding fails. The findings also go to the Security and quality tab as SARIF, category `clang-tidy`, next to CodeQL's, so they keep a history and can be dismissed with a reason. The upload is why the job has `security-events: write`.

Settings and steps:

- `fail-fast: false`: one entry's failure must not cancel the others, which may show another fault.
- `CMAKE_C_COMPILER_LAUNCHER: ccache`: CMake takes the launcher, like the compilers, only on the first configure of each build directory, so it is set in the environment and every preset compiles through ccache. ccache recognizes a compiler by its content, since a fresh install can give it another time stamp.
- The package set is the one of the README's quick start, which `tools/cloud_setup.sh` installs in a cloud session too, plus `git` for the checkout and the submodule. Each entry adds its own packages from the matrix: SDL2 and OpenGL for a build with the applications, `venv` for clang-format and gcovr, Clang for the fuzzer and clang-tidy. `python3-yaml` is for `check_docs.py`'s parse of the issue forms and for the workflow tests in `tools/ci`, which ctest runs wherever Python is installed; without PyYAML they fail in CI (#1026).
- `command -v gcc cmake ctest ninja` pipes into `sed`, not `head`: `sed` reads all of its input, while with `head` the writer can die of SIGPIPE, and the step shell's `pipefail` turns that into a failure (exit code 141).
- `fetch-depth` is `'0'` for `clang-tidy`, which compares the pull request with its merge base, and 1 otherwise. The `'0'` is a string, because the number 0 is false in an expression and would fall through to 1.
- `Point ccache at the cache` computes the container's path of the workspace, which the `github.workspace` context does not give.
- The clang-format venv is made with `--system-site-packages`, and its `bin/` goes on `PATH`: later steps run this venv's `python3`, which still sees `python3-yaml` for `check_docs.py`.
- `Tests and the capture tool take their input from a SyntheticInput`: Kinetra's [rule for tests](https://github.com/SMB-M87/Kinetra/wiki/Tools-testing#rules-for-tests), every `Input` comes from a `kinetra::SyntheticInput`.
- `Folder for a failed test's evidence`: a failed test writes its log ring, seed and run log into `$KINETRA_ARTIFACTS/<test>/`, and each smoke run that starts a program directly writes its log into `kinetra_smoke.<name>/` there (Kinetra's `docs/workbench.md`). The last step keeps the folder when the job fails. It is set before the first configure, which reads it for the smoke runs.
- `Soak and slow tests (main and manual runs only)`: these are the tests the gate leaves out. Slow tests take tens of seconds each even in Release. Tests labelled `release-shot` check a choice of scene, not code, and run only in the release shoot (`tools/capture/releases`), never in CI.
- The sanitizer step runs four tests at once on the runner's four processors and leaves out the soak runs: they repeat code that shorter tests cover and would take most of an hour under the sanitizers.
- The coverage step's time limit: on 2026-12-05, 816 tests took 1.5 minutes to build from the cache and 708 s of tests, 13.3 minutes together. On 2026-12-06 a host that ran each test 1.7 times as slowly had 12 of 848 tests left after 15 minutes, with more than four to go. The limit leaves room for such a host and fails a stuck one long before the job's 45 minutes. Raised to 30 minutes (#569), the step crept up to it again: on 2026-12-20 a slow runner was cut off with 1496 of 1497 tests done (#1132). Since #1143 the limit stays, the preset leaves out the gates and Evo's suites, which add almost nothing to the report, and the step ends with `step_budget.py`, which writes its margin into the summary and warns above 75 % of the limit ([the step's margin](Tools-coverage#the-steps-margin)). `pipefail` keeps a failing ctest a failure through its `tee`.
- `Coverage report (gcovr)`: its title names the branch and the commit, since `site.yml` publishes `main`'s report at `/coverage/`.
- `Upload the coverage report`: `site.yml` takes `main`'s newest report for every deploy of the site, so `main`'s is kept 90 days; a quiet month must not leave the site without one.
- clang-tidy's `BASE`: a manual run has neither a pull request's base nor a push's `before`, so it takes the merge base with the default branch.
- `Upload the clang-tidy findings to code scanning` runs also after a finding failed the step before, because those are the findings to show. Every upload of the category replaces the previous one of its branch, so on a pull request a finding fixed in the next push is closed; on `main` each upload holds only the push's changed files, which the gate keeps clean. A fork's pull request gets a read-only token and skips the upload.

#### Installing Ubuntu's packages

- `timeout-minutes: 15`: the install takes about half a minute from the mirror. `archive.ubuntu.com`, the image's source, once served a run so slowly that the step was still downloading after an hour.
- Canonical's mirror inside Azure, where the runners run, serves the same archive. The copy of the image's sources is kept outside `sources.list.d`, where apt would complain about its extension.
- The step checks that the image's `URIs:` lines are the ones the pattern expects; one it misses, say a later image's `https://`, would otherwise go unnoticed.
- The mirror gets 90 seconds of the step's 15 minutes to deliver the indexes and the packages, which took about ten seconds in the runs measured on 2026-11-26. A stalled download then costs two minutes, not five and a half. Without the bound, a mirror that does not answer would spend the 15 minutes on apt's timeouts and retries, and the fallback would never start.
- `timeout` bounds only `apt-get update` and `--download-only`, which run no dpkg. The install from the downloaded packages has no budget, because a killed `apt-get install` can leave dpkg half-configured.
- `timeout` runs a program, not a shell function: hence `bash -c` and the exported `packages` list.
- `apt-get update` succeeds when an index fails to download. `Error-Mode=any` makes the mirror's update fail then, so a run never installs from a partial package list.

### bench

`bench` measures the [experiment history](Tools-bench-history) of the Pages site (#531). On a push to `main`, and by hand, it runs each lab's standard experiment in a Release build and turns them into one point, the artifact `bench-point`. [after-ci.yml](#after-ciyml) appends it to the branch `bench-data` when the run completes; only a run of a push to `main` in this repository delivers. A docs-only push changes no result and gets no point.

- The job reports and never gates: it is not in `checks`, and `continue-on-error` keeps a failed or slow measurement from turning `main` red. On 2026-12-11, on four cores, the three experiments took about 3.5 minutes.
- The checkout takes the commit alone: `record_point.py` reads its date.
- `Run the standard experiments` runs every experiment that `tools/bench/history/charts.json` charts, so the two never part.

### checks

`checks` is the required status. It passes when `changes`, `linux`, both `windows` entries and `web` passed, or when `changes` decided that the pull request cannot change the build and ran the docs check itself. Any other outcome fails it: a failed `changes` job, or a failed or cancelled `linux`, `windows` or `web` run. GitHub reports a matrix job as failed when any of its entries failed, so the `windows` result needs both UCRT64 and CLANG64.

- `if: always()`, not `!cancelled()`: GitHub counts a skipped required job as passed, so on a cancelled run this job must still run, and fail.

### windows

`windows` builds and tests on Windows once per MSYS2 toolchain, UCRT64 (GCC, libstdc++) and CLANG64 (Clang, libc++), on every run that builds, pull requests included (#1000). Why both run on every pull request, and what the `windows-native` workflow preset runs, is in [Windows: continuous integration](Shared-windows#continuous-integration).

- `timeout-minutes: 45`: the gate's run takes about five minutes, `main`'s about seven (medians of 2026-12-06 to 2026-12-11, #504). The limit leaves room for both setup attempts of 10 minutes and the build.
- `fail-fast: false`: one toolchain's failure must not cancel the other's run, which may show another fault.
- `PACKAGE_PREFIX`, `CC` and `CXX` are chosen from the entry's `msystem`, so the matrix stays a plain list. CMake takes the compilers from `CC` and `CXX` only on the first configure of a build directory.
- `MSYS2`: about a minute. It updates MSYS2 and installs from MSYS2's mirrors, which can stall like any download; on 2026-12-11 four runs failed so (#504). Package names carry the environment's prefix, so each entry installs its own toolchain's builds. `zlib` is named so that `kinetra_capture` is never skipped; Mesa supplies the software OpenGL.
- `MSYS2 again after a stalled mirror`: a failed setup is tried once more. Keep the two steps' inputs the same, the pinned commit of `setup-msys2` included, apart from the retry's location. The first try leaves its half-done install in `$RUNNER_TEMP/msys64`, and `setup-msys2` refuses to install where one exists, so the retry installs next to it in a folder of its own, and the `msys2` shell then runs the retry's install (#957).
- `Point ccache at the cache` and `Folder for a failed test's evidence` write Windows paths with forward slashes: ccache and the test suites are native Windows programs here.
- `Mesa's software OpenGL beside the executables`: Windows loads `opengl32.dll` from the executable's directory before `System32`, whose own has no OpenGL 3.3. Every test executable and application is written to the build directory, so one copy there serves all.

### web

`web` builds the launcher's web page (#483) with Emscripten (the `web` preset), packages it as the site GitHub Pages serves (`tools/release/package_web.sh`), and runs it in headless Chromium for the launcher and each lab, with the manifest, the service worker and an offline reload (`tools/web/web_smoke.mjs`), and the storage check (`tools/web/web_store.mjs`). It runs when `linux` and `windows` do, and `checks` requires it ([web tools](Tools-web)).

- Keep the SDK steps the same as the `web` job of [release.yml](#releaseyml).
- `EMSDK_VERSION` follows Kinetra's pinned version in its `ci.yml`: a new SDK changes code generation and size.
- `Restore the Emscripten SDK`: the SDK with its built SDL2 port is saved once per version, after the first build, and also when a later step fails.

## after-ci.yml

[after-ci.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/after-ci.yml) runs when CI's run of a push to `main` completed (#531). It first appends that run's experiment point to the branch `bench-data`, then publishes the Pages site through [site.yml](#siteyml), which brings the run's coverage report and the point just appended. Only a run of a push to `main` in this repository starts it: a pull request's or a fork's run never reaches the branch or the site. See the [experiment history](Tools-bench-history) and the [progress page](Tools-progress).

- `bench-data` is the only job in Lab's workflows that writes the experiment history, and the only one here with `contents: write`. It lives here, not in `site.yml`, because `release.yml` calls `site.yml` with `contents: read`, and GitHub refuses a called workflow whose jobs ask for more than the caller grants, whatever their `if`.
- It appends whether Pages is on or not, so the history starts at the merge.
- The point is data from another job: only the one named artifact is downloaded, into a new, empty folder, and only its one JSON file is read. `append_point.py` from `main` checks every field and writes the line anew; nothing from the artifact runs.
- The first point makes the branch with `git worktree add --orphan`: a branch that shares no history with `main`. Should the branch exist after all, the push is refused and the next attempt fetches it.
- Two runs that append at once each retry on a refused push, with the other's point fetched. There is no concurrency group on purpose: a newer run would replace a waiting one and so lose a point.
- `newest` runs [pages_gate.py](https://github.com/SMB-M87/Kinetra-Lab/blob/main/tools/ci/pages_gate.py) and lets the site publish only for the first attempt of the CI run whose commit is `main`'s head when the job starts (#1039). A run that completes after `main` moved on gives way to the newer commit's run, which publishes after its own CI; a rerun publishes nothing, since the first attempt already did. When `main`'s head cannot be read, the job fails and nothing publishes: a missed publication is repaired by the next merge or by hand, a double one cannot be undone.
- `site` runs only when `newest` says `publish`, also when `bench-data` failed or found no point, so the coverage report still comes. It has `actions: read` because `site.yml` reads `main`'s coverage report from CI's artifacts.
- `windows-watch` (#504, every job since SMB-M87/Kinetra#429) turns a red run of `main` into one issue, "CI red on main", and closes it at the next green one. It catches a break of `main` that the pull requests' runs did not show, such as one only the sanitizers, the fuzzer, coverage or the soak tests find, or a compiler MSYS2 updated after the last pull request ([watch](Tools-ci)).
  - `permissions`: its only write is issues; it reads the run's jobs, `main`'s earlier runs and the range of commits between them through the API, and runs the script from `main`, nothing from the run.
  - `concurrency`: one at a time, none replaced. Two runs at once could each open an issue, and a waiting run that a newer one replaced would skip a decision.

## site.yml

[site.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/site.yml) publishes the whole GitHub Pages site: the web build of `main`'s newest merge at the root (#1013), the progress page at `/progress/` (#503), `main`'s coverage report at `/coverage/` (#530) and the experiment history at `/bench/` (#531). Pages holds one site and every deploy replaces all of it, so this is the only workflow that deploys. See the [progress page](Tools-progress) and [the web page](Tools-release#the-web-page).

- When: from [after-ci.yml](#after-ciyml) when CI's run of `main`'s newest merge completes, about 20 minutes after the merge, which brings its web build, its coverage report and its experiment point; it then checks out that run's commit and takes the web build only from it or an earlier commit (#1039); and from [release.yml](#releaseyml) after a version attached its web zip, which brings the version's notes into the progress page; and by hand. Not on the push itself: a merge publishes once, after its CI run (#1001).
- From CI, only a run of a push to `main` in this repository passes the `if`: a pull request's or a fork's run never starts a deploy.
- The workflow needs no write access to the repository: `release.yml` calls it with `contents: read`, and GitHub refuses a called workflow whose jobs ask for more than the caller grants. The one job that writes, `bench-data`, lives in `after-ci.yml`. `actions: read` is for CI's artifacts.
- Nothing deploys until the user switched Pages on with the source "GitHub Actions". Before that, the run gives a notice, builds nothing and stays green. The question is asked in a job of its own, so that no run before the switch makes the `github-pages` environment. A 404 from the Pages API means Pages is off.
- `concurrency` group `pages`: picking the game, building the page and deploying are one job, so a run that picked an older game can never deploy after a newer one. A waiting run is replaced by a newer one, which picks the game again.
- The page is built from `main`, also when a version's run calls this workflow. The checkout takes the whole history and the tags of Lab and of the Kinetra submodule, but only the blobs of `main`'s tree: the page lists the merges since the last version tag and the clips by their last change.
- `Unpack main's newest web build`: the game is the `kinetra-lab-web` artifact of CI's newest green run of a push to `main` in this repository, never a pull request's or a fork's. It is kept 14 days, and a docs-only push builds none, so an older merge's stays. The artifact is data: unzipped into a folder of its own, nothing in it runs, and `main_page.py` from `main` checks the run's commit and time before it stamps them into the page. A build that fails to download or stamp is cleared and the next older run is tried. Without any, the newest release's `Kinetra-Lab-web.zip` stands in, which never expires, so the site never freezes; without that either, the run deploys nothing and the published site stays online. A version keeps its own page as `Kinetra-Lab-web.zip` on its release (the user's decision of 2026-12-18, #1013).
- `Unpack main's coverage report`: only CI's runs of a push to `main` in this repository, newest first; the first with an unexpired report. It is data, unzipped into `site/coverage/`, and nothing in it runs. Any failure here, a lookup or the download, warns and publishes the site without `/coverage/`, and the progress page does not link it: the game and the progress page matter more.
- `Build the experiment history page`: the branch `bench-data` holds only what `append_point.py` checked; without the branch, no `/bench/` and no link to it.
- `upload-pages-artifact` names its artifact per attempt: `deploy-pages` lists every artifact of the run by name and refuses two, so with one name a re-run always failed on the first attempt's artifact (#957).
- `Publish the site` is tried twice. `deploy-pages` lists the run's artifacts once, without retrying, about half a second after the upload finalized, and the list can lag behind: on 2026-12-16 it found none in about half the day's runs, at v4 and v5 alike (#957). It fails in that lookup before it makes a deployment, so the second try starts clean; a failure of the second try fails the job.

## release.yml

[release.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/release.yml) builds the ready-to-run Windows zip (launcher, applications, `SDL2.dll`, i4sim blueprints, licenses) and the web page, and publishes them with a version, so trying Kinetra-Lab needs no compiler. How a version is made, its text and its previews are in the [release tools](Tools-release); the cross build is in [Windows](Shared-windows).

- A tag `v*` publishes the zip in the version's release, with its text and its discussion. Nothing else publishes: a release is a version (the user's decision of 2026-12-05; before it, every push to `main` refreshed a pre-release `main-build`). A tag whose patch number is not 0 is a [preview](Tools-release#previews), published as a pre-release (2026-12-09). The version's videos go to a draft instead ([tour.yml](#touryml), [shorts.yml](#shortsyml)).
- A push to `main` only proves that the zip still builds, so that a version's tag is not the first to find out. `workflow_dispatch` builds the chosen branch and keeps the zip as an artifact; run on a tag `v*`, it publishes that version's zip again. Its input `tag` builds and publishes the web page of that tag, for a version whose own workflow had no web job yet; the tag must contain the web build (#483).
- Ubuntu 24.04 cross-builds the zip with MinGW-w64 (the `windows` preset), links the GCC runtime statically and checks that the executables need only `SDL2.dll` and Windows system DLLs. CI already tests the applications, on Windows too.
- `concurrency`: the runs of one tag wait for each other, because they write the same release. A run for a branch publishes nothing and stands alone, by its commit: a run that waited behind another would be dropped when a third arrives, and its push would never be built.
- `changes`: only on a push to `main`, with `needs_build.sh` as in [CI's changes](#changes), comparing the pushed commit with `main` before the push; `fetch-depth: 0` for the same reason. Any doubt builds.
- `package`'s `if: !cancelled() && (needs.changes.result != 'success' || ...)`: `changes` is skipped for a tag or `workflow_dispatch`, and that, or a failed decision, builds. The package runs unless `changes` succeeded and said `false`.
- `package`'s `timeout-minutes: 30`: a run takes about two minutes; the limit leaves room for an install step that runs out its 15 minutes and for a slow runner. The install uses the same Azure mirror and bound as [CI](#installing-ubuntus-packages): only the index update and the downloads are bounded, so the fallback has time to run and dpkg can finish.
- `permissions` and `Attest the zip's build provenance`: every zip, a branch's too, gets a build provenance attestation, a signed statement in the public Sigstore log of the commit and the run that built it ([check a download](Tools-release#check-a-download)). So a run's artifact can be checked as a version's can: `gh attestation verify <zip> --repo SMB-M87/Kinetra-Lab`.
- `web`: as CI's [web](#web) job, on the triggers of the zip; keep the SDK steps the same as there. The site is zipped and kept as an artifact; only a version attaches it to its release.
- `web-asset`: the version's web page as the release asset `Kinetra-Lab-web.zip`, which anyone can download and serve. A tag attaches it once `publish` made the release; `workflow_dispatch`'s input `tag` attaches it to that version's release, which must exist.
- `site`: every version publishes the site again, previews too, so that the progress page counts from the new tag. Pages holds one site, and `site.yml` is the only workflow that deploys it. `actions: read` is for CI's coverage artifact.
- `publish`: only a version publishes; for a branch the zip stays an artifact of the run. Its `if` is explicit, because the default `success()` also looks at `changes`, which is skipped for a tag.
- `publish`'s `concurrency`: one run of a tag at a time, so that only one of them opens the version's discussion.
- `publish` checks out only what writes the release's text: the script and the versions' pages.
- A text written after the tag is read from `main`, so that `workflow_dispatch` on the tag publishes it ([making a version](Tools-release#making-a-version)). A failed call (no page on `main`, or a refusal) leaves no text behind. Without the version's own text the release gets GitHub's list of pull requests, grouped by label ([release notes](Tools-release#release-notes)).
- A release that already exists was made by an earlier run of this tag, by `tour.yml` before v0.3.0, or by hand on GitHub's page. It gets the version's zip, title and text; GitHub's list replaces only an empty text, so a text written by hand stays. A patch number other than 0 makes a pre-release, never the latest official version.
- The version's discussion uses Kinetra's tool at the commit the tag records. It warns and exits 0 whatever goes wrong, and the step may fail besides, so no release waits for its discussion. A text too long for a discussion is replaced by the text without the list of pull requests, and a link to the release.

## tour.yml

[tour.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/tour.yml), the *Tour* workflow, renders the version's video with its voice, title and description, and attaches them to the version's draft release "Video vX.Y.Z", beside its shorts. The user downloads the video from there and uploads it to YouTube by hand; the public release holds only the zip and the text. The video's sources are in `tools/capture/releases/<version>/`; `capture_tour.sh` takes them for `v0.2.0` only and, for any other version, still renders the old general tour, which [#1005](https://github.com/SMB-M87/Kinetra-Lab/issues/1005) removes along with the workflow's name. See [versions](Tools-release#versions) and [the capture tool](Tools-capture).

- `workflow_dispatch` renders the chosen branch into the draft of its `version` input: the preview to watch and approve before the tag ("Video preview" without one). For a version whose published release already holds its video, such as v0.2.0, it copies that video into the draft instead: a released version keeps the video that was approved.
- A tag `v*` keeps the draft's video when it was rendered from the tagged commit, so the version gets the approved video; otherwise it renders the tagged commit. The draft is the version's own, so its texts name this version. Any doubt renders.
- A preview tag (patch number not 0) gets no video, as `release.yml` tells previews apart; the run says so.
- The draft is never published: a draft is seen only by people with push access, and its tag is not created until it is published.
- `concurrency`: a newer render of the same branch or tag replaces the one still running. The job that writes the draft shares a group with [shorts.yml](#shortsyml), which writes the same draft: one at a time.
- `source` decides whether to render. Listing drafts needs write access; nothing in that job runs the code.
- `timeout-minutes: 120`: a render plays the video's scenes offscreen with software OpenGL; with the build and the voice a run takes some forty minutes. Two renders of one commit give the same frames.
- The fonts are for the motion graphics of a version's video (`tools/capture/releases`); ccache is installed because the `graphics` preset compiles through it.
- The draft job checks out only what writes the draft and its text: the scripts and the versions' pages. A run by hand for a version also writes the text the release will get, to read with the video before the tag.
- `Remove the public pre-release tour-preview`: the versions before v0.3.0 waited for approval in a public pre-release; the draft took its place, and the first run by hand removes it. A release deleted on GitHub's page leaves its tag, so the tag goes as well.

## shorts.yml

[shorts.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/shorts.yml) renders a version's vertical shorts (`tools/capture/shorts/<version>/`) and attaches them to the version's draft release "Video vX.Y.Z", beside the version's video. The user downloads them on a phone and posts them by hand. See [shorts](Tools-capture-shorts).

- `workflow_dispatch` renders the chosen version's shorts from the chosen branch; the input `shorts` names them ("01", "01 02 05" or "all"). Run it while a version is prepared, to watch the shorts before the tag.
- A tag `v*` renders all of that version's shorts from the tagged commit, so the draft holds the shorts of what was released. A version without a folder of shorts gets none, and so does a preview tag, as in `tour.yml`.
- Each short renders in a job of its own, side by side; one takes some fifteen minutes after the build, and `timeout-minutes: 90` leaves room.
- The attach job runs with `!cancelled()`, so the shorts that rendered are attached even when another failed.
- `concurrency`: `tour.yml` writes the same draft, so one at a time.
- A run replaces the files of the shorts it rendered and the shorts' section of the text, the posting schedule; every render writes that section the same, for all the shorts. The video's files and section, and the files of shorts it did not render, stay.

## record.yml

[record.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/record.yml) checks that a pull request carries a complete record before it merges (#829): the description has its required sections, and agent commits link their session (a warning only). Kinetra's `tools/check_record.py`, at the commit Lab records, does the checking, so both repositories hold one rule. Run it locally with `python3 -B external/Kinetra/tools/check_record.py --body FILE --range origin/main..HEAD`.

- A workflow of its own, not a job in `ci.yml`: it also runs when the description is edited, which must not restart the build.
- Not a required check, but `merge_pr.py` refuses to merge while it is red. Dependabot's pull requests and those of the pointer and wiki-history automation (`chore/kinetra-pointer`, `chore/wiki-history`) pass as skipped.
- The checkout has the full history, so the commits between the base and the head can be read, and the submodule for the script.
- The description comes from the event payload, never through an expression or a shell, so its text cannot run as code.

## labeler.yml

[labeler.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/labeler.yml) gives every pull request its labels from the paths it changes and its branch's type, by the rules in `.github/labeler.yml`, so that a version's generated release notes and the board group the pull requests by area ([release notes](Tools-release#release-notes)).

- `pull_request`, not the `pull_request_target` that `actions/labeler` suggests: on this repository every `pull_request_target` run ended as `startup_failure` before a job started, while the same job on `pull_request` labels (#967).
- The pull requests come from branches of this repository, so the job's token may label them. A fork's pull request gets a read-only token and its run fails without labels, which blocks nothing: it is no required check.
- The rules are read from the pull request's merge commit, so a change to the rules labels its own pull request.

## alert-mirror.yml

[alert-mirror.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/alert-mirror.yml) mirrors code-scanning alerts into issues (SMB-M87/Kinetra#227). Agent sessions get 403 on the alerts API, so Kinetra's `tools/alert_mirror.py` keeps one issue per open alert on `main`, with the labels `area:ci` and `next` and the milestone of the version in the making, and closes it when the alert is fixed or dismissed. It never dismisses an alert: that stays with the user. Alerts in vendored code (`third_party/`) and in `external/Kinetra/` are left out, since Kinetra scans and mirrors its own. See Kinetra's [GitHub page](https://github.com/SMB-M87/Kinetra/wiki/Work-github).

- CodeQL runs through GitHub's default setup, a workflow GitHub keeps itself named "CodeQL", so this one starts when a run of it on `main` completes.
- Every run syncs all alerts of `main`, so the daily run also catches an analysis that did not start it. A pull request that changes this workflow runs it as a dry run.
- `concurrency`: runs wait for each other, so two of them never open an issue for the same alert.
- `permissions`: none at the top; the `mirror` job reads contents and code-scanning alerts and writes issues ([least privilege](#rules-for-every-workflow)).

## discussion.yml

[discussion.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/discussion.yml) writes in Lab's Discussions for an agent: an agent's cloud session reads discussions but cannot write them, and may start this workflow. Kinetra's `tools/discussion.py`, at the commit Lab records, posts with the workflow's own token, so a post appears as `github-actions[bot]` and never under a person's name. The run's log and summary name who started it and link the post ([discussion.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#discussionpy)).

- Start it from a session with the text in a file: `gh api -X POST repos/<owner>/<repo>/actions/workflows/discussion.yml/dispatches -f ref=main -f inputs[action]=comment -f inputs[target]=v0.2.0 -F inputs[text]=@review.md`.
- Kinetra has the same file; keep the two the same, apart from where the tool comes from.
- `permissions`: none at the top; the `post` job reads contents and writes discussions ([least privilege](#rules-for-every-workflow)).
- `Post`: the inputs reach the tool as environment variables and a file, never as part of a command, so a text cannot run as code.

## prune-branches.yml

[prune-branches.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/prune-branches.yml) prunes branches that hold no commits of their own (SMB-M87/Kinetra#443). A branch disappears when its pull request merges; one pushed without commits and never given a pull request stays, and agent sessions cannot delete it, because their proxy refuses a branch delete. Kinetra's `tools/prune_branches.py`, at the commit Lab records, deletes a branch only when it is not the default branch and not protected, no open pull request has it as head or base, it is 0 commits ahead of the default branch, and its head commit is older than 7 days.

- Weekly, and by hand with `dry_run`, true by default.
- A pull request that changes this workflow or moves the `external/Kinetra` pointer runs it as a dry run, so a new version of the script is tried in Lab before its weekly run.
- `permissions`: none at the top; on the `prune` job, `contents: write` deletes a branch and `pull-requests: read` lists the open pull requests whose heads and bases are kept.

## wiki-history.yml

[wiki-history.yml](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/wiki-history.yml) keeps Lab's wiki current. Kinetra's `tools/wiki_history.sh` copies the designs with status implemented or abandoned, and the pages in `docs/wiki/`, to the wiki, publishes the pages of the `wiki` branch and the rest of `main`'s documentation there (`tools/wiki_publish.py`), and opens a pull request that removes the moved files and points every link at the wiki, with auto-merge on, so GitHub merges it once CI passes. Kinetra runs the same script in a workflow of its own ([wiki_history](https://github.com/SMB-M87/Kinetra/wiki/Tools#wiki_historypy)).

- It runs after each push to `main`, after a green *Docs check* of a push to the `wiki` branch (then checking out `main`, which holds the scripts), every hour to catch up after a skipped or failed run, and by hand. GitHub turns off the hourly run after 60 days without activity in the repository; a push to `main` or a manual run still works.
- A pull request that changes this workflow, or the Kinetra commit with the scripts, runs it as a dry run.
- The repository secret `WIKI_TOKEN` is a fine-grained token for this repository only, with Contents and Pull requests read and write; it pushes the pull request's branch and opens it. A pull request opened with the workflow's own token would not start CI, and so could never merge. The wiki itself is pushed with the workflow's own token, hence `contents: write`, with `pull-requests: read`, on the `move` job; the top grants none ([least privilege](#rules-for-every-workflow)).
- `concurrency`: runs that write wait for each other, so two of them never open two pull requests.
- `submodules: true`: the scripts are Kinetra's, at the commit Lab records.
- `persist-credentials: false`: the script pushes with `WIKI_TOKEN`, and a stored checkout token would be sent as well.
