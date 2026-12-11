cd $SRC/zip

cmake -S . -B build -DCMAKE_C_COMPILER_WORKS=1 -DZIP_BUILD_FUZZ=ON && cmake --build build --target install

# Pack one seed-corpus archive per harness from the single shared seed
# directory: the harnesses drive the parse/verify/rewrite machinery, which
# needs structurally valid archives (EOCD + central directory + per-entry
# headers) that blind mutation does not synthesize on its own.
# fuzz_stream_password is intentionally absent: its input framing is
# [password length][password][archive], so the raw checked-in archives
# cannot reach its parser (the leading bytes would be read as a password),
# and the encrypted seed's password is not part of the input; its write-side
# round trip already exercises encrypt+decrypt on every input.
if [ -n "${OUT:-}" ] && [ -n "${SRC:-}" ]; then
  for t in fuzz_file_api fuzz_surgery; do
    python3 -c 'import glob, os, sys, zipfile
seeds = glob.glob(os.path.join(os.environ["SRC"], "zip", "fuzz",
                               "seedcorpus", "*"))
out = os.path.join(os.environ["OUT"], sys.argv[1] + "_seed_corpus.zip")
with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
    for f in seeds:
        z.write(f, os.path.basename(f))' "$t"
  done
fi
