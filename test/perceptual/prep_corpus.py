"""Cuts the test items out of the downloaded material: 48 kHz stereo s16le (.raw) plus the same as .wav.

    python3 -I prep_corpus.py [--only PREFIX] [--flac EXCERPT_DIR] DATA_DIR CORPUS_DIR
    python3 -I prep_corpus.py --excerpts EXCERPT_DIR CORPUS_DIR

The first form cuts the items; --only keeps the items whose name starts with PREFIX, --flac also writes each item as
a lossless FLAC. The second form rebuilds CORPUS_DIR from FLAC excerpts such as those in test/perceptual/excerpts/.

DATA_DIR holds sqam/NN.flac (EBU SQAM, Tech 3253), incompetech/*.mp3 (Kevin MacLeod, CC BY 4.0) and mars/mars.ogg
(Holst, Mars, the Bringer of War; Skidmore College Orchestra, Musopen, from Wikimedia Commons). Resampling 44.1 -> 48
kHz uses ffmpeg's soxr at 28 bits of precision. See test/perceptual/README.md.
"""
import os
import subprocess
import sys

DUR = 20.0

# id, source file (relative to DATA_DIR), start s, genre / what it stresses
ITEMS = [
    ("sqam27_castanets", "sqam/27.flac", 0.0, "castanets: sharp transients (pre-echo)"),
    ("sqam35_glockenspiel", "sqam/35.flac", 0.0, "glockenspiel: tonal, transients"),
    ("sqam40_harpsichord", "sqam/40.flac", 0.0, "harpsichord: dense harmonics, attacks"),
    ("sqam11_doublebass", "sqam/11.flac", 0.0, "double bass: low end"),
    ("sqam44_soprano", "sqam/44.flac", 0.0, "soprano voice"),
    ("sqam49_female_speech", "sqam/49.flac", 0.0, "female speech (English)"),
    ("sqam50_male_speech", "sqam/50.flac", 0.0, "male speech (English)"),
    ("sqam57_organ_bach", "sqam/57.flac", 0.0, "organ (Bach): sustained, wide spectrum"),
    ("sqam58_guitar", "sqam/58.flac", 0.0, "guitar (Sarasate): plucked"),
    ("sqam60_piano", "sqam/60.flac", 0.0, "piano (Schubert)"),
    ("sqam64_choir", "sqam/64.flac", 0.0, "choir (Orff)"),
    ("sqam65_orchestra", "sqam/65.flac", 0.0, "orchestra (R. Strauss)"),
    ("sqam69_abba", "sqam/69.flac", 0.0, "pop (ABBA)"),
    ("sqam70_rabbitt", "sqam/70.flac", 0.0, "pop/country (Eddie Rabbitt)"),
    ("km_volatile_reaction", "incompetech/Volatile_Reaction.mp3", 60.0, "rock/metal, distorted guitars"),
    ("km_raving_energy", "incompetech/Raving_Energy.mp3", 60.0, "techno, deep bass"),
    ("km_werq", "incompetech/Werq.mp3", 60.0, "electronic funk, bass"),
    ("km_cut_and_run", "incompetech/Cut_and_Run.mp3", 60.0, "electronic, drums"),
    ("km_gonna_start", "incompetech/Gonna_Start.mp3", 60.0, "reggae/hip-hop beat"),
    ("km_vibing_over_venus", "incompetech/Vibing_Over_Venus.mp3", 60.0, "jazz lounge"),
    ("mars_quiet", "mars/mars.ogg", 35.0, "orchestra (Holst, Mars): pianissimo ostinato, about 35 dB below the climax"),
    ("mars_loud", "mars/mars.ogg", 71.0, "orchestra (Holst, Mars): the swell to full orchestra, strings, brass, percussion"),
]


def main():
    args = sys.argv[1:]
    flac_dir = prefix = None
    while args and args[0] in ("--flac", "--only") and len(args) > 1:
        if args[0] == "--flac":
            flac_dir = args[1]
        else:
            prefix = args[1]
        args = args[2:]
    if len(args) == 3 and args[0] == "--excerpts":
        expand(args[1], args[2], verbose=True)
        return
    data, out = args
    os.makedirs(out, exist_ok=True)
    for name, src, start, _ in ITEMS:
        if prefix and not name.startswith(prefix):
            continue
        path = os.path.join(data, src)
        if src.endswith(".raw"):
            inp = ["-f", "s16le", "-ar", "48000", "-ac", "2", "-ss", str(start), "-t", str(DUR), "-i", path]
        else:
            inp = ["-ss", str(start), "-t", str(DUR), "-i", path]
        base = ["ffmpeg", "-v", "error", "-y"] + inp + [
            "-af", "aresample=resampler=soxr:precision=28", "-ar", "48000", "-ac", "2", "-map_metadata", "-1"]
        subprocess.run(base + ["-f", "s16le", os.path.join(out, name + ".raw")], check=True)
        subprocess.run(base + ["-c:a", "pcm_s16le", os.path.join(out, name + ".wav")], check=True)
        if flac_dir:
            os.makedirs(flac_dir, exist_ok=True)
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", "48000", "-ac", "2", "-i",
                            os.path.join(out, name + ".raw"), "-c:a", "flac", "-compression_level", "12",
                            os.path.join(flac_dir, name + ".flac")], check=True)
        print(name)


def expand(excerpts, out, verbose=False):
    """Turns committed FLAC excerpts (48 kHz s16 stereo, lossless) into the .raw and .wav of every item."""
    os.makedirs(out, exist_ok=True)
    for f in sorted(os.listdir(excerpts)):
        if not f.endswith(".flac"):
            continue
        name = f[:-5]
        src = os.path.join(excerpts, f)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", src, "-f", "s16le", os.path.join(out, name + ".raw")],
                       check=True)
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "s16le", "-ar", "48000", "-ac", "2", "-i",
                        os.path.join(out, name + ".raw"), "-c:a", "pcm_s16le", os.path.join(out, name + ".wav")],
                       check=True)
        if verbose:
            print(name)


if __name__ == "__main__":
    main()
