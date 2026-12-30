#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zip.h>

#include "minunit.h"

#if defined(_WIN32) || defined(_WIN64)
#include <io.h>

#define MKTEMP _mktemp
#define UNLINK _unlink
#else
#define MKTEMP mkstemp
#define UNLINK unlink
#endif

static char ZIPNAME[L_tmpnam + 1] = {0};
static char WFILE[L_tmpnam + 1] = {0};

#define PASSWORD "s3cret!"
#define TESTDATA1 "Some test data 1...\0"
#define TESTDATA2 "Some test data 2...\0"

void test_setup(void) {
  strncpy(ZIPNAME, "z-XXXXXX\0", L_tmpnam);
  strncpy(WFILE, "w-XXXXXX\0", L_tmpnam);

  MKTEMP(ZIPNAME);
  MKTEMP(WFILE);
}

void test_teardown(void) {
  UNLINK(WFILE);
  UNLINK(ZIPNAME);
}

MU_TEST(test_password_write_read) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-2.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA2, strlen(TESTDATA2)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-2.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA2), (int)n);
  mu_check(memcmp(buf, TESTDATA2, strlen(TESTDATA2)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_stored) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, 0, 'w', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stored.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stored.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_noallocread) {
  struct zip_t *zip;
  char buf[256];
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "noalloc.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "noalloc.txt"));
  memset(buf, 0, sizeof(buf));
  n = zip_entry_noallocread(zip, buf, sizeof(buf));
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_fread) {
  struct zip_t *zip;
  FILE *fp;
  char buf[256];
  size_t nread;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "fread.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "fread.txt"));
  mu_assert_int_eq(0, zip_entry_fread(zip, WFILE));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  fp = fopen(WFILE, "rb");
  mu_check(fp != NULL);
  memset(buf, 0, sizeof(buf));
  nread = fread(buf, 1, sizeof(buf), fp);
  fclose(fp);

  mu_assert_int_eq(strlen(TESTDATA1), (int)nread);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
}

