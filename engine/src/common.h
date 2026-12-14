/* CF3 engine: shared helpers. */
#ifndef CF3_COMMON_H
#define CF3_COMMON_H
#include <stdint.h>
#include <stddef.h>

#define SCREEN_W 640
#define SCREEN_H 480

void log_msg(const char *fmt, ...);
void die(const char *fmt, ...);
void *xmalloc(size_t n);
void *xcalloc(size_t n, size_t k);
char *xstrdup(const char *s);

/* Reads a whole file; returns NULL if it can't be opened. */
uint8_t *read_file(const char *path, size_t *size);
/* Finds a file case-insensitively in dir (the disc's names mix case); writes the full path to out. */
int find_file_ci(const char *dir, const char *name, char *out, size_t outsz);
int str_ieq(const char *a, const char *b);

static inline uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static inline uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static inline uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static inline uint16_t le16(const uint8_t *p) { return (uint16_t)(p[1] << 8 | p[0]); }

#endif
