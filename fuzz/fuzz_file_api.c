#include "zip.h"
#include <dirent.h>
#include <ftw.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define _XOPEN_SOURCE 700

/*
 * Fuzzes the file-backed API surface that the in-memory harnesses never
 * reach: file open + per-entry iteration, callback extraction to disk
 * (sandboxed in a subdirectory: a path traversal bug would not crash on its
 * own, so anything appearing next to the sandbox aborts), file-backed
 * deletion through the 'd' mode, stdio delete/rewrite branches, and the
 * C FILE stream API.
 *
 * Disk impact is bounded: the input is capped at 1MB, extraction is skipped
 * when the archive declares more than 16MB of uncompressed content in total
 * (a zip bomb only exercises the caller's responsibility, not new library
 * code), and everything extracted is removed again before return.
 */

static int on_extract_entry(const char *filename, void *arg) {
  (void)filename;
  (void)arg;
  return 0;
}

static int remove_tree_callback(const char *fpath, const struct stat *sb,
                                int typeflag, struct FTW *ftwbuf) {
  (void)sb;
  (void)typeflag;
  (void)ftwbuf;
  /* FTW_DEPTH walks children before the parent: remove() unlinks files and
   * symlinks, and rmdir's an emptied directory. */
  return remove(fpath) == 0 ? 0 : -1;
}

static void remove_tree(const char *dir) {
  /* extraction creates nested directories (zip_mkpath), so walk the tree
   * depth-first instead of unlinking a single level */
  nftw(dir, remove_tree_callback, 16, FTW_DEPTH | FTW_PHYS);
}

static void iterate_entries(struct zip_t *z) {
  const ssize_t total = zip_entries_total(z);
  const ssize_t limit = total < 0 ? 0 : (total > 64 ? 64 : total);
  for (ssize_t i = 0; i < limit; i++) {
    if (0 != zip_entry_openbyindex(z, (size_t)i)) {
      continue;
    }
    (void)zip_entry_name(z);
    (void)zip_entry_isdir(z);
    (void)zip_entry_issymlink(z);
    (void)zip_entry_size(z);
    (void)zip_entry_crc32(z);
    /* the library allocates the declared uncompressed size up front on the
     * read paths; skip entries declaring absurd sizes */
    if (zip_entry_uncomp_size(z) <= (8u * 1024u * 1024u)) {
      void *b = NULL;
      size_t bs = 0;
      (void)zip_entry_read(z, &b, &bs);
      free(b);
    }
    zip_entry_close(z);
  }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, const size_t size) {
  /* Discard inputs larger than 1MB. */
  static const size_t MaxSize = 1024 * 1024;
  if (size < 8 || size > MaxSize) {
    return 0;
  }
  const int level = (int)(data[0] % 10u);

  char zdir[] = "/tmp/zipfz_dir_XXXXXX";
  char zfile[] = "/tmp/zipfz_arc_XXXXXX";
  if (NULL == mkdtemp(zdir)) {
    return 0;
  }
  const int fd = mkstemp(zfile);
  if (fd < 0) {
    rmdir(zdir);
    return 0;
  }
  const ssize_t wr = write(fd, data, size);
  close(fd);
  if (wr != (ssize_t)size) {
    unlink(zfile);
    rmdir(zdir);
    return 0;
  }

  /* file-backed open + per-entry read surface */
  int errnum = 0;
  struct zip_t *zip = zip_openwitherror(zfile, level, 'r', &errnum);
  if (zip) {
    const ssize_t total = zip_entries_total(zip);
    const ssize_t limit = total < 0 ? 0 : (total > 64 ? 64 : total);
    uint64_t declared_total = 0;
    for (ssize_t i = 0; i < limit; i++) {
      if (0 != zip_entry_openbyindex(zip, (size_t)i)) {
        continue;
      }
      (void)zip_entry_name(zip);
      (void)zip_entry_isdir(zip);
      (void)zip_entry_issymlink(zip);
      declared_total += zip_entry_uncomp_size(zip);
      void *buf = NULL;
      size_t bufsize = 0;
      /* skip reads of entries declaring absurd sizes: the library allocates
       * the declared uncompressed size up front */
      if (zip_entry_uncomp_size(zip) <= (8u * 1024u * 1024u)) {
        (void)zip_entry_read(zip, &buf, &bufsize);
      }
      free(buf);
      zip_entry_close(zip);
    }
    (void)zip_is64(zip);
    uint64_t ofs = 0;
    (void)zip_offset(zip, &ofs);
    zip_close(zip);

    /* extraction to disk through the traversal defenses (name
     * normalization, climbing-name rejection, symlink escape-depth checks):
     * a traversal bug would write outside the sandbox without crashing, so
     * extract into a sandbox subdirectory and abort if anything shows up
     * next to it. Bounded by the declared total uncompressed size. */
    if (declared_total <= (16u * 1024u * 1024u)) {
      char outdir[1080];
      snprintf(outdir, sizeof(outdir), "%s/out", zdir);
      (void)zip_extract(zfile, outdir, on_extract_entry, NULL);

      /* only the sandbox subdirectory may exist in the temp directory */
      DIR *d = opendir(zdir);
      if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
          if (0 == strcmp(e->d_name, ".") || 0 == strcmp(e->d_name, "..") ||
              0 == strcmp(e->d_name, "out")) {
            continue;
          }
          /* escaped the sandbox subdirectory */
          abort();
        }
        closedir(d);
      }
    }
  }

  remove_tree(zdir);

  /* stdio write + file-backed delete via the 'd' mode + re-read.
   * zip_entries_delete needs a delete-mode handle: on a 'w'-mode handle it
   * fails with ZIP_EFREAD and nothing is deleted. */
  char zfile2[] = "/tmp/zipfz_out_XXXXXX";
  const int fd2 = mkstemp(zfile2);
  if (fd2 >= 0) {
    close(fd2);
    int werr = 0;
    struct zip_t *wz = zip_openwitherror(zfile2, level, 'w', &werr);
    if (wz) {
      if (0 == zip_entry_open(wz, "a")) {
        (void)zip_entry_write(wz, data, size);
        (void)zip_entry_close(wz);
      }
      if (0 == zip_entry_open(wz, "b")) {
        (void)zip_entry_write(wz, data, size / 2u);
        (void)zip_entry_close(wz);
      }
      zip_close(wz);
    }

    int derr = 0;
    struct zip_t *dz = zip_openwitherror(zfile2, level, 'd', &derr);
    if (dz) {
      char *names[1];
      names[0] = strdup("a");
      if (names[0]) {
        (void)zip_entries_delete(dz, names, 1);
        free(names[0]);
      }
      zip_close(dz);
    }

    int rerr = 0;
    struct zip_t *rz = zip_openwitherror(zfile2, 0, 'r', &rerr);
    if (rz) {
      iterate_entries(rz);
      zip_close(rz);
    }
    unlink(zfile2);
  }

  /* C FILE stream API over the same archive */
  FILE *fp = fopen(zfile, "rb");
  if (fp) {
    struct zip_t *cz = zip_cstream_open(fp, 0, 'r');
    if (cz) {
      iterate_entries(cz);
      zip_cstream_close(cz); /* documented: does not close fp */
    }
    fclose(fp);
  }

  unlink(zfile);
  return 0;
}
