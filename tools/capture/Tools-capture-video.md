# Making a version's video

Each official version has a video of a few minutes about what is new. It is not recorded by hand: a script films the labs, a computer voice speaks the text, and an edit puts them together. This page tells how to make one, what the workflow does, and what a person still has to look at.

## Table of contents

- [Making one](#making-one)
- [In the workflow](#in-the-workflow)
- [The thumbnail](#the-thumbnail)
- [Before it goes online](#before-it-goes-online)

[Media capture](Tools-capture) · [Documentation index](Home)

## Making one

Every video has a folder of its own, `tools/capture/releases/<version>/`, with its story and its shots. Write the story by the [script guide](Tools-capture-script), in the voice of [Kinetra](Tools-capture-script-narrator). [The v0.2.0 video](Tools-capture-releases-v0_2_0) explains how such a folder works; [the v0.3.0 video](Tools-capture-releases-v0_3_0) uses the same way of filming.

```sh
cmake --preset graphics
tools/capture/setup_voice.sh                       # once
tools/capture/capture_tour.sh --version v0.2.0
```

The voice needs a one-time download of about 500 MB. `setup_voice.sh` puts the speech model, Kokoro, and the Python package that runs it into `.docs/voice`, and checks the download against a known fingerprint. For that it needs `python3` with venv, `curl`, and access to pypi.org and github.com. The video itself needs Python 3 and ffmpeg with libx264.

The result, with a title and a description to paste, also goes into `.docs/`. Git ignores that folder on purpose. A video in the repository would stay in its history forever, and everyone who clones the project would download every version of it.

At present `capture_tour.sh` knows only `v0.2.0`. For any other version it still renders an old general tour through all labs, which is about to be removed.

## In the workflow

A video for publishing is not made on your own machine but by the [*Tour* workflow](https://github.com/SMB-M87/Kinetra-Lab/blob/main/.github/workflows/tour.yml). Start it by hand and it attaches the video and its texts to a *draft* release named *Video vX.Y.Z*. Only people who may change the repository can see a draft. There the user watches it, on a phone if need be.

When the version is tagged, the workflow keeps that same video if it was made from the tagged commit. So the video that was approved is the one that is used. Nothing uploads to YouTube: the user does that by hand. [Release and video workflows](Work-ci-release) has the details.

## The thumbnail

GitHub plays a video in a README only up to 10 MB, so the README shows a picture that links to YouTube. `tour_thumbnail.sh` makes it from four moments of the video, two by two, with a play button on top. You can run it alone, on a video you already have:

```sh
tools/capture/tour_thumbnail.sh .docs/kinetra-lab-tour.mp4
```

It writes `docs/media/kinetra-lab-tour-thumbnail.png`. Rename it to `kinetra-lab-<version>-thumbnail.png` in the pull request that adds the video to the README, so that each video keeps its own picture.

## Before it goes online

No test can see or hear a video. The tools prove that each sentence fits its time, but not that it matches the picture. So before the upload:

- look at pictures from every chapter. A click that went wrong shows as a scene that does not fit its caption;
- listen to all of it;
- look at the thumbnail. Its four moments are fixed times, so a longer chapter shifts another scene into view.

YouTube makes the chapters from the list in the description. After the upload the README gets the new video, as one of the [steps of a version](Releases#making-a-version).
