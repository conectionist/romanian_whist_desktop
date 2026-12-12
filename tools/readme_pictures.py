#!/usr/bin/env python3
"""Remake the README's pictures in docs/readme/ from real games, with no window opened.

    python3 tools/readme_pictures.py                   every picture
    python3 tools/readme_pictures.py --only stills     the stills alone
    python3 tools/readme_pictures.py --only gifs       the three recordings alone
    python3 tools/readme_pictures.py --keep-frames     keep each recording's frames to look at
    python3 tools/readme_pictures.py --build-dir DIR   the build directory (default: build)

The pictures come from tests/ReadmePictures.cpp, which plays seeded games in the test binary on
Qt's offscreen platform, so the screen and the mouse are left alone. Build it first, the script
does not:

    nice -n 19 cmake --build build --target desktop_tests -j 2

The stills are the same on every run. The recordings are not: they are played at the pace a
player meets, and the exact frames depend on how busy the machine is. Each recording is a folder
of frames that ffmpeg joins into a GIF, so ffmpeg has to be on PATH; --only stills does not need
it. Each GIF has to stay under 6 MB, which keeps the README quick to load.

Everything is made in <build-dir>/readme-pictures first, and every file is checked there for its
place, its pixel size and, for a GIF, its weight. Only if all of them pass are they copied into
docs/readme/ and docs/readme/ro/, so a failed run leaves the repository as it was. Every run
replaces the pictures it makes, and the three GIFs weigh several MB together, which git carries
again with every remake: that is why --only stills exists.

Exits 0 if the pictures are made, 1 if a game, the encoder or a check failed or the staging
folder could not be emptied, and 2 if the test binary or ffmpeg is missing.

Needs nothing beyond the standard library, and ffmpeg for the recordings.
"""
import argparse
import os
import pathlib
import shutil
import struct
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent
PICTURES = REPO / "docs" / "readme"

# The window's pictures are 1920 x 1080; the setup dialog's are the size of the dialog.
WINDOW = (1920, 1080)
ANY = None

# Every still, as the path under docs/readme/ and the size it must have.
STILLS = {
    "bidding.png": WINDOW,
    "your-turn.png": WINDOW,
    "table-6-players.png": WINDOW,
    "forehead-notice.png": WINDOW,
    "forehead-round.png": WINDOW,
    "round-history.png": WINDOW,
    "final-results.png": WINDOW,
    "main-menu.png": WINDOW,
    "tutorial.png": WINDOW,
    "new-game.png": ANY,
    "new-game-options.png": ANY,
    "ro/bidding.png": WINDOW,
    "ro/round-summary.png": WINDOW,
    "ro/rules.png": WINDOW,
    "ro/final-results.png": WINDOW,
}

# Every recording: the test's tag, the folder its frames go in under the staging folder, and the
# GIF it becomes. Each is 1280 pixels wide, as the pictures there have always been.
GIFS = {
    "gameplay.gif": ("[.readme-gameplay]", "frames/gameplay"),
    "ro/gameplay.gif": ("[.readme-gameplay-ro]", "frames/ro-gameplay"),
    "watching.gif": ("[.readme-watching]", "frames/watching"),
}
GIF_SIZE = (1280, 720)
GIF_MAXIMUM_BYTES = 6_000_000

FILTER = ("fps=12,scale=1280:-1:flags=lanczos,split[a][b];[a]palettegen[p];"
          "[b][p]paletteuse")


class Failure(Exception):
    """A run or a check failed; the message says which."""


def niced(command):
    """The command under `nice -n 19` where there is one, so it never takes the whole machine."""
    return ["nice", "-n", "19", *command] if shutil.which("nice") else command


def run(command, environment, what):
    """Runs a command, letting its output through, and fails if it fails."""
    try:
        result = subprocess.run(niced(command), env=environment, cwd=REPO)
    except OSError as error:
        raise Failure(f"{what}: {error}") from error
    if result.returncode:
        raise Failure(f"{what} failed with exit code {result.returncode}")


def png_size(path):
    """The (width, height) of a PNG from its header, or None if it is not one."""
    with open(path, "rb") as file:
        header = file.read(24)
    if len(header) < 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
        return None
    return struct.unpack(">II", header[16:24])


def gif_size(path):
    """The (width, height) of a GIF from its header, or None if it is not one."""
    with open(path, "rb") as file:
        header = file.read(10)
    if len(header) < 10 or header[:3] != b"GIF":
        return None
    return struct.unpack("<HH", header[6:10])


