#include <stdio.h>
#include <stdlib.h>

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

#define TESTDATA1 "Some test data 1...\0"
#define TESTDATA2 "Some test data 2...\0"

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

void test_teardown(void) {
  UNLINK("test/test-1.txt");
  UNLINK("test/test-2.txt");
  UNLINK("test/empty");
  UNLINK("test");
  UNLINK("empty");
  UNLINK("dotfiles/.test");
  UNLINK("dotfiles");
  UNLINK(ZIPNAME);
}

#define UNUSED(x) (void)x

struct buffer_t {
  char *data;
  size_t size;
};

static size_t on_extract(void *arg, uint64_t offset, const void *data,
                         size_t size) {
  UNUSED(offset);

  struct buffer_t *buf = (struct buffer_t *)arg;
  buf->data = realloc(buf->data, buf->size + size + 1);

  memcpy(&(buf->data[buf->size]), data, size);
  buf->size += size;
  buf->data[buf->size] = 0;

  return size;
}

MU_TEST(test_extract) {
  struct buffer_t buf;

  struct zip_t *zip = zip_open(ZIPNAME, 0, 'r');
  mu_check(zip != NULL);

  memset((void *)&buf, 0, sizeof(struct buffer_t));

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  mu_assert_int_eq(0, zip_entry_extract(zip, on_extract, &buf));
  mu_assert_int_eq(strlen(TESTDATA1), buf.size);
  mu_assert_int_eq(0, strncmp(buf.data, TESTDATA1, buf.size));
  mu_assert_int_eq(0, zip_entry_close(zip));

  free(buf.data);
  buf.data = NULL;
  buf.size = 0;

  memset((void *)&buf, 0, sizeof(struct buffer_t));

  mu_assert_int_eq(0, zip_entry_open(zip, "dotfiles/.test"));
  mu_assert_int_eq(0, zip_entry_extract(zip, on_extract, &buf));
  mu_assert_int_eq(strlen(TESTDATA2), buf.size);
  mu_assert_int_eq(0, strncmp(buf.data, TESTDATA2, buf.size));
  mu_assert_int_eq(0, zip_entry_close(zip));

  free(buf.data);
  buf.data = NULL;
  buf.size = 0;

  zip_close(zip);
}

MU_TEST(test_extract_stream) {
  mu_assert_int_eq(
      ZIP_ENOINIT,
      zip_extract("non_existing_directory/non_existing_archive.zip", ".", NULL,
                  NULL));
  mu_assert_int_eq(ZIP_ENOINIT, zip_stream_extract("", 0, ".", NULL, NULL));
  fprintf(stdout, "zip_stream_extract: %s\n", zip_strerror(ZIP_ENOINIT));

  FILE *fp = NULL;
#if defined(_MSC_VER)
  if (0 != fopen_s(&fp, ZIPNAME, "rb+"))
#else
  if (!(fp = fopen(ZIPNAME, "rb+")))
#endif
  {
    mu_fail("Cannot open filename\n");
  }

  fseek(fp, 0L, SEEK_END);
  size_t filesize = ftell(fp);
  fseek(fp, 0L, SEEK_SET);

  char *stream = (char *)malloc(filesize * sizeof(char));
  memset(stream, 0, filesize);

  size_t size = fread(stream, sizeof(char), filesize, fp);
  mu_assert_int_eq(filesize, size);

  mu_assert_int_eq(0, zip_stream_extract(stream, size, ".", NULL, NULL));

  free(stream);
  fclose(fp);
}

