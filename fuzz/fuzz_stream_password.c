#include "zip.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/*
 * Fuzzes the password (legacy ZipCrypto) code paths of the in-memory API:
 *
 *  - read side: opens attacker-controlled bytes as an encrypted archive with
 *    a fuzzer-chosen password and drives the whole read surface per entry
 *    (stat getters, whole-entry read, no-allocation reads with and without an
 *    offset, callback extraction), which routes through the library's own
 *    decrypt-and-inflate reimplementation;
 *  - write side: writes attacker bytes into a new encrypted archive, copies
 *    the archive out, reopens it with the same password and checks that the
 *    round trip reproduces the payload byte for byte.
 *
 * Properties are checked with explicit abort() (not assert()), because the
 * fuzz build defines NDEBUG and compiles assert() out.
 */

/* Bounded extraction sink: accumulate chunk sizes, abort past the cap. */
struct sink {
  size_t total;
};

static size_t on_extract_chunk(void *arg, uint64_t offset, const void *buf,
                               size_t bufsize) {
  struct sink *s = (struct sink *)arg;
  (void)offset;
  (void)buf;
  s->total += bufsize;
  /* returning something other than the consumed size aborts extraction */
  return s->total > (512u * 1024u) ? 0 : bufsize;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, const size_t size) {
  /* Discard inputs larger than 1MB. */
  static const size_t MaxSize = 1024 * 1024;
  if (size < 16 || size > MaxSize) {
    return 0;
  }

  const uint8_t pwlen = (uint8_t)(data[0] % 65u);
  const int level = (int)(data[1] % 10u);
  if ((size_t)pwlen + 4 > size) {
    return 0;
  }

  char pw[65];
  memcpy(pw, data + 1, pwlen);
  pw[pwlen] = '\0';

  const char *archive = (const char *)(data + 1 + pwlen);
  const size_t asize = size - 1 - (size_t)pwlen;

  /* Read side: attacker bytes as an encrypted archive. */
  struct zip_t *zip =
      zip_stream_open_with_password(archive, asize, level, 'r', pw);
  if (zip) {
    const ssize_t total = zip_entries_total(zip);
    const ssize_t limit = total < 0 ? 0 : (total > 64 ? 64 : total);
    for (ssize_t i = 0; i < limit; i++) {
      if (0 != zip_entry_openbyindex(zip, (size_t)i)) {
        continue;
      }
      const char *name = zip_entry_name(zip);
      (void)zip_entry_isdir(zip);
      (void)zip_entry_issymlink(zip);
      (void)zip_entry_size(zip);
      (void)zip_entry_uncomp_size(zip);
      (void)zip_entry_comp_size(zip);
      (void)zip_entry_crc32(zip);
      (void)zip_entry_dir_offset(zip);
      (void)zip_entry_header_offset(zip);
      if (NULL != name) {
        /* copy before reopening: _zip_entry_open frees the handle-owned name
         * before consuming the argument (see
         * reports/zip/findings/p1-uaf-entryname-alias/FINDING.md) */
        char *namecopy = strdup(name);
        if (NULL != namecopy) {
          (void)zip_entry_opencasesensitive(zip, namecopy);
          free(namecopy);
        }
      }

      struct sink s = {0};
      void *buf = NULL;
      size_t bufsize = 0;
      /* the library allocates the declared uncompressed size up front on the
       * read paths; skip entries declaring absurd sizes (see
       * reports/zip/findings/p2-oom-declared-uncomp-size/FINDING.md) */
      if (zip_entry_uncomp_size(zip) <= (8u * 1024u * 1024u)) {
        (void)zip_entry_extract(zip, on_extract_chunk, &s);

        (void)zip_entry_read(zip, &buf, &bufsize);

        char nobuf[256];
        (void)zip_entry_noallocread(zip, nobuf, sizeof(nobuf));
        (void)zip_entry_noallocreadwithoffset(zip, (size_t)(data[2] & 0x7Fu),
                                              sizeof(nobuf) / 2u, nobuf);
      }
      free(buf);

      zip_entry_close(zip);
    }
    zip_close(zip);
  }

  /* Write side: encrypt-then-decrypt round trip property. */
  {
    struct zip_t *wz = zip_stream_open_with_password(NULL, 0, level, 'w', pw);
    if (wz) {
      if (0 == zip_entry_open(wz, "fz")) {
        (void)zip_entry_write(wz, data, size);
        (void)zip_entry_close(wz);
      }
      void *outbuf = NULL;
      size_t outbufsize = 0;
      (void)zip_stream_copy(wz, &outbuf, &outbufsize);
      zip_stream_close(wz);

      if (NULL != outbuf) {
        struct zip_t *rz = zip_stream_open_with_password(
            (const char *)outbuf, outbufsize, 0, 'r', pw);
        if (rz) {
          if (0 == zip_entry_openbyindex(rz, 0)) {
            void *back = NULL;
            size_t backsize = 0;
            (void)zip_entry_read(rz, &back, &backsize);
            /* The archive was produced by the library itself with the same
             * password: the round trip must reproduce the payload. */
            if (NULL == back || backsize != size ||
                0 != memcmp(back, data, size)) {
              abort();
            }
            free(back);
            zip_entry_close(rz);
          }
          zip_close(rz);
        }
        free(outbuf);
      }
    }
  }

  return 0;
}
