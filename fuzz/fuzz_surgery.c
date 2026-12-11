#include "zip.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/*
 * Fuzzes the in-memory archive-rewrite surface: zip_entries_delete and
 * zip_entries_deletebyindex run the offset-ordered KEEP/DELETE/MOVE surgery
 * (local-header re-basing including zip64, central-directory deletion,
 * archive-size adjustment) over fully attacker-controlled bytes. Deletion
 * runs on a handle opened with the documented 'd' (delete) stream mode, and
 * the rewritten archive is copied out and re-parsed so structural corruption
 * introduced by the rewrite is observed through a second parse+read pass.
 */

int LLVMFuzzerTestOneInput(const uint8_t *data, const size_t size) {
  /* Discard inputs larger than 1MB. */
  static const size_t MaxSize = 1024 * 1024;
  if (size < 8 || size > MaxSize) {
    return 0;
  }

  /* Read/iterate pass over a plain reader handle (no writer state). */
  struct zip_t *zip = zip_stream_open((const char *)data, size, 0, 'r');
  if (zip) {
    const ssize_t total = zip_entries_total(zip);
    const ssize_t limit = total < 0 ? 0 : (total > 64 ? 64 : total);
    for (ssize_t i = 0; i < limit; i++) {
      if (0 == zip_entry_openbyindex(zip, (size_t)i)) {
        const char *nm = zip_entry_name(zip);
        (void)nm;
        (void)zip_entry_size(zip);
        zip_entry_close(zip);
      }
    }
    zip_close(zip);
  }

  /* Surgery pass on the documented 'd' (delete) stream mode handle. */
  struct zip_t *del = zip_stream_open((const char *)data, size, 0, 'd');
  if (NULL == del) {
    return 0;
  }

  const ssize_t total = zip_entries_total(del);
  if (total <= 0) {
    /* 'd'-mode handles must always be closed with zip_stream_close: the
     * delete-mode writer state it owns is freed there (see
     * reports/zip/findings/p2-leak-zipclose-dmode/FINDING.md) */
    zip_stream_close(del);
    return 0;
  }
  const size_t n = (size_t)(total > 128 ? 128 : total);

  if (data[0] & 1u) {
    /* delete by index: up to three fuzzer-chosen indices (duplicates kept) */
    size_t idx[3];
    const size_t len = 1u + (size_t)(data[1] % 3u);
    for (size_t j = 0; j < len; j++) {
      idx[j] = (size_t)data[2u + j] % n;
    }
    (void)zip_entries_deletebyindex(del, idx, len);
  } else {
    /* delete by name: names taken from the archive's own entries */
    char *names[3];
    size_t len = 0;
    for (size_t j = 0; j < 3u; j++) {
      const size_t pick = (size_t)data[1u + j] % n;
      if (0 == zip_entry_openbyindex(del, pick)) {
        const char *nm = zip_entry_name(del);
        if (NULL != nm && 0 != strlen(nm)) {
          names[len] = strdup(nm);
          if (NULL != names[len]) {
            len++;
          }
        }
        zip_entry_close(del);
      }
    }
    if (len > 0) {
      (void)zip_entries_delete(del, names, len);
    }
    for (size_t j = 0; j < len; j++) {
      free(names[j]);
    }
  }

  (void)zip_is64(del);
  uint64_t ofs = 0;
  (void)zip_offset(del, &ofs);

  /* copy the rewritten archive out and re-parse it */
  void *outbuf = NULL;
  size_t outbufsize = 0;
  (void)zip_stream_copy(del, &outbuf, &outbufsize);
  /* zip_stream_close releases the delete-mode working copy the library owns
   * (see reports/zip/findings/p2-leak-zipclose-dmode/FINDING.md) */
  zip_stream_close(del);

  if (NULL != outbuf) {
    struct zip_t *chk = zip_stream_open((const char *)outbuf, outbufsize, 0, 'r');
    if (chk) {
      const ssize_t t2 = zip_entries_total(chk);
      const ssize_t lim = t2 < 0 ? 0 : (t2 > 64 ? 64 : t2);
      for (ssize_t i = 0; i < lim; i++) {
        if (0 == zip_entry_openbyindex(chk, (size_t)i)) {
          void *b = NULL;
          size_t bs = 0;
          /* skip reads of entries declaring absurd sizes: the library
           * allocates the declared uncompressed size up front (see
           * reports/zip/findings/p2-oom-declared-uncomp-size/FINDING.md) */
          if (zip_entry_uncomp_size(chk) <= (8u * 1024u * 1024u)) {
            (void)zip_entry_read(chk, &b, &bs);
          }
          free(b);
          zip_entry_close(chk);
        }
      }
      zip_close(chk);
    }
    free(outbuf);
  }

  return 0;
}
