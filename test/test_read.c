#include <stdio.h>
#include <stdlib.h>

#include <zip.h>

#include "minunit.h"

#if defined(_WIN32) || defined(_WIN64)
#include <io.h>

#define MKTEMP _mktemp
#else
#define MKTEMP mkstemp
#endif

static char ZIPNAME[L_tmpnam + 1] = {0};

#define CRC32DATA1 2220805626
#define TESTDATA1 "Some test data 1...\0"

#define TESTDATA2 "Some test data 2...\0"
#define CRC32DATA2 2532008468

void test_setup(void) {
  strncpy(ZIPNAME, "z-XXXXXX\0", L_tmpnam);
  MKTEMP(ZIPNAME);

  struct zip_t *zip = zip_open(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w');

  zip_entry_open(zip, "test/test-1.txt");
  zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1));
  zip_entry_close(zip);

  zip_entry_open(zip, "test\\test-2.txt");
  zip_entry_write(zip, TESTDATA2, strlen(TESTDATA2));
  zip_entry_close(zip);

  zip_entry_open(zip, "test\\empty/");
  zip_entry_close(zip);

  zip_entry_open(zip, "empty/");
  zip_entry_close(zip);

  zip_entry_open(zip, "dotfiles/.test");
  zip_entry_write(zip, TESTDATA2, strlen(TESTDATA2));
  zip_entry_close(zip);

  zip_close(zip);
}

void test_teardown(void) { remove(ZIPNAME); }

