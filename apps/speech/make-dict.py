#!/usr/bin/env python3
"""Build the ICON text-to-speech exception dictionary, tts.dic.

The ICON says a word by the letter-to-sound rules in tts-rules.h unless the
word is in this dictionary. The dictionary holds the words whose rule
pronunciation differs from flite's (CMU's lexicon, via its t2p tool), for:
  - the most frequent words in the local English text (man pages and
    /usr/share/doc), --top of them;
  - the everyday words in common.txt and the phrase words in vocab.txt;
  - and the Canadian pronunciations and spellings in canadian.txt, which
    always go in and win over flite's US ones.

usage: make-dict.py RULES_HOST OUT.dic [--top 6000] [--phones out/diphones.dat]
  RULES_HOST: tts-host built without a dictionary (prints the rules' phones)

Format (little-endian): "ICD2" u16 count, 677 x u16 offsets (where words
starting aa, ab, ... zz begin, then the end), then sorted records:
    u8 word length, word, u8 phone count, phone indices (diphones.dat order)
"""
import argparse
import collections
import glob
import gzip
import os
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
WORD = re.compile(r"\b[a-z]{2,14}\b")


def corpus_counts():
    counts = collections.Counter()
    files = glob.glob("/usr/share/man/man*/*.gz") + glob.glob("/usr/share/doc/**/*", recursive=True)
    for f in files:
        if not os.path.isfile(f) or os.path.getsize(f) > 2_000_000:
            continue
        try:
            if f.endswith(".gz"):
                with gzip.open(f, "rt", errors="ignore") as h:
                    text = h.read()
            elif f.endswith((".txt", "README", "changelog", "NEWS", ".md")) or "." not in os.path.basename(f):
                with open(f, errors="ignore") as h:
                    text = h.read()
            else:
                continue
        except (OSError, EOFError, gzip.BadGzipFile):
            continue
        text = "\n".join(l for l in text.splitlines() if not l.startswith((".", "'\\\"")))
        text = re.sub(r"\\f[BIRP]|\\-|\\\(..|\\.", " ", text)
        counts.update(WORD.findall(text))
    return counts


def flite(word):
    out = subprocess.run(["t2p", word], capture_output=True, text=True).stdout.split()
    return [re.sub(r"\d", "", p) for p in out if p != "pau"]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rules")
    ap.add_argument("out")
    ap.add_argument("--top", type=int, default=6000)
    ap.add_argument("--phones", default=os.path.join(HERE, "out", "diphones.dat"))
    args = ap.parse_args()

    with open(args.phones, "rb") as f:
        hdr = f.read(8)
        names = [f.read(4).rstrip(b"\0").decode() for _ in range(hdr[4])]
    pidx = {p: i for i, p in enumerate(names)}

    counts = corpus_counts()
    words = [w for w, _ in counts.most_common(args.top)]
    with open(os.path.join(HERE, "common.txt")) as f:
        words += [w for l in f if not l.startswith("#") for w in l.split()]
    with open(os.path.join(HERE, "vocab.txt")) as f:
        for l in f:
            if l.strip() and not l.startswith("#"):
                words += WORD.findall(l.split("\t", 1)[-1].lower())
    words = sorted({w for w in words if len(w) >= 2 and w.isalpha()})

    rules = subprocess.run([args.rules, "-p"], input="\n".join(words) + "\n", capture_output=True,
                           text=True, check=True).stdout
    ours = {}
    for l in rules.splitlines():
        w, _, ph = l.partition("\t")
        ours[w] = ph.split()
    with ThreadPoolExecutor(16) as ex:
        theirs = dict(zip(words, ex.map(flite, words)))

    entries = {}
    for w in words:
        t = theirs[w]
        if t and t != ours.get(w) and all(p in pidx for p in t):
            entries[w] = t
    same = len(words) - len(entries)
    with open(os.path.join(HERE, "canadian.txt")) as f:
        for l in f:
            if l.strip() and not l.startswith("#"):
                w, ph = l.rstrip("\n").split("\t")
                bad = [p for p in ph.split() if p not in pidx]
                if bad:
                    sys.exit(f"canadian.txt: {w}: unknown phones {bad}")
                entries[w] = ph.split()

    letters = "abcdefghijklmnopqrstuvwxyz"
    recs = bytearray()
    offs = []
    for a in letters:
        for b in letters:
            offs.append(len(recs))
            for w in sorted(e for e in entries if e[:2] == a + b):
                ph = entries[w]
                recs += bytes([len(w)]) + w.encode() + bytes([len(ph)]) + bytes(pidx[p] for p in ph)
    offs.append(len(recs))
    base = 6 + 677 * 2
    if base + len(recs) > 0xFFFF:
        sys.exit("dictionary over 64 KB: lower --top")
    out = b"ICD2" + struct.pack("<H", len(entries)) + struct.pack("<677H", *[base + o for o in offs]) + recs
    with open(args.out, "wb") as f:
        f.write(out)
    print(f"{len(words)} words checked, rules right for {same}; wrote {args.out}: "
          f"{len(entries)} entries, {len(out)} bytes")


if __name__ == "__main__":
    main()