MU_TEST(test_extract_cstream) {
  struct buffer_t buf;
  FILE *ZIPFILE = fopen(ZIPNAME, "r");

  struct zip_t *zip = zip_cstream_open(ZIPFILE, 0, 'r');
  mu_check(zip != NULL);

  memset((void *)&buf, 0, sizeof(struct buffer_t));

  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  mu_assert_int_eq(0, zip_entry_extract(zip, on_extract, &buf));
  mu_assert_int_eq(strlen(TESTDATA1), buf.size);
  mu_assert_int_eq(0, strncmp(buf.data, TESTDATA1, buf.size));
  mu_assert_int_eq(0, zip_entry_close(zip));

  free(buf.data);
  buf.data = NULL;
  buf.size = 0;

  memset((void *)&buf, 0, sizeof(struct buffer_t));

  mu_assert_int_eq(0, zip_entry_open(zip, "dotfiles/.test"));
  mu_assert_int_eq(0, zip_entry_extract(zip, on_extract, &buf));
  mu_assert_int_eq(strlen(TESTDATA2), buf.size);
  mu_assert_int_eq(0, strncmp(buf.data, TESTDATA2, buf.size));
  mu_assert_int_eq(0, zip_entry_close(zip));

  free(buf.data);
  buf.data = NULL;
  buf.size = 0;
  fclose(ZIPFILE);

  zip_cstream_close(zip);
}

static int on_extract_abort(const char *filename, void *arg) {
  (void)filename;
  ++*(int *)arg;
  return -100;
}

MU_TEST(test_extract_callback_abort) {
  // a negative callback result stops the extraction and is returned
  int calls = 0;

  mu_assert_int_eq(-100, zip_extract(ZIPNAME, ".", on_extract_abort, &calls));
  mu_assert_int_eq(1, calls);
}

#if ZIP_HAVE_SYMLINK
#include <string.h>
#include <unistd.h>

#include <sys/stat.h>

struct sym_entry_t {
  const char *name;
  const char *data; // symlink target, or regular file content
  int is_symlink;
  int dir_flag;       // also set the DOS directory attribute bit
  unsigned long attr; // explicit external_attr override (0 = use default)
};

static void sym_put16(unsigned char *b, unsigned v) {
  b[0] = (unsigned char)(v & 0xff);
  b[1] = (unsigned char)((v >> 8) & 0xff);
}

static void sym_put32(unsigned char *b, unsigned long v) {
  b[0] = (unsigned char)(v & 0xff);
  b[1] = (unsigned char)((v >> 8) & 0xff);
  b[2] = (unsigned char)((v >> 16) & 0xff);
  b[3] = (unsigned char)((v >> 24) & 0xff);
}

static unsigned long sym_crc32(const unsigned char *data, size_t len) {
  unsigned long crc = 0xFFFFFFFFUL;
  size_t i;
  int k;
  for (i = 0; i < len; ++i) {
    crc ^= data[i];
    for (k = 0; k < 8; ++k) {
      crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1UL)));
    }
  }
  return crc ^ 0xFFFFFFFFUL;
}

