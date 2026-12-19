# Security policy

How to report a vulnerability in Kinetra-Lab without making it public.

## Table of contents

- [Report a vulnerability](#report-a-vulnerability)
- [What is in scope](#what-is-in-scope)
- [Code scanning](#code-scanning)

[Project overview](README.md) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## Report a vulnerability

Report it privately through the repository's **Security** tab, *Report a vulnerability*, which opens a draft advisory that only the maintainers see. Do not open a public issue, discussion or pull request for it. Until private reporting is switched on ([SMB-M87/Kinetra#226](https://github.com/SMB-M87/Kinetra/issues/226)), open an issue that only asks for a private channel, without the details.

Say what is affected (commit or release zip, platform), how to reproduce it and what an attacker gains. Reports are answered as soon as possible; this is a project of one maintainer, without a guaranteed response time.

## What is in scope

- The applications and the launcher in this repository, and how they handle input they did not create: i4sim's blueprints and other files they read, and command-line arguments.
- The Windows release zip and how [release.yml](.github/workflows/release.yml) builds it. Each zip carries a build provenance attestation: `gh attestation verify <zip> --repo SMB-M87/Kinetra-Lab` ([check a download](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-release#check-a-download)).
- The workflows in `.github/workflows/` and the scripts in `tools/` they run.

The engine itself is in [Kinetra](external/Kinetra/SECURITY.md).

## Code scanning

CodeQL scans this repository through GitHub's default setup (`actions`, `c-cpp`, `python`: on pull requests, on pushes to `main` and weekly); its findings show in the **Security** tab and on pull requests. clang-tidy's findings show there too, under the category `clang-tidy`: CI's `clang-tidy` entry uploads them on every pull request and push to `main`, while the failed step stays the gate ([clang-tidy and code scanning](https://github.com/SMB-M87/Kinetra-Lab/wiki/Tools-tidy#code-scanning)). The [alert-mirror](.github/workflows/alert-mirror.yml) workflow keeps one issue per open alert on `main`, CodeQL's and clang-tidy's alike (labels `area:ci` and `next`, the current milestone) and closes it when the alert is fixed or dismissed, so agent sessions, which cannot read the alerts, pick them up as issues. Alerts under `external/Kinetra/` are Kinetra's, which scans and mirrors them itself, and vendored `third_party/` is left out. Dismissing an alert stays with the maintainer. How it works: [Kinetra's code scanning](https://github.com/SMB-M87/Kinetra/wiki/Work-github#code-scanning).