def empty(staging):
    """Leaves the staging folder there and empty, so no picture of an earlier run can pass for
    one of this run."""
    try:
        if staging.exists():
            shutil.rmtree(staging)
        staging.mkdir(parents=True)
    except OSError as error:
        raise Failure(f"{staging} could not be emptied: {error}") from error


def make_stills(binary, staging, environment):
    run([binary, "[.readme-stills]"], environment, "the stills")


def make_gif(binary, staging, environment, name, tag, frames_folder, keep_frames):
    """Plays the recording's game, then joins its frames into the GIF."""
    frames = staging / frames_folder
    gif = staging / name

    run([binary, tag], environment, f"the recording of {name}")

    if not (frames / "frames.txt").is_file():
        raise Failure(f"{name}: the game wrote no frames.txt under {frames}")

    gif.parent.mkdir(parents=True, exist_ok=True)
    run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0",
         "-i", str(frames / "frames.txt"), "-vf", FILTER, "-loop", "0", str(gif)],
        environment, f"the encoding of {name}")

    if not keep_frames:
        shutil.rmtree(frames, ignore_errors=True)


def check(staging, names):
    """Fails unless every picture of `names` is in the staging folder at its size and weight.
    Returns the (name, size, bytes) of each, for the table at the end."""
    found = []
    for name in names:
        path = staging / name
        if not path.is_file():
            raise Failure(f"{name}: not made")

        if name in GIFS:
            size, expected = gif_size(path), GIF_SIZE
        else:
            size, expected = png_size(path), STILLS[name]

        if size is None:
            raise Failure(f"{name}: not a picture")
        if expected is not None and size != expected:
            raise Failure(f"{name}: {size[0]}x{size[1]}, but {expected[0]}x{expected[1]} is needed")

        weight = path.stat().st_size
        if name in GIFS and weight > GIF_MAXIMUM_BYTES:
            raise Failure(f"{name}: {weight} bytes, over the {GIF_MAXIMUM_BYTES} allowed")

        found.append((name, size, weight))
    return found


def main(argv):
    parser = argparse.ArgumentParser(description="Remake the README's pictures in docs/readme/.")
    parser.add_argument("--build-dir", default="build", metavar="DIR",
                        help="the build directory holding tests/desktop_tests (default: build)")
    parser.add_argument("--only", choices=("stills", "gifs"),
                        help="make only the stills, or only the recordings")
    parser.add_argument("--keep-frames", action="store_true",
                        help="keep each recording's frames in the staging folder")
    args = parser.parse_args(argv)

    build = pathlib.Path(args.build_dir)
    if not build.is_absolute():
        build = REPO / build

    binary = build / "tests" / ("desktop_tests.exe" if os.name == "nt" else "desktop_tests")
    if not binary.is_file():
        print(f"{binary}: not found.\nBuild it with: nice -n 19 cmake --build {args.build_dir} "
              "--target desktop_tests -j 2", file=sys.stderr)
        return 2

    stills = args.only != "gifs"
    gifs = args.only != "stills"

    if gifs and shutil.which("ffmpeg") is None:
        print("ffmpeg: not found on PATH, and the recordings need it to make their GIFs.\n"
              "Install it, or make the stills alone with --only stills.", file=sys.stderr)
        return 2

    staging = build / "readme-pictures"

    # Off screen whatever the shell says, and told where to write.
    environment = dict(os.environ, QT_QPA_PLATFORM="offscreen", WHIST_README_DIR=str(staging))

    names = []
    try:
        empty(staging)

        # One process at a time, so the machine is used by one game and one encoder, never by
        # several at once.
        if stills:
            make_stills(binary, staging, environment)
            names += list(STILLS)

        if gifs:
            for name, (tag, frames) in GIFS.items():
                make_gif(str(binary), staging, environment, name, tag, frames, args.keep_frames)
                names.append(name)

        made = check(staging, names)
    except Failure as failure:
        print(f"\nreadme_pictures: {failure}\nNothing was copied into {PICTURES}.",
              file=sys.stderr)
        return 1

    for name, _, _ in made:
        target = PICTURES / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(staging / name, target)

    print(f"\n{len(made)} picture(s) copied into {PICTURES}:")
    for name, size, weight in made:
        print(f"  {name:<24} {size[0]}x{size[1]:<5} {weight:>9} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
