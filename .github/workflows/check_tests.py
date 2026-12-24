# SPDX-License-Identifier: BSD-3-Clause
"""Check a CTest JUnit report of a run without Corpus/. See tests.yml."""

import os
import sys
import xml.etree.ElementTree as ET

# These have their data in the repository.
MUST_PASS = {
    "tiff_test::parses_deflate_predictor2_rgb_le_32",
    "tiff_test::parses_deflate_rgb_le_32",
    "tiff_test::parses_lzw_predictor2_rgb_le_32",
    "tiff_test::parses_lzw_rgb_le_32",
    "tiff_test::parses_multi_strip_rgb_le_32",
    "tiff_test::parses_packbits_rgb_le_32",
    "tiff_test::parses_palette_8bit_le_32",
    "tiff_test::parses_uncompressed_gray_le_32",
    "tiff_test::parses_uncompressed_rgb_be_32",
    "tiff_test::parses_uncompressed_rgb_le_32",
    "tiff_test::parses_uncompressed_rgba_le_32",
    "tiff_test::rejects_bigtiff_with_named_diagnostic",
}

# These need data that is not in the repository.
MUST_SKIP = {
    "corpus_v800_model",
    "corpus_zovaal",
    "corpus_arthas",
    "corpus_demonhunter",
    "parser_file_extension_detection",
    "d3_stringlist_snapshot_parses",
    "d3_stringlist_display_names",
    "wem corpus .mdx clips convert to StarCraft II and play the same",
    "wem corpus .m3 clips convert to Warcraft III and play the same",
    "wem crossing leaves a document that does not cross as it was",
    "Overwatch manifest providers match TACTLib",
}

# Failed on Linux with GCC before, for other reasons than missing data.
KNOWN_FAILURES = {
    "P3 poses: a wem round trip keeps the saved poses, and a MODL v9 reads with none",
    "S1 setup: an older node chunk reads with an empty setup",
    "retopo field: closed shapes come out as quads, their topology kept",
    "skin fit a point a given bone carries leans on it",
    "skin fit gives the same bones on any number of threads",
    "skin fit more bones carry a wave closer",
    "skin fit rounds the weights as the file holds them and refits the bones",
    "skin fit two rigid halves come back as two bones",
    "wem a .wem written before S1 reads with none of its blocks",
    "wem a v4 bone reads its gate from the MDX bag pair",
    "wem m3 a bone's scale crosses into WEM's axes and back, and an older file's is traded on read",
    "wem m3 a light's kind is its LITE type, and an older file's is re-typed on read",
    "wem m3 a model particle's orientation words cross raw, and an older file's link reads back as the index",
    "wem m3 a splat's projector is a node link, and an older file's index reads back as that node",
    "wem node poses live on the node, schema on the tree",
    "wem soft the edge blend rises from the region's border over the surface",
    "wem soft the records survive a .wem, and an older file reads with none",
}


def result(case):
    if case.find("failure") is not None or case.get("status") == "fail":
        return "failed"
    if case.find("skipped") is not None or case.get("status") in ("notrun", "disabled"):
        return "skipped"
    return "passed"


results = {case.get("name"): result(case) for case in ET.parse(sys.argv[1]).iter("testcase")}
wrong = [
    f"{name}: {results.get(name, 'not found')}, expected {expected}"
    for names, expected in ((MUST_PASS, "passed"), (MUST_SKIP, "skipped"))
    for name in sorted(names)
    if results.get(name) != expected
]
failed = {name for name, outcome in results.items() if outcome == "failed"}
count = {o: list(results.values()).count(o) for o in ("passed", "skipped", "failed")}

lines = [f"{len(results)} tests: " + ", ".join(f"{n} {o}" for o, n in count.items())]
for title, names in (
    ("Tests about missing data with the wrong result", wrong),
    ("Failures not known before", sorted(failed - KNOWN_FAILURES - MUST_PASS - MUST_SKIP)),
    ("Known failures", sorted(failed & KNOWN_FAILURES)),
    ("Known failures that did not fail here", sorted(KNOWN_FAILURES - failed)),
):
    lines += ["", f"### {title}: {len(names)}", ""] + [f"- `{name}`" for name in names]
text = "\n".join(lines) + "\n"
sys.stdout.reconfigure(encoding="utf-8")
print(text)
if "GITHUB_STEP_SUMMARY" in os.environ:
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as summary:
        summary.write(text)
sys.exit(bool(wrong))
