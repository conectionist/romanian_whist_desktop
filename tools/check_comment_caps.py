#!/usr/bin/env python3
"""Fails if a comment under the given directories has a word in capitals. Capitals for emphasis
make every comment shout, so the warnings that matter do not stand out (see "Comments" in
CLAUDE.md).

    python3 tools/check_comment_caps.py src

Reads .h, .cpp and .ui files with check_comment_history.py's tokenizer, so a string is never
read as a comment. Prints one line per comment that holds such a word, as path:line: words,
where the line is the comment's first. Exits 1 if it printed any, and 2 if a directory is
missing or holds no such file.

A word is two or more capital letters. These pass:

- an acronym in ACRONYMS. Add a real one to the list; reword anything else;
- part of an identifier or a file name: Q_OBJECT, QPixmap, Qt::CTRL, RULES.md;
- anything in double quotes or backticks, which is a quotation: "TRUMP", `LAYOUTS`.

Needs nothing beyond the standard library.
"""
import pathlib
import re
import sys

from check_comment_history import SUFFIXES, cpp_comments, xml_comments

ACRONYMS = frozenset("AI ASCII CSS DOM DPI GUI JSON MB ODR PNG SVG UTF".split())

# Not beside a letter, a digit, _, :: or a dot that starts a file extension, and not a call:
# those are identifiers and file names.
WORD = re.compile(r"(?<![A-Za-z0-9_:.])[A-Z][A-Z']+(?![A-Za-z0-9_(]|::|\.[a-z])")

QUOTED = re.compile(r'"[^"]*"|`[^`]*`')


def shouted(comment):
    """The words in capitals that are not acronyms, in the order they appear."""
    words = (word.rstrip("'") for word in WORD.findall(QUOTED.sub(" ", comment)))
    return [word for word in words if word.removesuffix("'S") not in ACRONYMS]


def findings(path):
    text = path.read_text(encoding="utf-8")
    comments = xml_comments(text) if path.suffix == ".ui" else cpp_comments(text)
    for line, comment in comments:
        words = shouted(comment)
        if words:
            yield line, " ".join(words)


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
            for line, words in findings(path):
                print(f"{path}:{line}: {words}")
                count += 1
    if count:
        print(f"\n{count} comment(s) use capitals for emphasis. See 'Comments' in CLAUDE.md.",
              file=sys.stderr)
    return 1 if count else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or ["src"]))
