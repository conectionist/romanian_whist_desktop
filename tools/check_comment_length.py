#!/usr/bin/env python3
"""Fail if a comment under the given directories is longer than three lines.

A comment says why the code is the way it is, in one to three lines. One that runs longer holds
several reasons, and each belongs above the line it explains (see "Comments" in CLAUDE.md).

    python3 tools/check_comment_length.py src tests

Reads .h, .cpp and .ui files with check_comment_history.py's tokenizer, so a string is never
read as a comment. Prints one line per comment over three lines, as path:line: N lines, where
the line is the comment's first. Exits 1 if it printed any, and 2 if a directory is missing or
holds no such file.

A comment is a run of comments with no code and no blank line between them, as the other two
checkers group them: an empty // line does not split it, and a comment after code can run on to
the lines below it. Its length runs from its first line to the line its last comment ends on,
so a /* */ block counts to its */. In a .ui file each <!-- --> is one comment.

Needs nothing beyond the standard library.
"""
import pathlib
import sys

from check_comment_history import SUFFIXES, cpp_comment_spans, xml_comment_spans

MAX_LINES = 3


def long_comments(path):
    """The (first line, length) of each comment over MAX_LINES lines."""
    text = path.read_text(encoding="utf-8")
    spans = xml_comment_spans(text) if path.suffix == ".ui" else cpp_comment_spans(text)
    for first, last, _ in spans:
        length = last - first + 1
        if length > MAX_LINES:
            yield first, length


def main(roots):
    count = 0
    for root in roots:
        if not pathlib.Path(root).is_dir():
            print(f"{root}: not a directory", file=sys.stderr)
            return 2
        paths = sorted(p for p in pathlib.Path(root).rglob("*") if p.suffix in SUFFIXES)
        if not paths:
            print(f"{root}: no {', '.join(SUFFIXES)} file to check", file=sys.stderr)
            return 2
        for path in paths:
            for line, length in long_comments(path):
                print(f"{path}:{line}: {length} lines")
                count += 1
    if count:
        print(f"\n{count} comment(s) are longer than {MAX_LINES} lines."
              " See 'Comments' in CLAUDE.md.", file=sys.stderr)
    return 1 if count else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or ["src", "tests"]))