// Write a minimal stored (uncompressed) zip carrying the given entries.
// Symlink entries get a Unix "made by" byte and the S_IFLNK external attribute
// so the extractor treats their data as a link target.
static void sym_write_zip(const char *path, const struct sym_entry_t *e,
                          size_t n) {
  unsigned char buf[4096];
  size_t offsets[16];
  unsigned long crcs[16];
  size_t sizes[16];
  size_t pos = 0, cd_start, cd_size, i;
  unsigned char hdr[46];
  FILE *fp;

  for (i = 0; i < n; ++i) {
    size_t namelen = strlen(e[i].name);
    size_t datalen = strlen(e[i].data);
    offsets[i] = pos;
    crcs[i] = sym_crc32((const unsigned char *)e[i].data, datalen);
    sizes[i] = datalen;

    memset(hdr, 0, 30);
    sym_put32(hdr + 0, 0x04034b50UL);
    sym_put16(hdr + 4, 20);
    sym_put32(hdr + 14, crcs[i]);
    sym_put32(hdr + 18, (unsigned long)datalen);
    sym_put32(hdr + 22, (unsigned long)datalen);
    sym_put16(hdr + 26, (unsigned)namelen);
    memcpy(buf + pos, hdr, 30);
    pos += 30;
    memcpy(buf + pos, e[i].name, namelen);
    pos += namelen;
    memcpy(buf + pos, e[i].data, datalen);
    pos += datalen;
  }

  cd_start = pos;
  for (i = 0; i < n; ++i) {
    size_t namelen = strlen(e[i].name);
    memset(hdr, 0, 46);
    sym_put32(hdr + 0, 0x02014b50UL);
    sym_put16(hdr + 4, 0x0314); // made by: Unix
    sym_put16(hdr + 6, 20);
    sym_put32(hdr + 16, crcs[i]);
    sym_put32(hdr + 20, (unsigned long)sizes[i]);
    sym_put32(hdr + 24, (unsigned long)sizes[i]);
    sym_put16(hdr + 28, (unsigned)namelen);
    sym_put32(hdr + 38,
              (e[i].attr ? e[i].attr
                         : (e[i].is_symlink ? 0xA1FF0000UL : 0x81A40000UL)) |
                  (e[i].dir_flag ? 0x10UL : 0UL));
    sym_put32(hdr + 42, (unsigned long)offsets[i]);
    memcpy(buf + pos, hdr, 46);
    pos += 46;
    memcpy(buf + pos, e[i].name, namelen);
    pos += namelen;
  }
  cd_size = pos - cd_start;

  memset(hdr, 0, 22);
  sym_put32(hdr + 0, 0x06054b50UL);
  sym_put16(hdr + 8, (unsigned)n);
  sym_put16(hdr + 10, (unsigned)n);
  sym_put32(hdr + 12, (unsigned long)cd_size);
  sym_put32(hdr + 16, (unsigned long)cd_start);
  memcpy(buf + pos, hdr, 22);
  pos += 22;

  fp = fopen(path, "wb");
  mu_check(fp != NULL);
  mu_assert_int_eq(pos, fwrite(buf, 1, pos, fp));
  fclose(fp);
}

static void sym_assert_link(const char *dir, const char *name,
                            const char *target) {
  char p[512];
  char got[512];
  ssize_t k;
  snprintf(p, sizeof(p), "%s/%s", dir, name);
  k = readlink(p, got, sizeof(got) - 1);
  mu_check(k >= 0);
  got[k >= 0 ? k : 0] = '\0';
  mu_assert_string_eq(target, got);
}

