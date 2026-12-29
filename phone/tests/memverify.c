/* Fill MB of RAM with a changing pattern, move it, check every word. usage: memverify MB seconds threads
 * build: aarch64-linux-gnu-gcc -O2 -static -pthread memverify.c -o memverify */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
static size_t words; static time_t end; static int nthr;
struct job { pthread_t t; uint64_t *m; int id; uint64_t bad, passes; };
static inline uint64_t pat(uint64_t i, uint64_t s) { uint64_t x = (i + s) * 0x9E3779B97F4A7C15ull; return x ^ (x >> 29); }
static void *work(void *a)
{
	struct job *j = a; size_t half = words / 2;
	for (uint64_t s = j->id * 1000003ull; time(NULL) < end; s++, j->passes++) {
		for (size_t i = 0; i < half; i++) j->m[i] = pat(i, s);
		memcpy(j->m + half, j->m, half * 8);
		for (size_t i = 0; i < half; i++) if (j->m[half + i] != pat(i, s)) { if (!j->bad++) printf("WRONG word %zu\n", i); }
		for (size_t i = 0; i < half; i++) if (j->m[i] != pat(i, s)) j->bad++;
	}
	return NULL;
}
int main(int c, char **v)
{
	if (c < 4) return 2;
	nthr = atoi(v[3]); size_t bytes = (size_t)atoi(v[1]) << 20; words = bytes / nthr / 16 * 2; end = time(NULL) + atoi(v[2]);
	struct job *j = calloc(nthr, sizeof(*j)); uint64_t bad = 0, p = 0;
	for (int i = 0; i < nthr; i++) {
		j[i].id = i; j[i].m = mmap(0, words * 8, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (j[i].m == MAP_FAILED) { perror("mmap"); return 2; }
		pthread_create(&j[i].t, 0, work, &j[i]);
	}
	for (int i = 0; i < nthr; i++) { pthread_join(j[i].t, 0); bad += j[i].bad; p += j[i].passes; }
	printf("memory %s MB passes %llu wrong %llu\n", v[1], (unsigned long long)p, (unsigned long long)bad); return !!bad;
}
