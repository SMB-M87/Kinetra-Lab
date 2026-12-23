# Making a version's video

Each official version has a video of a few minutes about what is new. It is not recorded by hand: a script films the labs, a computer voice speaks the text, and an edit puts them together. This page tells how to make one, what the workflow does, and what a person still has to look at.

## Table of contents

- [Making one](#making-one)
- [In the workflow](#in-the-workflow)
- [The film script of a version](#the-film-script-of-a-version)
- [The thumbnail](#the-thumbnail)
- [Before it goes online](#before-it-goes-online)

[Media capture](Tools-capture) · [Documentation index](Home)

## Making one

Every video has a folder of its own, `tools/capture/releases/<version>/`, with its story and its shots. Write the story by the [script guide](Tools-capture-script), in the voice of [Kinetra](Tools-capture-script-narrator). [The v0.2.0 video](Tools-capture-releases-v0_2_0) explains how such a folder works; [the v0.3.0 video](Tools-capture-releases-v0_3_0) uses the same way of filming.

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                       # once
tools/capture/capture_video.sh v0.2.0
```

The voice needs a one-time download of about 500 MB. `setup_voice.sh` puts the speech model, Kokoro, and the Python package that runs it into `.docs/voice`, and checks the download against a known fingerprint. For that it needs `python3` with venv, `curl`, and access to pypi.org and github.com. The video itself needs Python 3 and ffmpeg with libx264.

The result, with a title and a description to paste, goes into `.docs/video/v0.2.0`. Git ignores `.docs` on purpose. A video in the repository would stay in its history forever, and everyone who clones the project would download every version of it.

A version can only be filmed if its folder holds a script `film.sh`. For any other version `capture_video.sh` stops with one line that names the missing file, before it renders anything. To ask only that, use `capture_video.sh --check v0.4.0`.

## The film script of a version

Every video is made in its own way, so `capture_video.sh` knows nothing about any of them. It calls the version's own script with three folders:

```sh
tools/capture/releases/v0_3_0/film.sh BUILD OUTPUT VOICE
```

`BUILD` is the build folder, `OUTPUT` starts empty, and `VOICE` is where `setup_voice.sh` put the voice. The script builds what it needs, films, and leaves at least one `.mp4` in `OUTPUT`. If it fails, or writes no video, that is an error and nothing is delivered. A video left by an earlier run therefore never passes for a new one.

Name a finished video `kinetra-lab-video.mp4`, with `kinetra-lab-video-title.txt` and `kinetra-lab-video-description.txt` beside it. The workflow puts those two texts in the draft, ready to paste. Without them the draft calls the files *footage, not a finished video*. That is what v0.3.0 gives today: its loose shots, without a story, a voice or an edit.

## In the workflow

A video for publishing is not made on your own machine but by the [*Video* workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/video.yml). Start it by hand with the version, and it attaches the video and its texts to a *draft* release named *Video vX.Y.Z*. Only people who may change the repository can see a draft. There the user watches it, on a phone if need be.

When the version is tagged, the workflow keeps that same video if it was made from the tagged commit. So the video that was approved is the one that is used. Nothing uploads to YouTube: the user does that by hand. [Release and video workflows](Work-ci-release) has the details.

## The thumbnail

GitHub plays a video in a README only up to 10 MB, so the README shows a picture that links to YouTube. The version's own folder makes it: for v0.2.0, `thumbnail.py` draws it over one moment of the film and writes `kinetra-lab-video-thumbnail.png` beside the video.

Copy it to `docs/media/kinetra-lab-<version>-thumbnail.png` in the pull request that adds the video to the README, so that each video keeps its own picture.

## Before it goes online

No test can see or hear a video. The edit of v0.2.0 checks what the voice claims against the film's data, but not how the result looks or sounds. So before the upload:

- look at pictures from every chapter. A click that went wrong shows as a scene that does not fit its caption;
- listen to all of it;
- look at the thumbnail. It is taken at a fixed moment, so a changed shot can bring another scene into view.

YouTube makes the chapters from the list in the description. After the upload the README gets the new video, as one of the [steps of a version](Releases#making-a-version).
