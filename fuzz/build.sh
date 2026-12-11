cd $SRC/zip

cmake -S . -B build -DCMAKE_C_COMPILER_WORKS=1 -DZIP_BUILD_FUZZ=ON && cmake --build build --target install

# Pack the seed corpus for fuzz_surgery: the entry-deletion machinery sits
# behind EOCD/central-directory/offset consistency, which coverage-guided
# mutation does not synthesize unseeded (150 s probe: cov 77 unseeded vs the
# machinery reached within seconds from these seeds).
if [ -n "${OUT:-}" ] && [ -n "${SRC:-}" ]; then
  python3 - <<'EOF'
import glob, os, zipfile
seeds = glob.glob(os.path.join(os.environ['SRC'], 'zip', 'fuzz',
                               'seedcorpus', 'fuzz_surgery', '*'))
if seeds:
    out = os.path.join(os.environ['OUT'], 'fuzz_surgery_seed_corpus.zip')
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_STORED) as z:
        for f in seeds:
            z.write(f, os.path.basename(f))
EOF
fi