MU_TEST(test_password_openbyindex) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "index.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_stream) {
  struct zip_t *zip;
  void *stream_buf = NULL;
  size_t stream_size = 0;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_stream_open_with_password(NULL, 0, ZIP_DEFAULT_COMPRESSION_LEVEL,
                                      'w', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stream.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  n = zip_stream_copy(zip, &stream_buf, &stream_size);
  mu_check(n > 0);
  zip_stream_close(zip);

  zip = zip_stream_open_with_password((const char *)stream_buf, stream_size, 0,
                                      'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stream.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_stream_close(zip);
  free(stream_buf);
}

MU_TEST(test_password_null_is_no_encryption) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip =
      zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w', NULL);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "plain.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "plain.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_empty_is_no_encryption) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w', "");
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "plain.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "plain.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_wrong_password) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "secret.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', "wrong_password");
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "secret.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n < 0);
  if (buf) {
    free(buf);
    buf = NULL;
  }
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_wrong_password_stored) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, 0, 'w', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stored-secret.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', "wrong_password");
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stored-secret.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n < 0);
  if (buf) {
    free(buf);
    buf = NULL;
  }
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_open_with_error) {
  struct zip_t *zip;
  int errnum = 0;

  zip = zip_open_with_password_and_error(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL,
                                         'w', PASSWORD, &errnum);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, errnum);

  mu_assert_int_eq(0, zip_entry_open(zip, "test.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password_and_error(ZIPNAME, 0, 'r', PASSWORD, &errnum);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, errnum);

  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;
  mu_assert_int_eq(0, zip_entry_open(zip, "test.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  free(buf);
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  errnum = 0;
  zip = zip_open_with_password_and_error("nonexistent_file.zip", 0, 'r',
                                         PASSWORD, &errnum);
  mu_check(zip == NULL);
  mu_check(errnum != 0);
}

MU_TEST(test_password_entry_metadata) {
  struct zip_t *zip;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "data.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "subdir/"));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(2, zip_entries_total(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "data.txt"));
  mu_check(zip_entry_size(zip) == strlen(TESTDATA1));
  mu_check(zip_entry_crc32(zip) != 0);
  mu_assert_int_eq(0, zip_entry_isdir(zip));
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "subdir/"));
  mu_assert_int_eq(1, zip_entry_isdir(zip));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

struct buffer_t {
  char *data;
  size_t size;
};

static size_t on_extract(void *arg, uint64_t offset, const void *data,
                         size_t size) {
  (void)offset;
  struct buffer_t *buf = (struct buffer_t *)arg;
  buf->data = realloc(buf->data, buf->size + size + 1);
  memcpy(&(buf->data[buf->size]), data, size);
  buf->size += size;
  buf->data[buf->size] = 0;
  return size;
}

MU_TEST(test_password_extract_callback) {
  struct zip_t *zip;
  struct buffer_t buf;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "callback.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  memset(&buf, 0, sizeof(buf));
  mu_assert_int_eq(0, zip_entry_open(zip, "callback.txt"));
  mu_assert_int_eq(0, zip_entry_extract(zip, on_extract, &buf));
  mu_assert_int_eq(strlen(TESTDATA1), buf.size);
  mu_check(memcmp(buf.data, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf.data);
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_delete_entries) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "keep.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "delete_me.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA2, strlen(TESTDATA2)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "also_keep.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'd', PASSWORD);
  mu_check(zip != NULL);

  char *entries[] = {"delete_me.txt"};
  mu_assert_int_eq(1, zip_entries_delete(zip, entries, 1));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(2, zip_entries_total(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "keep.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "also_keep.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_delete_by_index) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, 0, 'w', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "first.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "second.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA2, strlen(TESTDATA2)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_open(zip, "third.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'd', PASSWORD);
  mu_check(zip != NULL);

  size_t indices[] = {1};
  mu_assert_int_eq(1, zip_entries_deletebyindex(zip, indices, 1));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(2, zip_entries_total(zip));

  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_check(strcmp(zip_entry_name(zip), "first.txt") == 0);
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 1));
  mu_check(strcmp(zip_entry_name(zip), "third.txt") == 0);
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_large_data) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;
  size_t i;

  /* 16KB of data to exercise multi-chunk re-encryption (4096-byte buffers) */
  size_t large_size = 16384;
  char *large_data = (char *)malloc(large_size);
  mu_check(large_data != NULL);
  for (i = 0; i < large_size; i++) {
    large_data[i] = (char)('A' + (i % 26));
  }

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "large.bin"));
  mu_assert_int_eq(0, zip_entry_write(zip, large_data, large_size));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "large.bin"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq((int)large_size, (int)n);
  mu_check(memcmp(buf, large_data, large_size) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  /* Also test stored (level 0) with large data */
  zip = zip_open_with_password(ZIPNAME, 0, 'w', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "large_stored.bin"));
  mu_assert_int_eq(0, zip_entry_write(zip, large_data, large_size));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "large_stored.bin"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq((int)large_size, (int)n);
  mu_check(memcmp(buf, large_data, large_size) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
  free(large_data);
}