MU_TEST(test_extract_symlink_contained) {
  static const struct sym_entry_t entries[] = {
      {"a", ".", 1},               // depth 0, allowed
      {"a2/x", "..", 1},           // depth 1 -> 0, allowed
      {"c/foo", TESTDATA1, 0},     // regular file under a dir
      {"d/link", "../sibling", 1}, // in-tree ../sibling, allowed
      {"link", "file.txt", 1},     // benign link -> file
      {"file.txt", TESTDATA2, 0},  // benign target
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, sizeof(entries) / sizeof(entries[0]));
  mu_assert_int_eq(0, zip_extract(ZIPNAME, dir, NULL, NULL));

  sym_assert_link(dir, "a", ".");
  sym_assert_link(dir, "a2/x", "..");
  sym_assert_link(dir, "d/link", "../sibling");
  sym_assert_link(dir, "link", "file.txt");

  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_symlink_absolute_rejected) {
  static const struct sym_entry_t entries[] = {
      {"esc", "/etc/passwd", 1},
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(ZIP_EINVENTNAME, zip_extract(ZIPNAME, dir, NULL, NULL));

  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_symlink_climb_rejected) {
  static const struct sym_entry_t entries[] = {
      {"esc", "../escape", 1},
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(ZIP_EINVENTNAME, zip_extract(ZIPNAME, dir, NULL, NULL));

  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_symlink_backslash_climb_rejected) {
  // a backslash is a literal filename byte in a Unix symlink target, not a path
  // separator, so "a\b/../../escape" resolves two levels above the extraction
  // root. the containment check must not treat "\" as a separator, which would
  // count "a\b" as two levels deep and wrongly cancel the two "..".
  static const struct sym_entry_t entries[] = {
      {"esc", "a\\b/../../escape", 1},
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(ZIP_EINVENTNAME, zip_extract(ZIPNAME, dir, NULL, NULL));

  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_symlink_chained_climb_rejected) {
  // "a" -> "." is a harmless in-tree self link, but a later link whose target
  // descends through it and then climbs ("a/../secret") escapes the root: the
  // kernel resolves "a/.." from a's target (the extraction dir) so it lands in
  // the parent. the lexical depth stays non-negative, so containment must also
  // reject a ".." that follows a normal component.
  static const struct sym_entry_t entries[] = {
      {"a", ".", 1},
      {"b", "a/../secret", 1},
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  char victim[512];
  struct stat st;
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 2);
  mu_assert_int_eq(ZIP_EINVENTNAME, zip_extract(ZIPNAME, dir, NULL, NULL));

  snprintf(victim, sizeof(victim), "%s/b", dir);
  mu_check(lstat(victim, &st) != 0);

  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_symlink_dirflag_rejected) {
  // a symlink entry flagged as a directory carries no data, so the no-alloc
  // extractor leaves symlink_to untouched; without the guard "victim" would be
  // created pointing at the previous entry's target ("seedtarget")
  static const struct sym_entry_t entries[] = {
      {"seed", "seedtarget", 1, 0},
      {"victim", "victimtarget", 1, 1},
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  char p[512];
  char got[512];
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, sizeof(entries) / sizeof(entries[0]));
  mu_assert_int_eq(ZIP_EMEMNOALLOC, zip_extract(ZIPNAME, dir, NULL, NULL));

  snprintf(p, sizeof(p), "%s/victim", dir);
  mu_assert_int_eq(-1, (int)readlink(p, got, sizeof(got)));

  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_symlink_zerolen_first_rejected) {
  // a zero-length symlink as the very first entry carries no data, so the
  // no-alloc extractor never writes symlink_to and it still holds the initial
  // zeroed buffer; it must be rejected rather than create an empty-target link
  static const struct sym_entry_t entries[] = {
      {"lonely", "", 1, 0},
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  char p[512];
  char got[512];
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(ZIP_EMEMNOALLOC, zip_extract(ZIPNAME, dir, NULL, NULL));

  snprintf(p, sizeof(p), "%s/lonely", dir);
  mu_assert_int_eq(-1, (int)readlink(p, got, sizeof(got)));

  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_chardev_not_symlink) {
  // a character-device entry (S_IFCHR) shares the 0x2000 mode bit with S_IFLNK;
  // the file-type test must match S_IFLNK exactly, otherwise the extractor runs
  // the symlink() path for an entry the archive never marked as a link
  static const struct sym_entry_t entries[] = {
      {"dev", "innocent", 0, 0, 0x21FF0000UL}, // S_IFCHR | 0777
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  char p[512];
  char got[512];
  struct stat st;
  FILE *fp;
  char content[16];
  size_t nread;
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(0, zip_extract(ZIPNAME, dir, NULL, NULL));

  // it must be a regular file holding the data, not a symlink to "innocent"
  snprintf(p, sizeof(p), "%s/dev", dir);
  mu_assert_int_eq(0, lstat(p, &st));
  mu_check(S_ISREG(st.st_mode));

  fp = fopen(p, "rb");
  mu_check(fp != NULL);
  memset(content, 0, sizeof(content));
  nread = fread(content, 1, sizeof(content) - 1, fp);
  fclose(fp);
  mu_assert_int_eq((int)strlen("innocent"), (int)nread);
  mu_assert_int_eq(0, strncmp(content, "innocent", nread));

  mu_assert_int_eq(-1, (int)readlink(p, got, sizeof(got)));
  char rm[512];
  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_dotdot_name_chmod_rejected) {
  // an entry whose name normalizes to "" (e.g. "..") makes the extraction path
  // collapse to the destination directory itself; a directory-flagged entry
  // then chmods the destination to the archive's mode. it must be rejected.
  static const struct sym_entry_t entries[] = {
      {"..", "", 0, 1, 0x01FF0000UL}, // dir flag + unix mode 0777
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  struct stat st;
  char rm[512];
  mu_check(dir != NULL);
  mu_check(chmod(dir, 0700) == 0);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(ZIP_EINVENTNAME, zip_extract(ZIPNAME, dir, NULL, NULL));

  // the destination directory keeps its original permissions
  mu_assert_int_eq(0, stat(dir, &st));
  mu_assert_int_eq(0700, (int)(st.st_mode & 0777));

  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_dirflag_no_slash_chmod_rejected) {
  // a directory entry can also be spelled with the DOS directory attribute and
  // no trailing separator. nothing creates that directory, so the mode restore
  // fell through onto whatever already occupied the path: "keep.txt" went from
  // 0600 to 0777 without a byte of it being written, and zip_extract returned 0
  static const struct sym_entry_t entries[] = {
      {"keep.txt", "", 0, 1, 0x01FF0000UL}, // dir flag + unix mode 0777
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  char victim[512];
  char content[32];
  char rm[512];
  struct stat st;
  FILE *fp;
  size_t nread;
  mu_check(dir != NULL);

  // a file already in the destination that the archive never writes
  snprintf(victim, sizeof(victim), "%s/keep.txt", dir);
  fp = fopen(victim, "wb");
  mu_check(fp != NULL);
  mu_check(fwrite("SECRET", 1, 6, fp) == 6);
  fclose(fp);
  mu_check(chmod(victim, 0600) == 0);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(ZIP_ECHKDIR, zip_extract(ZIPNAME, dir, NULL, NULL));

  // it keeps both its bytes and its permissions
  mu_assert_int_eq(0, stat(victim, &st));
  mu_assert_int_eq(0600, (int)(st.st_mode & 0777));
  fp = fopen(victim, "rb");
  mu_check(fp != NULL);
  memset(content, 0, sizeof(content));
  nread = fread(content, 1, sizeof(content) - 1, fp);
  fclose(fp);
  mu_assert_int_eq(6, (int)nread);
  mu_assert_int_eq(0, strncmp(content, "SECRET", 6));

  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_dirflag_no_slash_created) {
  // the same entry on a free path: the directory is created and carries the
  // archived mode, where before nothing was created and the mode restore failed
  // on the missing path, aborting the whole extraction with ZIP_ENOPERM
  static const struct sym_entry_t entries[] = {
      {"newdir", "", 0, 1, 0x01ED0000UL}, // dir flag + unix mode 0755
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  char created[512];
  char rm[512];
  struct stat st;
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(0, zip_extract(ZIPNAME, dir, NULL, NULL));

  snprintf(created, sizeof(created), "%s/newdir", dir);
  mu_assert_int_eq(0, stat(created, &st));
  mu_check(S_ISDIR(st.st_mode));
  mu_assert_int_eq(0755, (int)(st.st_mode & 0777));

  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}

MU_TEST(test_extract_symlink_writethrough_rejected) {
  // a regular entry whose name matches a symlink stored earlier in the same
  // archive is written with fopen("wb"), which would follow that link and write
  // through it, clobbering the link target instead of creating the named file.
  // extraction removes the stale symlink first, so the bytes land at the named
  // path and the link target is left untouched.
  static const struct sym_entry_t entries[] = {
      {"config", "victim", 1, 0},   // symlink config -> victim (in-tree target)
      {"config", "ATTACKER", 0, 0}, // regular file of the same name
  };
  char tmpl[] = "ext-XXXXXX";
  char *dir = mkdtemp(tmpl);
  char victim[512];
  char config[512];
  char content[32];
  char rm[512];
  struct stat st;
  FILE *fp;
  size_t nread;
  mu_check(dir != NULL);

  // a pre-existing file in the destination that the link points at
  snprintf(victim, sizeof(victim), "%s/victim", dir);
  fp = fopen(victim, "wb");
  mu_check(fp != NULL);
  mu_check(fwrite("ORIGINAL", 1, 8, fp) == 8);
  fclose(fp);

  sym_write_zip(ZIPNAME, entries, sizeof(entries) / sizeof(entries[0]));
  mu_assert_int_eq(0, zip_extract(ZIPNAME, dir, NULL, NULL));

  // the link target keeps its original bytes; nothing was written through it
  fp = fopen(victim, "rb");
  mu_check(fp != NULL);
  memset(content, 0, sizeof(content));
  nread = fread(content, 1, sizeof(content) - 1, fp);
  fclose(fp);
  mu_assert_int_eq(8, (int)nread);
  mu_assert_int_eq(0, strncmp(content, "ORIGINAL", 8));

  // the named path is now a regular file holding the entry's own bytes, not a
  // link
  snprintf(config, sizeof(config), "%s/config", dir);
  mu_assert_int_eq(0, lstat(config, &st));
  mu_check(S_ISREG(st.st_mode));
  fp = fopen(config, "rb");
  mu_check(fp != NULL);
  memset(content, 0, sizeof(content));
  nread = fread(content, 1, sizeof(content) - 1, fp);
  fclose(fp);
  mu_assert_int_eq((int)strlen("ATTACKER"), (int)nread);
  mu_assert_int_eq(0, strncmp(content, "ATTACKER", nread));

  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}
#endif

#if ZIP_HAVE_SYMLINK
MU_TEST(test_extract_symlink_longname_rejected) {
  // a name too long for the extraction path buffer was silently truncated, so
  // the symlink got created at a shorter path than the name the escape check
  // measured depth from; the full name carries three separators while the
  // truncated link sits one level deep, so "../../../escape" passed the check
  // yet resolved outside the destination. such names must be rejected.
  char longname[512];
  size_t k = 0;
  struct sym_entry_t entries[1];
  char tmpl[] = "ext-XXXXXX";
  char *dir;
  char rm[512];

  memset(longname, 'A', 250);
  k = 250;
  longname[k++] = '/';
  memset(longname + k, 'B', 252);
  k += 252;
  memcpy(longname + k, "/xx/link", 8);
  k += 8;
  longname[k] = '\0'; // 511 chars

  entries[0].name = longname;
  entries[0].data = "../../../escape";
  entries[0].is_symlink = 1;
  entries[0].dir_flag = 0;

  dir = mkdtemp(tmpl);
  mu_check(dir != NULL);

  sym_write_zip(ZIPNAME, entries, 1);
  mu_assert_int_eq(ZIP_EINVENTNAME, zip_extract(ZIPNAME, dir, NULL, NULL));

  snprintf(rm, sizeof(rm), "rm -rf %s", dir);
  mu_check(system(rm) == 0);
}
#endif

MU_TEST(test_extract_limits) {
  struct zip_t *zip = zip_open(ZIPNAME, 0, 'r');
  struct zip_limits limits = {10, 0, 0};
  struct zip_limits got = {0, 0, 0};
  struct buffer_t buf;
  void *data = NULL;
  size_t size = 0;
  char small[64];

  mu_check(zip != NULL);
  memset((void *)&buf, 0, sizeof(struct buffer_t));

  /* every entry is larger than the per-entry bound */
  mu_assert_int_eq(0, zip_set_limits(zip, &limits));
  mu_assert_int_eq(0, zip_get_limits(zip, &got));
  mu_assert_int_eq(10, got.max_entry_uncomp_size);
  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  mu_assert_int_eq(ZIP_ELIMIT, zip_entry_read(zip, &data, &size));
  mu_check(data == NULL);
  mu_assert_int_eq(ZIP_ELIMIT,
                   zip_entry_noallocread(zip, small, sizeof(small)));
  mu_assert_int_eq(ZIP_ELIMIT, zip_entry_extract(zip, on_extract, &buf));
  mu_assert_int_eq(0, buf.size);
  mu_assert_int_eq(0, zip_entry_close(zip));

  /* cumulative bound: the first entry fits, the second crosses it */
  limits.max_entry_uncomp_size = 0;
  limits.max_total_uncomp_size = strlen(TESTDATA1) + 1;
  mu_assert_int_eq(0, zip_set_limits(zip, &limits));
  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  mu_assert_int_eq(strlen(TESTDATA1), zip_entry_read(zip, &data, &size));
  free(data);
  data = NULL;
  mu_assert_int_eq(0, zip_entry_close(zip));
  mu_assert_int_eq(0, zip_entry_open(zip, "dotfiles/.test"));
  mu_assert_int_eq(ZIP_ELIMIT, zip_entry_read(zip, &data, &size));
  mu_assert_int_eq(0, zip_entry_close(zip));

  /* entry-count bound is checked when the limits are set */
  limits.max_total_uncomp_size = 0;
  limits.max_entries = 4;
  mu_assert_int_eq(ZIP_ELIMIT, zip_set_limits(zip, &limits));
  limits.max_entries = 5;
  mu_assert_int_eq(0, zip_set_limits(zip, &limits));

  /* clearing the limits restores the unbounded behavior */
  mu_assert_int_eq(0, zip_set_limits(zip, NULL));
  mu_assert_int_eq(0, zip_entry_open(zip, "test/test-1.txt"));
  mu_assert_int_eq(strlen(TESTDATA1), zip_entry_read(zip, &data, &size));
  mu_assert_int_eq(0, strncmp(data, TESTDATA1, size));
  free(data);
  mu_assert_int_eq(0, zip_entry_close(zip));
  zip_close(zip);

  /* whole-archive extraction is rejected before anything is written */
  limits.max_entries = 0;
  limits.max_entry_uncomp_size = 10;
  mu_assert_int_eq(ZIP_ELIMIT,
                   zip_extract_with_limits(ZIPNAME, ".", &limits, NULL, NULL));
  limits.max_entry_uncomp_size = 0;
  limits.max_total_uncomp_size = 10;
  mu_assert_int_eq(ZIP_ELIMIT,
                   zip_extract_with_limits(ZIPNAME, ".", &limits, NULL, NULL));
  limits.max_total_uncomp_size = 0;
  limits.max_entries = 4;
  mu_assert_int_eq(ZIP_ELIMIT,
                   zip_extract_with_limits(ZIPNAME, ".", &limits, NULL, NULL));
  limits.max_entries = 5;
  mu_assert_int_eq(0,
                   zip_extract_with_limits(ZIPNAME, ".", &limits, NULL, NULL));
}

MU_TEST_SUITE(test_extract_suite) {
  MU_SUITE_CONFIGURE(&test_setup, &test_teardown);

  MU_RUN_TEST(test_extract);
  MU_RUN_TEST(test_extract_stream);
  MU_RUN_TEST(test_extract_cstream);
  MU_RUN_TEST(test_extract_callback_abort);
  MU_RUN_TEST(test_extract_limits);
#if ZIP_HAVE_SYMLINK
  MU_RUN_TEST(test_extract_symlink_contained);
  MU_RUN_TEST(test_extract_symlink_absolute_rejected);
  MU_RUN_TEST(test_extract_symlink_climb_rejected);
  MU_RUN_TEST(test_extract_symlink_backslash_climb_rejected);
  MU_RUN_TEST(test_extract_symlink_chained_climb_rejected);
  MU_RUN_TEST(test_extract_symlink_dirflag_rejected);
  MU_RUN_TEST(test_extract_symlink_zerolen_first_rejected);
  MU_RUN_TEST(test_extract_symlink_longname_rejected);
  MU_RUN_TEST(test_extract_chardev_not_symlink);
  MU_RUN_TEST(test_extract_dotdot_name_chmod_rejected);
  MU_RUN_TEST(test_extract_dirflag_no_slash_chmod_rejected);
  MU_RUN_TEST(test_extract_dirflag_no_slash_created);
  MU_RUN_TEST(test_extract_symlink_writethrough_rejected);
#endif
}

int main(int argc, char *argv[]) {
  UNUSED(argc);
  UNUSED(argv);

  MU_RUN_SUITE(test_extract_suite);
  MU_REPORT();
  return MU_EXIT_CODE;
}
