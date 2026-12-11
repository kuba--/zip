cd $SRC/zip

cmake -S . -B build -DCMAKE_C_COMPILER_WORKS=1 -DZIP_BUILD_FUZZ=ON && cmake --build build --target install

# Pack the seed corpus for fuzz_file_api: the file-backed surface (open,
# iterate, extract-to-disk through the traversal defenses, stdio rewrite)
# needs structurally valid archives, which mutation does not synthesize
# unseeded within the gate window.
if [ -n "${OUT:-}" ] && [ -n "${SRC:-}" ]; then
  python3 - <<'EOF'
import glob, os, zipfile
seeds = glob.glob(os.path.join(os.environ['SRC'], 'zip', 'fuzz',
                               'seedcorpus', 'fuzz_file_api', '*'))
if seeds:
    out = os.path.join(os.environ['OUT'], 'fuzz_file_api_seed_corpus.zip')
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_STORED) as z:
        for f in seeds:
            z.write(f, os.path.basename(f))
EOF
fi
