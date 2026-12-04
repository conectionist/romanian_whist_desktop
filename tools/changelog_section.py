#!/usr/bin/env python3
"""Print one version's section of CHANGELOG.md, the body of that version's release notes.

    python3 tools/changelog_section.py [VERSION]

Prints what is under the "## VERSION" heading, without the heading and with the blank lines at
both ends trimmed. Without VERSION it reads the project version from CMakeLists.txt, the way the
release job does. A section runs to the next line that starts with "## ", or to the end of the
file, so a "###" heading does not end it.

Each paragraph and list item is printed on one line. A release body breaks the line at every
newline, so a section wrapped as CHANGELOG.md is would break mid-sentence. A line joins the one
above unless either is blank, it is a heading or a list item, or the one above is a heading.

Exits 1, with a message on stderr, if the section is missing, empty or there twice, and 2 if
CMakeLists.txt has no version, a file is missing or the arguments are wrong.

Needs nothing beyond the standard library.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
VERSION_PATTERN = re.compile(r"VERSION\s+(\d+\.\d+\.\d+)")
VERSION_ARGUMENT = re.compile(r"\d+\.\d+\.\d+")
HEADING = "## "
# A line that starts a block of its own: a heading, a list item, a quote, a table row, a fence.
BLOCK_START = re.compile(r"#|[-*+] |\d+[.)] |>|\||```")


def project_version(cmake_lists):
    """The first x.y.z after VERSION in CMakeLists.txt, or None.

    Read a line at a time, as the release job's grep does, so the two agree on the version."""
    for line in cmake_lists.read_text(encoding="utf-8").splitlines():
        match = VERSION_PATTERN.search(line)
        if match:
            return match.group(1)
    return None


def sections_of(changelog, version):
    """The body of each "## VERSION" section, as a list of lines, in file order."""
    bodies = []
    current = None
    for line in changelog.read_text(encoding="utf-8").splitlines():
        if line.startswith(HEADING):
            current = [] if line[len(HEADING):].strip() == version else None
            if current is not None:
                bodies.append(current)
        elif current is not None:
            current.append(line)
    return bodies


def trimmed(lines):
    """The lines without the blank ones at both ends."""
    start, end = 0, len(lines)
    while start < end and not lines[start].strip():
        start += 1
    while end > start and not lines[end - 1].strip():
        end -= 1
    return lines[start:end]


def unwrapped(lines):
    """The lines with each paragraph and list item joined onto one line."""
    joined = []
    for line in lines:
        text = line.strip()
        above = joined[-1].strip() if joined else ""
        if text and above and not BLOCK_START.match(text) and not above.startswith("#"):
            joined[-1] = f"{joined[-1].rstrip()} {text}"
        else:
            joined.append(line.rstrip())
    return joined


def problem(version, found):
    """What is wrong with the sections found for this version, or None."""
    if not found:
        return (f"CHANGELOG.md has no section for {version}. Add '## {version}' to it, written for "
                "players: a bold line saying what is new, then what they see or can do now.")
    if len(found) > 1:
        return f"CHANGELOG.md has '## {version}' {len(found)} times. Keep one."
    if not found[0]:
        return (f"The '## {version}' section of CHANGELOG.md is empty. Write what players see or "
                "can do now.")
    return None


def main(args):
    if len(args) > 1 or (args and not VERSION_ARGUMENT.fullmatch(args[0])):
        print("usage: changelog_section.py [VERSION], where VERSION is x.y.z", file=sys.stderr)
        return 2
    changelog = ROOT / "CHANGELOG.md"
    cmake_lists = ROOT / "CMakeLists.txt"
    needed = [changelog] if args else [changelog, cmake_lists]
    for path in needed:
        if not path.is_file():
            print(f"{path}: not a file", file=sys.stderr)
            return 2
    version = args[0] if args else project_version(cmake_lists)
    if version is None:
        print("CMakeLists.txt has no 'VERSION x.y.z' to read the version from.", file=sys.stderr)
        return 2
    found = [trimmed(body) for body in sections_of(changelog, version)]
    message = problem(version, found)
    if message:
        print(message, file=sys.stderr)
        return 1
    # A locale that is not UTF-8 would fail on, or garble, the Romanian words in a section.
    sys.stdout.reconfigure(encoding="utf-8")
    print("\n".join(unwrapped(found[0])))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