MU_TEST(test_password_multiple_writes) {
  struct zip_t *zip;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "multi.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, "Hello", 5));
  mu_assert_int_eq(0, zip_entry_write(zip, ", ", 2));
  mu_assert_int_eq(0, zip_entry_write(zip, "World!", 6));
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "multi.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(13, (int)n);
  mu_check(memcmp(buf, "Hello, World!", 13) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_close(zip);
}

MU_TEST(test_password_stream_stored) {
  struct zip_t *zip;
  void *stream_buf = NULL;
  size_t stream_size = 0;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_stream_open_with_password(NULL, 0, 0, 'w', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stream_stored.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));

  n = zip_stream_copy(zip, &stream_buf, &stream_size);
  mu_check(n > 0);
  zip_stream_close(zip);

  zip = zip_stream_open_with_password((const char *)stream_buf, stream_size, 0,
                                      'r', PASSWORD);
  mu_check(zip != NULL);

  mu_assert_int_eq(0, zip_entry_open(zip, "stream_stored.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n > 0);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));

  zip_stream_close(zip);
  free(stream_buf);
}

// A deflated, encrypted entry whose central-directory uncompressed size is
// larger than what the deflate stream actually produces must not make
// zip_entry_read report the inflated size (which would expose uninitialized
// heap past the real data).
MU_TEST(test_password_deflate_oversized_uncomp_size) {
  struct zip_t *zip;
  unsigned char *raw = NULL;
  long raw_size = 0;
  long i;
  FILE *fp;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "deflate.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);

  fp = fopen(ZIPNAME, "rb");
  mu_check(fp != NULL);
  fseek(fp, 0, SEEK_END);
  raw_size = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  raw = (unsigned char *)malloc((size_t)raw_size);
  mu_check(raw != NULL);
  mu_check(fread(raw, 1, (size_t)raw_size, fp) == (size_t)raw_size);
  fclose(fp);

  // bump the decompressed-size field (offset 24) of the central dir header
  for (i = 0; i + 30 <= raw_size; i++) {
    if (raw[i] == 0x50 && raw[i + 1] == 0x4b && raw[i + 2] == 0x01 &&
        raw[i + 3] == 0x02) {
      raw[i + 24] = 0x00;
      raw[i + 25] = 0x10; // 4096
      raw[i + 26] = 0x00;
      raw[i + 27] = 0x00;
      break;
    }
  }
  mu_check(i + 30 <= raw_size);

  fp = fopen(ZIPNAME, "wb");
  mu_check(fp != NULL);
  mu_check(fwrite(raw, 1, (size_t)raw_size, fp) == (size_t)raw_size);
  fclose(fp);
  free(raw);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "deflate.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_assert_int_eq(strlen(TESTDATA1), (int)n);
  mu_assert_int_eq(strlen(TESTDATA1), (int)bufsize);
  mu_check(memcmp(buf, TESTDATA1, (size_t)n) == 0);
  free(buf);
  buf = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);
}

// A deflated, encrypted entry whose compressed size is truncated down to just
// the 12-byte PKWARE encryption header has no deflate payload left to inflate.
// zip_entry_read must reject it rather than spin forever feeding an empty
// stream to the decompressor.
MU_TEST(test_password_deflate_truncated_no_hang) {
  struct zip_t *zip;
  unsigned char *raw = NULL;
  long raw_size = 0;
  long i;
  FILE *fp;
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;

  zip = zip_open_with_password(ZIPNAME, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w',
                               PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "deflate.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);

  fp = fopen(ZIPNAME, "rb");
  mu_check(fp != NULL);
  fseek(fp, 0, SEEK_END);
  raw_size = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  raw = (unsigned char *)malloc((size_t)raw_size);
  mu_check(raw != NULL);
  mu_check(fread(raw, 1, (size_t)raw_size, fp) == (size_t)raw_size);
  fclose(fp);

  // shrink the compressed-size field (offset 20) of the central dir header to
  // the encryption-header size, leaving an empty deflate stream
  for (i = 0; i + 30 <= raw_size; i++) {
    if (raw[i] == 0x50 && raw[i + 1] == 0x4b && raw[i + 2] == 0x01 &&
        raw[i + 3] == 0x02) {
      raw[i + 20] = 12;
      raw[i + 21] = 0x00;
      raw[i + 22] = 0x00;
      raw[i + 23] = 0x00;
      break;
    }
  }
  mu_check(i + 30 <= raw_size);

  fp = fopen(ZIPNAME, "wb");
  mu_check(fp != NULL);
  mu_check(fwrite(raw, 1, (size_t)raw_size, fp) == (size_t)raw_size);
  fclose(fp);
  free(raw);

  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "deflate.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_check(n < 0);
  if (buf) {
    free(buf);
    buf = NULL;
  }
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);
}

MU_TEST(test_password_append_stub_prefixed) {
  // a file archive can begin at a nonzero offset (a self-extracting stub);
  // miniz records it in m_file_archive_start_ofs and its write callback adds
  // it. zip_entry_close re-reads the just-written encryption header/data with a
  // raw seek that omitted that base, so appending an encrypted entry to a
  // stub-prefixed archive re-encrypted the wrong bytes and the entry read back
  // as a wrong-password error.
  struct zip_t *zip;

  zip = zip_open_with_password(ZIPNAME, 0, 'w', PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "first.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);

  // prepend a stub so the archive no longer starts at file offset 0
  FILE *f = fopen(ZIPNAME, "rb");
  mu_check(f != NULL);
  fseek(f, 0, SEEK_END);
  long zsize = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *zbytes = (char *)malloc((size_t)zsize);
  mu_check(zbytes != NULL);
  mu_assert_int_eq(zsize, (long)fread(zbytes, 1, (size_t)zsize, f));
  fclose(f);

  const size_t stub = 4096;
  char *sb = (char *)malloc(stub);
  mu_check(sb != NULL);
  memset(sb, 'S', stub);
  f = fopen(ZIPNAME, "wb");
  mu_check(f != NULL);
  mu_assert_int_eq((long)stub, (long)fwrite(sb, 1, stub, f));
  mu_assert_int_eq(zsize, (long)fwrite(zbytes, 1, (size_t)zsize, f));
  fclose(f);
  free(sb);
  free(zbytes);

  // append an encrypted entry to the stub-prefixed archive
  zip = zip_open_with_password(ZIPNAME, 0, 'a', PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "second.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA2, strlen(TESTDATA2)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);

  // the appended entry must decrypt back to its original contents
  void *buf = NULL;
  size_t bufsize = 0;
  ssize_t n;
  zip = zip_open_with_password(ZIPNAME, 0, 'r', PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "second.txt"));
  n = zip_entry_read(zip, &buf, &bufsize);
  mu_assert_int_eq(strlen(TESTDATA2), (int)n);
  mu_check(memcmp(buf, TESTDATA2, strlen(TESTDATA2)) == 0);
  free(buf);
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);
}

// Returns the offset of the encrypted local-file data (12-byte encryption
// header + data) for the entry named `name`, and its length via `*len`.
static size_t find_entry_cipher(const unsigned char *z, size_t zn,
                                const char *name, size_t *len) {
  size_t i;
  size_t nl = strlen(name);
  for (i = 0; i + 30 <= zn; i++) {
    if (z[i] == 0x50 && z[i + 1] == 0x4b && z[i + 2] == 0x03 &&
        z[i + 3] == 0x04) {
      unsigned csize = (unsigned)z[i + 18] | ((unsigned)z[i + 19] << 8) |
                       ((unsigned)z[i + 20] << 16) |
                       ((unsigned)z[i + 21] << 24);
      unsigned fnl = (unsigned)z[i + 26] | ((unsigned)z[i + 27] << 8);
      unsigned exl = (unsigned)z[i + 28] | ((unsigned)z[i + 29] << 8);
      if (fnl == nl && i + 30 + nl <= zn && memcmp(z + i + 30, name, nl) == 0) {
        *len = csize;
        return i + 30 + fnl + exl;
      }
    }
  }
  *len = 0;
  return 0;
}

MU_TEST(test_password_encryption_not_deterministic) {
  // two entries with identical plaintext encrypted under the same password must
  // not produce identical ciphertext: the encryption header carries a per-entry
  // salt so each entry gets a distinct keystream. before the salt the header
  // was a pure function of the password, so identical plaintext encrypted to
  // identical bytes and entries shared a keystream.
  struct zip_t *zip;
  void *stream_buf = NULL;
  size_t stream_size = 0;

  zip = zip_stream_open_with_password(NULL, 0, 0, 'w', PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "aa"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  mu_assert_int_eq(0, zip_entry_open(zip, "bb"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  mu_check(zip_stream_copy(zip, &stream_buf, &stream_size) > 0);
  zip_stream_close(zip);

  {
    const unsigned char *z = (const unsigned char *)stream_buf;
    size_t la = 0, lb = 0;
    size_t oa = find_entry_cipher(z, stream_size, "aa", &la);
    size_t ob = find_entry_cipher(z, stream_size, "bb", &lb);
    mu_check(oa != 0 && ob != 0);
    mu_check(la == lb && la > 12);
    mu_check(memcmp(z + oa, z + ob, la) != 0);
  }

  // both entries must still decrypt back to the original plaintext
  zip = zip_stream_open_with_password((const char *)stream_buf, stream_size, 0,
                                      'r', PASSWORD);
  mu_check(zip != NULL);
  {
    void *buf = NULL;
    size_t bufsize = 0;
    mu_assert_int_eq(0, zip_entry_open(zip, "aa"));
    mu_assert_int_eq(strlen(TESTDATA1),
                     (int)zip_entry_read(zip, &buf, &bufsize));
    mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);
    free(buf);
    mu_assert_int_eq(0, zip_entry_close(zip));
  }
  zip_stream_close(zip);
  free(stream_buf);
}

MU_TEST(test_password_stored_declared_size) {
  // a stored entry holding 16 bytes declares ~282 TB in a zip64 field; reading
  // it must not allocate the declared size
  static const unsigned char arc[228] = {
      0x50, 0x4b, 0x03, 0x04, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x57, 0x94,
      0x81, 0x5d, 0x33, 0xf0, 0xc4, 0x68, 0x1c, 0x00, 0x00, 0x00, 0x10, 0x00,
      0x00, 0x00, 0x01, 0x00, 0x04, 0x00, 0x61, 0x01, 0x00, 0x00, 0x00, 0xd4,
      0x47, 0xb4, 0x64, 0x7a, 0xa5, 0xce, 0x9a, 0x96, 0x99, 0xc7, 0x2f, 0xd1,
      0x08, 0x0f, 0xbf, 0x74, 0x4d, 0x55, 0xad, 0x31, 0x15, 0x4f, 0x8d, 0x6e,
      0xe0, 0x77, 0xfb, 0x50, 0x4b, 0x01, 0x02, 0x14, 0x00, 0x00, 0x00, 0x01,
      0x08, 0x00, 0x00, 0x57, 0x94, 0x81, 0x5d, 0x33, 0xf0, 0xc4, 0x68, 0xff,
      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01, 0x00, 0x14, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x61, 0x01, 0x00, 0x10, 0x00, 0x1a, 0x01, 0x01, 0x01, 0x01, 0x01,
      0x01, 0x00, 0x1c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x4b,
      0x06, 0x06, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1e, 0x03,
      0x2d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x43, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3f, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x4b, 0x06, 0x07, 0x00, 0x00,
      0x00, 0x00, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
      0x00, 0x00, 0x50, 0x4b, 0x05, 0x06, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
      0x01, 0x00, 0x43, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00};
  char buf[16];
  void *heap = NULL;
  size_t heapsize = 0;

  struct zip_t *zip = zip_stream_open_with_password((const char *)arc,
                                                    sizeof(arc), 0, 'r', "pw");
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));
  mu_assert_int_eq(
      16, (int)zip_entry_noallocreadwithoffset(zip, 0, sizeof(buf), buf));
  mu_assert_int_eq(16, (int)zip_entry_read(zip, &heap, &heapsize));
  mu_assert_int_eq(0, memcmp(buf, heap, sizeof(buf)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
  free(heap);
}

// A deflated, encrypted entry whose zip64 extra field declares an absurd
// uncompressed size must not make the readers allocate that declared size
// before producing the actual data.
MU_TEST(test_password_deflate_declared_size) {
  struct zip_t *zip;
  void *raw_buf = NULL;
  unsigned char *raw;
  size_t raw_size = 0;
  size_t i, cd = (size_t)-1, insert_pos, eocd = (size_t)-1;
  unsigned int fnlen, extlen;
  unsigned char buf[32];
  ssize_t n;
  static const unsigned char huge[8] = {0x1a, 0x01, 0x01, 0x01,
                                        0x01, 0x01, 0x01, 0x00};

  zip = zip_stream_open_with_password(NULL, 0, ZIP_DEFAULT_COMPRESSION_LEVEL,
                                      'w', PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_open(zip, "deflate.txt"));
  mu_assert_int_eq(0, zip_entry_write(zip, TESTDATA1, strlen(TESTDATA1)));
  mu_assert_int_eq(0, zip_entry_close(zip));
  mu_check(zip_stream_copy(zip, &raw_buf, &raw_size) > 0);
  zip_stream_close(zip);
  raw = (unsigned char *)raw_buf;

  for (i = 0; i + 46 <= raw_size; i++) {
    if (raw[i] == 0x50 && raw[i + 1] == 0x4b && raw[i + 2] == 0x01 &&
        raw[i + 3] == 0x02) {
      cd = i;
      break;
    }
  }
  mu_check(cd != (size_t)-1);
  fnlen = (unsigned int)(raw[cd + 28] | (raw[cd + 29] << 8));
  extlen = (unsigned int)(raw[cd + 30] | (raw[cd + 31] << 8));
  mu_check(extlen >= 4);
  insert_pos = cd + 46 + (size_t)fnlen + (size_t)extlen;
  mu_check(insert_pos <= raw_size);

  raw_buf = realloc(raw_buf, raw_size + 8);
  mu_check(raw_buf != NULL);
  raw = (unsigned char *)raw_buf;
  memmove(raw + insert_pos + 8, raw + insert_pos, raw_size - insert_pos);
  raw_size += 8;

  // Turn the empty zip64 extra field into one with a huge uncompressed size
  // and mark the 32-bit uncompressed-size field as a zip64 sentinel.
  {
    unsigned char *extra = raw + cd + 46 + (size_t)fnlen;
    mu_check(extra[0] == 0x01 && extra[1] == 0x00);
    extra[2] = 8;
    extra[3] = 0;
    memcpy(extra + 4, huge, sizeof(huge));
    raw[cd + 24] = 0xff;
    raw[cd + 25] = 0xff;
    raw[cd + 26] = 0xff;
    raw[cd + 27] = 0xff;
    raw[cd + 30] = (unsigned char)(extlen + 8);
    raw[cd + 31] = (unsigned char)((extlen + 8) >> 8);
  }

  for (i = raw_size - 22 + 1; i-- > 0;) {
    if (raw[i] == 0x50 && raw[i + 1] == 0x4b && raw[i + 2] == 0x05 &&
        raw[i + 3] == 0x06) {
      eocd = i;
      break;
    }
  }
  mu_check(eocd != (size_t)-1);
  raw[eocd + 12] = (unsigned char)(raw[eocd + 12] + 8);
  {
    size_t z64_eocd = (size_t)-1, z64_loc = (size_t)-1;
    for (i = raw_size; i >= 4; i--) {
      if (raw[i - 4] == 0x50 && raw[i - 3] == 0x4b && raw[i - 2] == 0x06 &&
          raw[i - 1] == 0x07 && z64_loc == (size_t)-1) {
        z64_loc = i - 4;
      }
      if (raw[i - 4] == 0x50 && raw[i - 3] == 0x4b && raw[i - 2] == 0x06 &&
          raw[i - 1] == 0x06 && z64_eocd == (size_t)-1) {
        z64_eocd = i - 4;
      }
    }
    if (z64_eocd != (size_t)-1) {
      raw[z64_eocd + 40] = (unsigned char)(raw[z64_eocd + 40] + 8);
    }
    if (z64_loc != (size_t)-1) {
      raw[z64_loc + 8] = (unsigned char)(raw[z64_loc + 8] + 8);
    }
  }

  zip = zip_stream_open_with_password((const char *)raw, raw_size, 0, 'r',
                                      PASSWORD);
  mu_check(zip != NULL);
  mu_assert_int_eq(0, zip_entry_openbyindex(zip, 0));

  memset(buf, 0, sizeof(buf));
  n = zip_entry_noallocreadwithoffset(zip, 3, 8, buf);
  mu_assert_int_eq(8, (int)n);
  mu_check(memcmp(buf, &TESTDATA1[3], 8) == 0);

  memset(buf, 0, sizeof(buf));
  n = zip_entry_noallocread(zip, buf, sizeof(buf));
  mu_assert_int_eq((int)strlen(TESTDATA1), (int)n);
  mu_check(memcmp(buf, TESTDATA1, strlen(TESTDATA1)) == 0);

  mu_assert_int_eq(ZIP_EMEMNOALLOC, (int)zip_entry_noallocread(zip, buf, 8));

  {
    void *heap = NULL;
    size_t heap_size = 0;
    n = zip_entry_read(zip, &heap, &heap_size);
    mu_assert_int_eq((int)strlen(TESTDATA1), (int)n);
    mu_assert_int_eq((int)strlen(TESTDATA1), (int)heap_size);
    mu_check(memcmp(heap, TESTDATA1, heap_size) == 0);
    free(heap);
  }

  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_stream_close(zip);
  free(raw);
}

MU_TEST_SUITE(test_password_suite) {
  MU_SUITE_CONFIGURE(&test_setup, &test_teardown);

  MU_RUN_TEST(test_password_deflate_truncated_no_hang);
  MU_RUN_TEST(test_password_deflate_oversized_uncomp_size);
  MU_RUN_TEST(test_password_write_read);
  MU_RUN_TEST(test_password_stored);
  MU_RUN_TEST(test_password_noallocread);
  MU_RUN_TEST(test_password_fread);
  MU_RUN_TEST(test_password_openbyindex);
  MU_RUN_TEST(test_password_stream);
  MU_RUN_TEST(test_password_null_is_no_encryption);
  MU_RUN_TEST(test_password_empty_is_no_encryption);
  MU_RUN_TEST(test_password_wrong_password);
  MU_RUN_TEST(test_password_wrong_password_stored);
  MU_RUN_TEST(test_password_open_with_error);
  MU_RUN_TEST(test_password_entry_metadata);
  MU_RUN_TEST(test_password_extract_callback);
  MU_RUN_TEST(test_password_delete_entries);
  MU_RUN_TEST(test_password_delete_by_index);
  MU_RUN_TEST(test_password_append_stub_prefixed);
  MU_RUN_TEST(test_password_large_data);
  MU_RUN_TEST(test_password_multiple_writes);
  MU_RUN_TEST(test_password_stream_stored);
  MU_RUN_TEST(test_password_encryption_not_deterministic);
  MU_RUN_TEST(test_password_stored_declared_size);
  MU_RUN_TEST(test_password_deflate_declared_size);
}

#define UNUSED(x) (void)x

int main(int argc, char *argv[]) {
  UNUSED(argc);
  UNUSED(argv);

  MU_RUN_SUITE(test_password_suite);
  MU_REPORT();
  return MU_EXIT_CODE;
}