MU_TEST(test_read) {
  char *buf = NULL;
  ssize_t bufsize;
  size_t buftmp;

  struct zip_t *zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(1, zip_is64(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  mu_assert_int_eq(strlen(TESTDATA1), zip_entry_size(zip));
  mu_check(CRC32DATA1 == zip_entry_crc32(zip));
  bufsize = zip_entry_read(zip, (void **)&buf, &buftmp);
  mu_assert_int_eq(strlen(TESTDATA1), bufsize);
  mu_assert_int_eq((size_t)bufsize, buftmp);
  mu_assert_int_eq(0, strncmp(buf, TESTDATA1, bufsize));
  mu_assert_int_eq(0, zip_entry_close(zip));
  free(buf);
  buf = NULL;

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-2.txt"));
  mu_assert_int_eq(strlen(TESTDATA2), zip_entry_size(zip));
  mu_check(CRC32DATA2 == zip_entry_crc32(zip));
  bufsize = zip_entry_read(zip, (void **)&buf, NULL);
  mu_assert_int_eq(strlen(TESTDATA2), (size_t)bufsize);
  mu_assert_int_eq(0, strncmp(buf, TESTDATA2, (size_t)bufsize));
  mu_assert_int_eq(0, zip_entry_close(zip));
  free(buf);
  buf = NULL;

  mu_assert_int_eq(0, zip_entry_open(zip, "test/empty/"));
  mu_assert_int_eq(0, strcmp(zip_entry_name(zip), "test/empty/"));
  mu_assert_int_eq(0, zip_entry_size(zip));
  mu_assert_int_eq(0, zip_entry_crc32(zip));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_noallocread) {
  ssize_t bufsize;
  size_t buftmp = strlen(TESTDATA2);
  char *buf = calloc(buftmp, sizeof(char));

  struct zip_t *zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(1, zip_is64(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-2.txt"));
  bufsize = zip_entry_noallocread(zip, (void *)buf, buftmp);
  mu_assert_int_eq(buftmp, (size_t)bufsize);
  mu_assert_int_eq(0, strncmp(buf, TESTDATA2, buftmp));
  mu_assert_int_eq(0, zip_entry_close(zip));
  free(buf);
  buf = NULL;

  buftmp = strlen(TESTDATA1);
  buf = calloc(buftmp, sizeof(char));
  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  bufsize = zip_entry_noallocread(zip, (void *)buf, buftmp);
  mu_assert_int_eq(buftmp, (size_t)bufsize);
  mu_assert_int_eq(0, strncmp(buf, TESTDATA1, buftmp));
  mu_assert_int_eq(0, zip_entry_close(zip));
  free(buf);
  buf = NULL;

  buftmp = strlen(TESTDATA2);
  buf = calloc(buftmp, sizeof(char));
  mu_assert_int_eq(0, zip_entry_open(zip, "dotfiles/.test"));
  bufsize = zip_entry_noallocread(zip, (void *)buf, buftmp);
  mu_assert_int_eq(buftmp, (size_t)bufsize);
  mu_assert_int_eq(0, strncmp(buf, TESTDATA2, buftmp));
  mu_assert_int_eq(0, zip_entry_close(zip));
  free(buf);
  buf = NULL;

  zip_close(zip);
}

MU_TEST(test_noallocreadwithoffset) {
  size_t expected_size = strlen(TESTDATA2);
  char *expected_data = calloc(expected_size, sizeof(char));

  struct zip_t *zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(1, zip_is64(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-2.txt"));
  {
    zip_entry_noallocread(zip, (void *)expected_data, expected_size);

    // Read the file in different chunk sizes
    for (size_t i = 1; i <= expected_size; ++i) {
      size_t buflen = i;
      char *tmpbuf = calloc(buflen, sizeof(char));

      for (size_t j = 0; j < expected_size; ++j) {
        // we test starting from different offsets, to make sure we hit the
        // "unaligned" code path
        size_t offset = j;
        while (offset < expected_size) {

          ssize_t nread =
              zip_entry_noallocreadwithoffset(zip, offset, buflen, tmpbuf);

          mu_assert(nread <= buflen, "too many bytes read");
          mu_assert(0u != nread, "no bytes read");

          // check the data
          for (ssize_t j = 0; j < nread; ++j) {
            mu_assert_int_eq(expected_data[offset + j], tmpbuf[j]);
          }

          offset += nread;
        }
      }
      free(tmpbuf);
      tmpbuf = NULL;
    }
  }
  mu_assert_int_eq(0, zip_entry_close(zip));

  free(expected_data);
  expected_data = NULL;

  zip_close(zip);
}

MU_TEST(test_noallocreadwithoffset_corrupt) {
  // Build a multi-entry in-memory archive, then corrupt the first entry's local
  // header filename length (offset 26) so its data offset no longer lines up
  // with its compressed bytes while still pointing inside the archive. Before
  // the fix this made zip_entry_noallocreadwithoffset loop forever on the
  // memory-backed stream; it must now return instead of hanging.
  char *abuf = NULL;
  size_t asize = 0;
  char big[5000];
  size_t i;

  struct zip_t *zw =
      zip_stream_open(NULL, 0, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w');
  mu_check(zw != NULL);
  zip_entry_open(zw, "a/b.txt");
  zip_entry_write(zw, TESTDATA1, strlen(TESTDATA1));
  zip_entry_close(zw);
  zip_entry_open(zw, "c.bin");
  for (i = 0; i < sizeof(big); ++i) {
    big[i] = (char)(i * 7 + 3);
  }
  zip_entry_write(zw, big, sizeof(big));
  zip_entry_close(zw);
  zip_stream_copy(zw, (void **)&abuf, &asize);
  zip_stream_close(zw);

  mu_check(abuf != NULL);
  mu_check(asize > 28);
  abuf[26] = (char)0xA5;

  struct zip_t *zr = zip_stream_open(abuf, asize, 0, 'r');
  if (zr != NULL) {
    if (zip_entry_openbyindex(zr, 0) == 0) {
      unsigned char out[64];
      ssize_t n = zip_entry_noallocreadwithoffset(zr, 0, sizeof(out), out);
      mu_check(n <= (ssize_t)sizeof(out));
      zip_entry_close(zr);
    }
    zip_stream_close(zr);
  }
  free(abuf);
}

MU_TEST(test_noallocreadwithoffset_hugesize) {
  // A size large enough that offset + size wraps around size_t must still be
  // clamped to the bytes remaining in the entry. Before the fix the wrapped
  // sum skipped the clamp and the memcpy ran with the huge size, overrunning
  // the buffer; the read must now be bounded by the entry size.
  size_t entry_size = strlen(TESTDATA2);
  size_t offset = 4;
  char *buf = calloc(entry_size, sizeof(char));

  struct zip_t *zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-2.txt"));
  ssize_t nread = zip_entry_noallocreadwithoffset(zip, offset, (size_t)-1, buf);
  mu_assert_int_eq(entry_size - offset, (size_t)nread);
  mu_assert_int_eq(0, strncmp(buf, TESTDATA2 + offset, (size_t)nread));
  mu_assert_int_eq(0, zip_entry_close(zip));

  free(buf);
  zip_close(zip);
}

static void dz_put16(unsigned char *b, unsigned v) {
  b[0] = (unsigned char)(v & 0xff);
  b[1] = (unsigned char)((v >> 8) & 0xff);
}

static void dz_put32(unsigned char *b, unsigned long v) {
  b[0] = (unsigned char)(v & 0xff);
  b[1] = (unsigned char)((v >> 8) & 0xff);
  b[2] = (unsigned char)((v >> 16) & 0xff);
  b[3] = (unsigned char)((v >> 24) & 0xff);
}

static void dz_put64(unsigned char *b, unsigned long long v) {
  int i;
  for (i = 0; i < 8; ++i) {
    b[i] = (unsigned char)((v >> (8 * i)) & 0xff);
  }
}

MU_TEST(test_open_zero_comp_size_rejected) {
  // A central-directory header that declares 4000 uncompressed bytes and 0
  // compressed bytes. miniz refuses that pairing only when neither size field
  // holds the zip64 sentinel, so carrying the real values in a zip64
  // extended-information field gets the entry past the reader. Its extractors
  // then short-circuit the zero compressed size and return success without
  // touching the output: before the fix zip_entry_read handed back 4000 bytes
  // of untouched heap and zip_entry_noallocread reported 4000 bytes into a
  // 16-byte buffer it never wrote. Opening the entry must fail instead.
  unsigned char arc[160];
  size_t pos = 0, cd, cds, i;
  const char *name = "a.txt";
  size_t nl = 5;
  unsigned char out[16];

  memset(arc + pos, 0, 30);
  dz_put32(arc + pos + 0, 0x04034b50UL);
  dz_put16(arc + pos + 4, 20);
  dz_put32(arc + pos + 18, 5);
  dz_put32(arc + pos + 22, 5);
  dz_put16(arc + pos + 26, (unsigned)nl);
  pos += 30;
  memcpy(arc + pos, name, nl);
  pos += nl;
  for (i = 0; i < 5; ++i) {
    arc[pos++] = 'x';
  }

  cd = pos;
  memset(arc + pos, 0, 46);
  dz_put32(arc + pos + 0, 0x02014b50UL);
  dz_put16(arc + pos + 4, 0x0014);
  dz_put16(arc + pos + 6, 20);
  dz_put32(arc + pos + 20, 0xFFFFFFFFUL); /* compressed size sentinel */
  dz_put32(arc + pos + 24, 0xFFFFFFFFUL); /* uncompressed size sentinel */
  dz_put16(arc + pos + 28, (unsigned)nl);
  dz_put16(arc + pos + 30, 20); /* extra field length */
  dz_put32(arc + pos + 42, 0);
  pos += 46;
  memcpy(arc + pos, name, nl);
  pos += nl;
  dz_put16(arc + pos + 0, 0x0001); /* zip64 extended information */
  dz_put16(arc + pos + 2, 16);
  dz_put64(arc + pos + 4, 4000); /* real uncompressed size */
  dz_put64(arc + pos + 12, 0);   /* real compressed size */
  pos += 20;
  cds = pos - cd;

  memset(arc + pos, 0, 22);
  dz_put32(arc + pos + 0, 0x06054b50UL);
  dz_put16(arc + pos + 8, 1);
  dz_put16(arc + pos + 10, 1);
  dz_put32(arc + pos + 12, (unsigned long)cds);
  dz_put32(arc + pos + 16, (unsigned long)cd);
  pos += 22;

  struct zip_t *zip = zip_stream_open((const char *)arc, pos, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(1, (int)zip_entries_total(zip));

  mu_assert_int_eq(ZIP_ENOHDR, zip_entry_openbyindex(zip, 0));
  mu_check(zip_entry_name(zip) == NULL);
  mu_assert_int_eq(ZIP_ENOHDR, zip_entry_open(zip, "a.txt"));
  mu_check(zip_entry_name(zip) == NULL);

  // with no entry open the readers report ZIP_ENOENT rather than a size for
  // bytes that were never produced
  mu_assert_int_eq(ZIP_ENOENT,
                   (int)zip_entry_noallocread(zip, out, sizeof(out)));

  zip_stream_close(zip);

  // a legitimate empty entry keeps both sizes at zero and must still open
  struct zip_t *zw = zip_stream_open(NULL, 0, 0, 'w');
  mu_check(zw != NULL);
  mu_assert_int_eq(0, zip_entry_open(zw, "empty.txt"));
  mu_assert_int_eq(0, zip_entry_close(zw));
  char *abuf = NULL;
  size_t asize = 0;
  mu_check(zip_stream_copy(zw, (void **)&abuf, &asize) > 0);
  zip_stream_close(zw);

  struct zip_t *zr = zip_stream_open(abuf, asize, 0, 'r');
  mu_check(zr != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zr, 0));
  mu_assert_int_eq(0, (int)zip_entry_uncomp_size(zr));
  mu_assert_int_eq(0, zip_entry_close(zr));
  zip_stream_close(zr);
  free(abuf);
}

MU_TEST(test_noallocread_dir_entry_rejected) {
  // A directory-named DEFLATE entry that declares a large uncompressed size but
  // stores almost no data. miniz's extractor short-circuits a directory entry
  // and returns success without writing the caller's buffer or testing its
  // size, so before the fix zip_entry_noallocread reported the declared size
  // (far larger than the 16-byte buffer) and zip_entry_noallocreadwithoffset
  // copied out of an unwritten heap block. Both must reject the entry now, the
  // same way zip_entry_read and zip_entry_fread already do.
  unsigned char arc[128];
  size_t pos = 0, cd, cds, i;
  const char *name = "a/";
  size_t nl = 2;
  unsigned long cs = 8;
  unsigned long us = 1000000UL;
  unsigned char out[16];

  memset(arc + pos, 0, 30);
  dz_put32(arc + pos + 0, 0x04034b50UL);
  dz_put16(arc + pos + 4, 20);
  dz_put16(arc + pos + 8, 8); /* method: deflate */
  dz_put32(arc + pos + 18, cs);
  dz_put32(arc + pos + 22, us);
  dz_put16(arc + pos + 26, (unsigned)nl);
  pos += 30;
  memcpy(arc + pos, name, nl);
  pos += nl;
  for (i = 0; i < cs; ++i) {
    arc[pos++] = 0;
  }

  cd = pos;
  memset(arc + pos, 0, 46);
  dz_put32(arc + pos + 0, 0x02014b50UL);
  dz_put16(arc + pos + 4, 0x0014);
  dz_put16(arc + pos + 6, 20);
  dz_put16(arc + pos + 10, 8);
  dz_put32(arc + pos + 20, cs);
  dz_put32(arc + pos + 24, us);
  dz_put16(arc + pos + 28, (unsigned)nl);
  dz_put32(arc + pos + 38, 0x41ED0010UL); /* dir mode + DOS dir bit */
  dz_put32(arc + pos + 42, 0);
  pos += 46;
  memcpy(arc + pos, name, nl);
  pos += nl;
  cds = pos - cd;

  memset(arc + pos, 0, 22);
  dz_put32(arc + pos + 0, 0x06054b50UL);
  dz_put16(arc + pos + 8, 1);
  dz_put16(arc + pos + 10, 1);
  dz_put32(arc + pos + 12, (unsigned long)cds);
  dz_put32(arc + pos + 16, (unsigned long)cd);
  pos += 22;

  struct zip_t *zip = zip_stream_open((const char *)arc, pos, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_check(zip_entry_uncomp_size(zip) == us);

  mu_assert_int_eq(ZIP_EINVENTTYPE,
                   (int)zip_entry_noallocread(zip, out, sizeof(out)));
  mu_assert_int_eq(ZIP_EINVENTTYPE, (int)zip_entry_noallocreadwithoffset(
                                        zip, 0, sizeof(out), out));
  // an offset past the declared size must still report the directory, not
  // ZIP_EINVAL, so every directory call is consistent.
  mu_assert_int_eq(ZIP_EINVENTTYPE, (int)zip_entry_noallocreadwithoffset(
                                        zip, us, sizeof(out), out));

  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
}

// One DEFLATE entry: a stored block holding "hello" (bfinal sets BFINAL),
// declaring us uncompressed bytes in a zip64 field.
static size_t dz_stored_hello(unsigned char *arc, int bfinal,
                              unsigned long long us) {
  unsigned char data[] = {0, 5, 0, 0xFA, 0xFF, 'h', 'e', 'l', 'l', 'o'};
  size_t pos = 0, cd, cds;
  const char *name = "a.txt";
  size_t nl = 5;
  size_t cs = sizeof(data);

  data[0] = (unsigned char)bfinal;
  memset(arc + pos, 0, 30);
  dz_put32(arc + pos + 0, 0x04034b50UL);
  dz_put16(arc + pos + 4, 20);
  dz_put16(arc + pos + 8, 8); /* method: deflate */
  dz_put32(arc + pos + 18, (unsigned long)cs);
  dz_put16(arc + pos + 26, (unsigned)nl);
  pos += 30;
  memcpy(arc + pos, name, nl);
  pos += nl;
  memcpy(arc + pos, data, cs);
  pos += cs;

  cd = pos;
  memset(arc + pos, 0, 46);
  dz_put32(arc + pos + 0, 0x02014b50UL);
  dz_put16(arc + pos + 4, 0x0014);
  dz_put16(arc + pos + 6, 20);
  dz_put16(arc + pos + 10, 8);
  dz_put32(arc + pos + 20, (unsigned long)cs);
  dz_put32(arc + pos + 24, 0xFFFFFFFFUL); /* uncompressed size sentinel */
  dz_put16(arc + pos + 28, (unsigned)nl);
  dz_put16(arc + pos + 30, 12); /* extra field length */
  dz_put32(arc + pos + 42, 0);
  pos += 46;
  memcpy(arc + pos, name, nl);
  pos += nl;
  dz_put16(arc + pos + 0, 0x0001); /* zip64 extended information */
  dz_put16(arc + pos + 2, 8);
  dz_put64(arc + pos + 4, us);
  pos += 12;
  cds = pos - cd;

  memset(arc + pos, 0, 22);
  dz_put32(arc + pos + 0, 0x06054b50UL);
  dz_put16(arc + pos + 8, 1);
  dz_put16(arc + pos + 10, 1);
  dz_put32(arc + pos + 12, (unsigned long)cds);
  dz_put32(arc + pos + 16, (unsigned long)cd);
  pos += 22;
  return pos;
}

MU_TEST(test_noallocreadwithoffset_streams_window) {
  // a read decodes only up to its window, so it never allocates the 2^48 bytes
  // the entry declares
  unsigned char arc[160];
  unsigned char out[4];
  size_t n = dz_stored_hello(arc, 1, 1ULL << 48);

  struct zip_t *zip = zip_stream_open((const char *)arc, n, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_assert_int_eq(
      4, (int)zip_entry_noallocreadwithoffset(zip, 1, sizeof(out), out));
  mu_assert_int_eq(0, memcmp(out, "ello", sizeof(out)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
}

MU_TEST(test_noallocreadwithoffset_truncated_stream) {
  // a stream that ends before its final block must fail, not hang waiting for
  // input an in-memory archive never delivers
  unsigned char arc[160];
  unsigned char out[16];
  size_t n = dz_stored_hello(arc, 0, sizeof(out));

  struct zip_t *zip = zip_stream_open((const char *)arc, n, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_assert_int_eq(ZIP_ENORITER, (int)zip_entry_noallocreadwithoffset(
                                     zip, 0, sizeof(out), out));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
}

MU_TEST(test_read_local_header_ofs_past_end) {
  // a zip64 local header offset past the end of an in-memory archive must fail
  // the read without forming an out-of-range pointer (UBSan pointer-overflow)
  unsigned char arc[128];
  size_t pos = 0, cds;
  void *buf = NULL;
  size_t bufsize = 0;

  memset(arc + pos, 0, 46);
  dz_put32(arc + pos + 0, 0x02014b50UL);
  dz_put16(arc + pos + 4, 0x0014);
  dz_put16(arc + pos + 6, 20);
  dz_put32(arc + pos + 20, 0xFFFFFFFFUL); /* compressed size sentinel */
  dz_put32(arc + pos + 24, 0xFFFFFFFFUL); /* uncompressed size sentinel */
  dz_put16(arc + pos + 28, 1);
  dz_put16(arc + pos + 30, 28);           /* extra field length */
  dz_put32(arc + pos + 42, 0xFFFFFFFFUL); /* local header offset sentinel */
  pos += 46;
  arc[pos++] = 'a';
  dz_put16(arc + pos + 0, 0x0001); /* zip64 extended information */
  dz_put16(arc + pos + 2, 24);
  dz_put64(arc + pos + 4, 1);
  dz_put64(arc + pos + 12, 1);
  dz_put64(arc + pos + 20, 0xFFFFFFFFFFFFFFF0ULL);
  pos += 28;
  cds = pos;

  memset(arc + pos, 0, 22);
  dz_put32(arc + pos + 0, 0x06054b50UL);
  dz_put16(arc + pos + 8, 1);
  dz_put16(arc + pos + 10, 1);
  dz_put32(arc + pos + 12, (unsigned long)cds);
  pos += 22;

  struct zip_t *zip = zip_stream_open((const char *)arc, pos, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_check(zip_entry_read(zip, &buf, &bufsize) < 0);
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
}

// One entry "a" with the given method and data, declaring both sizes in a
// zip64 field.
static size_t dz_one_entry(unsigned char *arc, unsigned method,
                           const unsigned char *data, size_t n,
                           unsigned long long cs, unsigned long long us) {
  size_t pos, cd;

  memset(arc, 0, 30);
  dz_put32(arc + 0, 0x04034b50UL);
  dz_put16(arc + 4, 20);
  dz_put16(arc + 8, method);
  dz_put16(arc + 26, 1);
  arc[30] = 'a';
  memcpy(arc + 31, data, n);
  pos = 31 + n;

  cd = pos;
  memset(arc + pos, 0, 46);
  dz_put32(arc + pos + 0, 0x02014b50UL);
  dz_put16(arc + pos + 4, 0x0014);
  dz_put16(arc + pos + 6, 20);
  dz_put16(arc + pos + 10, method);
  dz_put32(arc + pos + 20, 0xFFFFFFFFUL); /* compressed size sentinel */
  dz_put32(arc + pos + 24, 0xFFFFFFFFUL); /* uncompressed size sentinel */
  dz_put16(arc + pos + 28, 1);
  dz_put16(arc + pos + 30, 20); /* extra field length */
  arc[pos + 46] = 'a';
  dz_put16(arc + pos + 47, 0x0001); /* zip64 extended information */
  dz_put16(arc + pos + 49, 16);
  dz_put64(arc + pos + 51, us);
  dz_put64(arc + pos + 59, cs);
  pos += 67;

  memset(arc + pos, 0, 22);
  dz_put32(arc + pos + 0, 0x06054b50UL);
  dz_put16(arc + pos + 8, 1);
  dz_put16(arc + pos + 10, 1);
  dz_put32(arc + pos + 12, (unsigned long)(pos - cd));
  dz_put32(arc + pos + 16, (unsigned long)cd);
  return pos + 22;
}

static size_t dz_count(void *arg, uint64_t offset, const void *data,
                       size_t size) {
  (void)offset;
  (void)data;
  *(size_t *)arg += size;
  return size;
}

MU_TEST(test_extract_comp_size_wraps) {
  // a zip64 compressed size near 2^64 must not wrap the bounds check
  unsigned char arc[128], out[200];
  size_t total = 0;
  size_t n =
      dz_one_entry(arc, 0, (const unsigned char *)"x", 1, ~0ULL, sizeof(out));

  struct zip_t *zip = zip_stream_open((const char *)arc, n, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_check(zip_entry_extract(zip, dz_count, &total) < 0);
  mu_assert_int_eq(0, (int)total);
  mu_check(zip_entry_noallocreadwithoffset(zip, 0, sizeof(out), out) < 0);
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
}

MU_TEST(test_extract_distance_before_start) {
  // a back-reference before the start of the output must fail instead of
  // copying uninitialized memory
  const unsigned char data[] = {0x03, 0x02, 0x00};
  unsigned char arc[128], out[3];
  size_t total = 0;
  size_t n =
      dz_one_entry(arc, 8, data, sizeof(data), sizeof(data), sizeof(out));

  struct zip_t *zip = zip_stream_open((const char *)arc, n, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_check(zip_entry_extract(zip, dz_count, &total) < 0);
  mu_assert_int_eq(0, (int)total);
  mu_check(zip_entry_noallocreadwithoffset(zip, 0, sizeof(out), out) < 0);
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
}

MU_TEST(test_extract_empty_huffman_tables) {
  // Huffman tables without codes must fail instead of inflating zeros up to
  // the declared size
  const unsigned char data[] = {0x04, 0x00, 0x00, 0x00, 0x00, 0x00};
  unsigned char arc[128];
  size_t total = 0;
  size_t n = dz_one_entry(arc, 8, data, sizeof(data), sizeof(data), 1 << 20);

  struct zip_t *zip = zip_stream_open((const char *)arc, n, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_check(zip_entry_extract(zip, dz_count, &total) < 0);
  mu_assert_int_eq(0, (int)total);
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
}

MU_TEST(test_append_after_central_dir_signature) {
  // bytes after the last central directory header (here a digital signature
  // record) must not hide an entry appended later
  const unsigned char sig[] = {'P', 'K', 5, 5, 0, 0};
  unsigned char arc[128], *eocd;
  size_t n = dz_one_entry(arc, 0, (const unsigned char *)"x", 1, 1, 1);
  FILE *f;

  eocd = arc + n - 22;
  memmove(eocd + sizeof(sig), eocd, 22);
  memcpy(eocd, sig, sizeof(sig));
  eocd += sizeof(sig);
  eocd[12] += sizeof(sig); /* central directory size */
  n += sizeof(sig);

  f = fopen(ZIPNAME, "wb");
  mu_check(f != NULL);
  mu_assert_int_eq((int)n, (int)fwrite(arc, 1, n, f));
  mu_assert_int_eq(0, fclose(f));

  struct zip_t *zip = zip_open(ZIPNAME, 0, 'a');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "b"));
  mu_assert_int_eq(0, zip_entry_write(zip, "y", 1));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);

  zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(2, (int)zip_entries_total(zip));
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 1));
  mu_assert_int_eq(0, strcmp("b", zip_entry_name(zip)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);
}

MU_TEST(test_noallocreadwithoffset_crc_at_end) {
  // a read that reaches the end of the entry checks its CRC (the helper leaves
  // it zero); a valid stored entry still reads to the end
  unsigned char arc[128], out[5];
  char *abuf = NULL;
  size_t asize = 0;
  size_t n = dz_one_entry(arc, 0, (const unsigned char *)"hello", 5, 5, 5);

  struct zip_t *zip = zip_stream_open((const char *)arc, n, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_check(zip_entry_noallocreadwithoffset(zip, 0, sizeof(out), out) < 0);
  mu_check(zip_entry_noallocreadwithoffset(zip, 2, 3, out) < 0);
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);

  zip = zip_stream_open(NULL, 0, 0, 'w');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "a"));
  mu_assert_int_eq(0, zip_entry_write(zip, "hello", 5));
  mu_assert_int_eq(0, zip_entry_close(zip));
  mu_check(zip_stream_copy(zip, (void **)&abuf, &asize) > 0);
  zip_stream_close(zip);

  zip = zip_stream_open(abuf, asize, 0, 'r');
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_assert_int_eq(3, (int)zip_entry_noallocreadwithoffset(zip, 2, 3, out));
  mu_assert_int_eq(0, memcmp(out, "llo", 3));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
  free(abuf);
}

MU_TEST_SUITE(test_read_suite) {
  MU_SUITE_CONFIGURE(&test_setup, &test_teardown);

  MU_RUN_TEST(test_read);
  MU_RUN_TEST(test_noallocread);
  MU_RUN_TEST(test_noallocreadwithoffset);
  MU_RUN_TEST(test_noallocreadwithoffset_corrupt);
  MU_RUN_TEST(test_noallocreadwithoffset_hugesize);
  MU_RUN_TEST(test_noallocread_dir_entry_rejected);
  MU_RUN_TEST(test_open_zero_comp_size_rejected);
  MU_RUN_TEST(test_noallocreadwithoffset_streams_window);
  MU_RUN_TEST(test_noallocreadwithoffset_truncated_stream);
  MU_RUN_TEST(test_read_local_header_ofs_past_end);
  MU_RUN_TEST(test_extract_comp_size_wraps);
  MU_RUN_TEST(test_extract_distance_before_start);
  MU_RUN_TEST(test_extract_empty_huffman_tables);
  MU_RUN_TEST(test_append_after_central_dir_signature);
  MU_RUN_TEST(test_noallocreadwithoffset_crc_at_end);
}

#define UNUSED(x) (void)x

int main(int argc, char *argv[]) {
  UNUSED(argc);
  UNUSED(argv);

  MU_RUN_SUITE(test_read_suite);
  MU_REPORT();
  return MU_EXIT_CODE;
}
