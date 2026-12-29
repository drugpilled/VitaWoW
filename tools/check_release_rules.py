#!/usr/bin/env python3
"""The release rules every change must follow, whoever makes it (CLAUDE.md, docs/DEVELOPMENT.md "Release rules"):

1. Changelog: a change to what players get (game/source, net outside the tests, common, converter/src, data) updates
   game/source/changelog.hpp in the same push or pull request. A change players never see (a refactor, a tool or test
   fix) says so with a "Changelog: none (<why>)" line in each such commit's message.
2. Reconversion: a change to the converter's output (converter/src, common/w3d_format.h) raises both constants of the
   affected game version's revision pair in common/w3d_format.h (classic: W3D_CLASSIC_DATA_REVISION /
   W3D_CLASSIC_MIN_DATA_REVISION; Wrath: W3D_WRATH_DATA_REVISION / W3D_WRATH_MIN_DATA_REVISION), so the client tells
   that version's players "Your converted game data is outdated. Please reconvert". Revisions are per-version: bump
   only the version whose output changed (both pairs when both did). The checker cannot tell which version a converter
   change affects, so it requires at least one pair to rise together; naming the right pair is on the author/reviewer.
   A converter change that leaves the output as it was says so with a "Reconvert: not needed (<why>)" line in each such
   commit's message.
3. A pull request's description has a line "Reconvert needed: yes" or "Reconvert needed: no" (exactly one), and it
   says yes when either version's minimum revision goes up. A "yes" also carries exactly one scope line: a small reconvert
   (one data category or a subset of the packs) ships an update script in the same PR and says
   "Reconvert scope: small (script: tools/windows/updates/update-<thing>-r<revision>-vita.cmd)"; a reconvert that changes
   everything says "Reconvert scope: full (<why>)" and needs no script.
4. AGENTS.md and CLAUDE.md hold the same rules (agents read one or the other).

Pull-request labels opt out like the commit lines: "no-player-impact" for rule 1, "no-reconvert" for rule 2.

    python3 tools/check_release_rules.py <base> <head>      (git revisions; CI passes the push's or the PR's range)

CI also sets PR_LABELS (comma-separated) and PR_BODY for pull requests.
"""
import os
import re
import subprocess
import sys

PLAYER_FACING = ("game/source/", "net/", "common/", "converter/src/", "converter/gui/", "tools/windows/", "platform/", "data/")
NOT_PLAYER_FACING = ("net/tests/",)
CONVERTER_OUTPUT = ("converter/src/", "common/w3d_format.h", "common/w3d_ui.h")
CHANGELOG = "game/source/changelog.hpp"
FORMAT = "common/w3d_format.h"


def git(*args):
    return subprocess.run(["git", *args], check=True, capture_output=True, text=True).stdout


def touches(paths, prefixes, excluded=()):
    return [p for p in paths if p.startswith(prefixes) and not p.startswith(excluded)]


def revision(rev, name):
    try:
        text = git("show", f"{rev}:{FORMAT}")
    except subprocess.CalledProcessError:
        return None
    m = re.search(rf"#define {name} (\d+)u", text)
    return int(m.group(1)) if m else None


# Per-version revision pairs. The classic pair falls back to the pre-split names so a base
# from before the split still compares correctly; Wrath's pair simply does not exist there.
REVISION_PAIRS = (
    ("classic", ("W3D_CLASSIC_DATA_REVISION", "W3D_DATA_REVISION"),
     ("W3D_CLASSIC_MIN_DATA_REVISION", "W3D_MIN_DATA_REVISION")),
    ("wrath", ("W3D_WRATH_DATA_REVISION",), ("W3D_WRATH_MIN_DATA_REVISION",)),
)


def revision_pair(rev, names):
    for name in names:
        value = revision(rev, name)
        if value is not None:
            return value
    return None


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    base, head = sys.argv[1], sys.argv[2]
    if set(base) == {"0"} or subprocess.run(["git", "cat-file", "-e", f"{base}^{{commit}}"], capture_output=True).returncode:
        base = f"{head}~1"   # (a new branch, or a force push whose old tip is gone: check the last commit)
    is_pr = "PR_BODY" in os.environ
    labels = {l.strip() for l in os.environ.get("PR_LABELS", "").split(",") if l.strip()}
    changed = [p for p in git("diff", "--name-only", f"{base}..{head}").splitlines() if p]
    commits = [c for c in git("rev-list", "--no-merges", f"{base}..{head}").splitlines() if c]
    problems = []

    def commits_touching(prefixes, excluded=()):
        out = []
        for c in commits:
            files = git("show", "--name-only", "--format=", c).splitlines()
            if touches(files, prefixes, excluded):
                out.append((c, git("log", "-1", "--format=%B", c)))
        return out

    # 1. the changelog
    if touches(changed, PLAYER_FACING, NOT_PLAYER_FACING) and CHANGELOG not in changed and "no-player-impact" not in labels:
        unexplained = [c for c, msg in commits_touching(PLAYER_FACING, NOT_PLAYER_FACING) if not re.search(r"^Changelog: none", msg, re.M)]
        if unexplained:
            problems.append(f"player-facing files changed but {CHANGELOG} did not; add an entry, or put a 'Changelog: none (<why>)' line in "
                            "these commits' messages: " + ", ".join(c[:7] for c in unexplained))
    # 2. the converted data's revision, per game version: at least one version's pair must
    # rise together (both constants), for the version whose converter output changed.
    pairs = []
    for version, rev_names, min_names in REVISION_PAIRS:
        pairs.append((version, revision_pair(base, rev_names), revision_pair(head, rev_names),
                      revision_pair(base, min_names), revision_pair(head, min_names)))
    def pair_rose(pair):
        _, rev0, rev1, min0, min1 = pair
        return None not in (rev0, rev1, min0, min1) and rev1 > rev0 and min1 > min0
    min_rose = [p for p in pairs if p[3] is not None and p[4] is not None and p[4] > p[3]]
    for version, rev0, rev1, min0, min1 in pairs:
        if None not in (rev0, rev1) and rev1 < rev0:
            problems.append(f"{version} data revision went down ({rev0}->{rev1}); revisions never decrease")
        if None not in (min0, min1) and min1 < min0:
            problems.append(f"{version} minimum data revision went down ({min0}->{min1}); revisions never decrease")
    if touches(changed, CONVERTER_OUTPUT) and not any(pair_rose(p) for p in pairs) and "no-reconvert" not in labels:
        unexplained = [c for c, msg in commits_touching(CONVERTER_OUTPUT) if not re.search(r"^Reconvert: not needed", msg, re.M)]
        if unexplained:
            shown = "; ".join(f"{v} revision {r0}->{r1}, minimum {m0}->{m1}" for v, r0, r1, m0, m1 in pairs)
            problems.append(f"converter output files changed but no game version's revision pair rose together ({shown}); "
                            f"raise both constants of the affected version's pair in common/w3d_format.h (classic: "
                            f"W3D_CLASSIC_DATA_REVISION/W3D_CLASSIC_MIN_DATA_REVISION, wrath: "
                            f"W3D_WRATH_DATA_REVISION/W3D_WRATH_MIN_DATA_REVISION; the client then asks that version's "
                            f"players to reconvert), or put a 'Reconvert: not needed (<why>)' line in these commits' "
                            f"messages: " + ", ".join(c[:7] for c in unexplained))
    # 3. the pull request says whether a reconvert is needed
    if is_pr:
        answers = re.findall(r"^\s*Reconvert needed:\s*(yes|no)\b", os.environ["PR_BODY"], re.M | re.I)
        if len(answers) != 1:
            problems.append("the pull request description needs exactly one line 'Reconvert needed: yes' or 'Reconvert needed: no' "
                            "(see .github/pull_request_template.md)")
        elif min_rose and answers[0].lower() != "yes":
            shown = ", ".join(f"{v} minimum {m0}->{m1}" for v, _, _, m0, m1 in min_rose)
            problems.append(f"a minimum data revision went up ({shown}): the description must say 'Reconvert needed: yes'")
        if len(answers) == 1 and answers[0].lower() == "yes":
            scopes = re.findall(r"^\s*Reconvert scope:\s*(small|full)\b\s*(?:\(([^)]*)\))?", os.environ["PR_BODY"], re.M | re.I)
            if len(scopes) != 1:
                problems.append("the pull request needs a reconvert but does not say its scope: add exactly one line "
                                "'Reconvert scope: small (script: tools/windows/updates/update-<thing>-r<revision>-vita.cmd)' (one data category "
                                "or a subset of the packs, update script shipped in this PR) or "
                                "'Reconvert scope: full (<why everything changes>)'")
            elif scopes[0][0].lower() == "small":
                m = re.search(r"script:\s*([\w./-]+)", scopes[0][1] or "")
                if not m:
                    problems.append("'Reconvert scope: small' must name the update script: "
                                    "'Reconvert scope: small (script: tools/windows/updates/update-<thing>-r<revision>-vita.cmd)'")
                elif not re.fullmatch(r"tools/windows/updates/update-[\w-]+-r\d+-vita\.cmd", m.group(1)):
                    problems.append(f"the named update script {m.group(1)} must match tools/windows/updates/update-<thing>-r<revision>-vita.cmd")
                elif m.group(1) not in changed:
                    problems.append(f"the named update script {m.group(1)} is not changed in this pull request; ship it in the same PR")
            elif not (scopes[0][1] or "").strip() or "<" in (scopes[0][1] or "") or "why" in (scopes[0][1] or "").lower().split():
                problems.append("'Reconvert scope: full' must say why everything changes: 'Reconvert scope: full (<why>)'")
    # 4b. update scripts: own folder, five newest only, revision in the name and header
    try:
        tree = git("ls-tree", "-r", "--name-only", head).splitlines()
    except subprocess.CalledProcessError:
        tree = []
    loose = [x for x in tree if re.fullmatch(r"tools/windows/update-[^/]+\.cmd", x)]
    if loose:
        problems.append("update scripts belong in tools/windows/updates/, not loose in tools/windows/: " + ", ".join(loose))
    scripts = [x for x in tree if re.fullmatch(r"tools/windows/updates/update-[^/]+\.cmd", x)]
    if len(scripts) > 5:
        def script_rev(x):
            m = re.search(r"-r(\d+)-vita\.cmd$", x)
            return int(m.group(1)) if m else -1
        oldest = sorted(scripts, key=lambda x: (script_rev(x), x))[:len(scripts) - 5]
        problems.append(f"only the five newest update scripts are kept ({len(scripts)} in tools/windows/updates/); "
                        "remove the oldest: " + ", ".join(oldest))
    for x in scripts:
        m = re.fullmatch(r"tools/windows/updates/update-[\w-]+-r(\d+)-vita\.cmd", x)
        if not m:
            problems.append(f"update script {x} must be named update-<thing>-r<revision>-vita.cmd")
            continue
        try:
            head_text = git("show", f"{head}:{x}")
        except subprocess.CalledProcessError:
            continue
        if f"Update to data revision {m.group(1)}" not in head_text:
            problems.append(f"update script {x} must carry a header line 'Update to data revision {m.group(1)}'")
    # 5. one set of rules for every agent
    try:
        if git("show", f"{head}:CLAUDE.md") != git("show", f"{head}:AGENTS.md"):
            problems.append("CLAUDE.md and AGENTS.md differ; keep them identical")
    except subprocess.CalledProcessError:
        problems.append("CLAUDE.md or AGENTS.md is missing")
    if problems:
        print("Release rules (CLAUDE.md, CONTRIBUTING.md):")
        for p in problems:
            print(" - " + p)
        return 1
    print(f"release rules ok ({len(commits)} commits, {len(changed)} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
