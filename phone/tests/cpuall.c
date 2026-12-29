/* Wide CPU check for Kryo (ARMv8.0 + crc + crypto). Build on the phone: gcc -O2 -march=armv8-a+crc+crypto cpuall.c -o cpuall
 * cpuall gen FILE [seed]     random blocks of every data-processing instruction class, plus reference results (run at a safe voltage)
 * cpuall run FILE SECONDS    repeat everything, compare with the reference; exit 1 on any difference */
#define _GNU_SOURCE
#include <sched.h>
#include <arm_neon.h>
#include <arm_acle.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
typedef uint64_t u; typedef uint32_t w;
#define NB 3000
#define NI 160
#define NK 9
static const char *T[] = { /* instruction classes: 22 bits, then Rn and Rd are random */
 "0100111000""10100""xxxxx""10","0100111000""10100""xxxxx""10","01011110000""xxxxx""0xxx00","0101111000""10100""xxxxx""10",
 "01x11110xx1xxxxxxxxxx1","01x11110xx10000xxxxx10","01x11110xx11000xxxxx10","01x11111xxxxxxxxxxxxx0","01x111110xxxxxxxxxxxx1","01x11110xx1xxxxxxxxx00",
 "0x001110xx0xxxxx0xxx00","0x001110xx0xxxxx0xxx10","0x101110xx0xxxxx0xxxx0","0xx01110000xxxxx0xxxx1","0xx01110xx1xxxxxxxxxx1","0xx01110xx1xxxxxxxxx00",
 "0xx01110xx10000xxxxx10","0xx01110xx11000xxxxx10","0xx0111100000xxxxxxxx1","0xx011110xxxxxxxxxxxx1","0xx01111xxxxxxxxxxxxx0",
 "x0011110xx1xxxxx000000","x0011110xx0xxxxxxxxxxx","00011110xx1xxxxxx10000","00011110xx1xxxxxxx1000","00011110xx1xxxxxxxx100","00011110xx1xxxxxxxxx01",
 "00011110xx1xxxxxxxxx10","00011110xx1xxxxxxxxx11","00011111xxxxxxxxxxxxxx",
 "xxx10001xxxxxxxxxxxxxx","xxx100100xxxxxxxxxxxxx","xxx100101xxxxxxxxxxxxx","xxx100110xxxxxxxxxxxxx","xxx100111xxxxxxxxxxxxx",
 "xxx01010xxxxxxxxxxxxxx","xxx01011xx0xxxxxxxxxxx","xxx01011xx1xxxxxxxxxxx","xxx11010000xxxxxxxxxxx","xxx11010010xxxxxxxxxxx","xxx11010100xxxxxxxxxxx",
 "x0x11010110xxxxxxxxxxx","10011010110xxxxx010x11","x1x1101011000000xxxxxx","xxx11011xxxxxxxxxxxxxx" };
#define NT (sizeof(T) / sizeof(*T))
static struct file { w magic; w code[NB][NI]; u hash[NB]; u khash[NK]; w ok[NB]; } *F;
static u rs = 1; static u rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs * 0x2545F4914F6CDD1Dull; }
static unsigned char *S; static w *J; static sigjmp_buf jb;
extern void enter(void *state, void *code);
asm(".globl enter\nenter: stp x29,x30,[sp,-160]!\n stp x19,x20,[sp,16]\n stp x21,x22,[sp,32]\n stp x23,x24,[sp,48]\n stp x25,x26,[sp,64]\n stp x27,x28,[sp,80]\n"
    " stp d8,d9,[sp,96]\n stp d10,d11,[sp,112]\n stp d12,d13,[sp,128]\n stp d14,d15,[sp,144]\n mov x28,x0\n blr x1\n"
    " ldp x19,x20,[sp,16]\n ldp x21,x22,[sp,32]\n ldp x23,x24,[sp,48]\n ldp x25,x26,[sp,64]\n ldp x27,x28,[sp,80]\n"
    " ldp d8,d9,[sp,96]\n ldp d10,d11,[sp,112]\n ldp d12,d13,[sp,128]\n ldp d14,d15,[sp,144]\n ldp x29,x30,[sp],160\n ret\n");
static void ill(int s) { siglongjmp(jb, s); }
/* state: q0-31 at 0, x0-30 at 512, return address at 800; results the same way from 1024 */
static w *emit(w *p, const w *ins, int n) {
	*p++ = 0xF9000000 | 100 << 10 | 28 << 5 | 30;
	for (int i = 0; i < 32; i++) *p++ = 0x3DC00000 | i << 10 | 28 << 5 | i;
	for (int i = 0; i < 31; i++) if (i != 28) *p++ = 0xF9400000 | (64 + i) << 10 | 28 << 5 | i;
	*p++ = 0xEB1F03FF;
	for (int i = 0; i < n; i++) *p++ = ins[i];
	for (int i = 0; i < 32; i++) *p++ = 0x3D800000 | (64 + i) << 10 | 28 << 5 | i;
	for (int i = 0; i < 31; i++) *p++ = 0xF9000000 | (192 + i) << 10 | 28 << 5 | i;
	*p++ = 0xD53B4200; *p++ = 0xF9000000 | 223 << 10 | 28 << 5; /* flags */
	*p++ = 0xF9400000 | 100 << 10 | 28 << 5 | 30; *p++ = 0xD65F03C0; return p;
}
static void seed_state(int b) {
	u *s = (u *)S, x = b * 0x9E3779B97F4A7C15ull + 12345;
	for (int i = 0; i < 95; i++) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; u v = x * 0x2545F4914F6CDD1Dull;
		if (i < 64) { if (i % 4 == 0) v = 0x3FF0000000000000ull | v >> 12; else if (i % 4 == 2) v = (v & 0x007FFFFF007FFFFFull) | 0x3F8000003F800000ull | (v & 0x8000000080000000ull); }
		s[i] = v; }
}
static u hash_state(void) { u *s = (u *)(S + 1024), h = 1; for (int i = 0; i < 96; i++) { h = (h ^ s[i]) * 0x100000001b3ull; h ^= h >> 31; } return h; }
#define BL (NI + 140)
static u block(int b) { seed_state(b); enter(S, J + b * BL); return hash_state(); }
static int usable(w i) {
	w rd = i & 31, rn = i >> 5 & 31, g = i >> 25 & 15;
	if (rd == 28 || rd == 31) return 0;
	if (rn == 31 && ((i >> 24 & 31) == 17 || ((i >> 24 & 31) == 11 && (i >> 21 & 1)))) return 0; /* stack pointer as input */
	(void)g; w *p = J + NB * BL; p = emit(p, &i, 1); __builtin___clear_cache((char *)(J + NB * BL), (char *)p);
	seed_state(7); if (sigsetjmp(jb, 1)) return 0; enter(S, J + NB * BL); return 1;
}
/* ---- fixed tests ---- */
static u mem[1 << 17] __attribute__((aligned(4096))), mem2[1 << 17] __attribute__((aligned(4096)));
static u fold(const void *p, int n) { const u *s = p; w c = 0; u h = 0; for (int i = 0; i < n; i++) { c = __crc32cd(c, s[i]); h += s[i] ^ c; } return h ^ (u)c << 32; }
static void fill(u s) { for (int i = 0; i < 1 << 17; i++) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; mem[i] = s; } }
static __attribute__((noinline)) u k_fma(void) { /* both vector units busy: highest power */
	float32x4_t a[12]; for (int i = 0; i < 12; i++) a[i] = vdupq_n_f32(1.0f + i * .01f); float32x4_t m = vdupq_n_f32(.9999f), c = vdupq_n_f32(.0001f);
	register float32x4_t a0=a[0],a1=a[1],a2=a[2],a3=a[3],a4=a[4],a5=a[5],a6=a[6],a7=a[7],a8=a[8],a9=a[9],aa=a[10],ab=a[11];
	for (int i = 0; i < 120000; i++) {
#define Z(r) r = vfmaq_f32(c, r, m);
		Z(a0)Z(a1)Z(a2)Z(a3)Z(a4)Z(a5)Z(a6)Z(a7)Z(a8)Z(a9)Z(aa)Z(ab) }
	a[0]=a0;a[1]=a1;a[2]=a2;a[3]=a3;a[4]=a4;a[5]=a5;a[6]=a6;a[7]=a7;a[8]=a8;a[9]=a9;a[10]=aa;a[11]=ab; return fold(a, 24); }
static __attribute__((noinline)) u k_dfma(void) { /* double matrix product from the first cache */
	static double A[48][48], B[48][48], C[48][48]; for (int i = 0; i < 48; i++) for (int j = 0; j < 48; j++) { A[i][j] = 1. / (i + j + 1); B[i][j] = i * .37 - j * .21; C[i][j] = 0; }
	for (int r = 0; r < 6; r++) for (int i = 0; i < 48; i++) for (int k = 0; k < 48; k++) { float64x2_t a = vdupq_n_f64(A[i][k]); for (int j = 0; j < 48; j += 2) vst1q_f64(&C[i][j], vfmaq_f64(vld1q_f64(&C[i][j]), a, vld1q_f64(&B[k][j]))); }
	return fold(C, 48 * 48); }
static __attribute__((noinline)) u k_crypto(void) {
	uint8x16_t x = vdupq_n_u8(0x5a), k = vdupq_n_u8(0xc3); uint32x4_t s = vdupq_n_u32(0x67452301), t = vdupq_n_u32(0xefcdab89); poly64x2_t p = vreinterpretq_p64_u8(x); w c = 1;
	for (int i = 0; i < 32768; i++) { x = vaesmcq_u8(vaeseq_u8(x, k)); k = vaesimcq_u8(vaesdq_u8(k, x)); s = vsha256hq_u32(s, t, vreinterpretq_u32_u8(x)); t = vsha256su1q_u32(vsha256su0q_u32(t, s), s, t);
		t = vsha1cq_u32(t, c, s); s = vsha1su0q_u32(s, t, vreinterpretq_u32_u8(k)); p = vreinterpretq_p64_u64(veorq_u64(vreinterpretq_u64_p64(p), vreinterpretq_u64_p128(vmull_p64(vgetq_lane_u64(vreinterpretq_u64_u8(x), 0), vgetq_lane_p64(p, 1))))); c = __crc32d(c, vgetq_lane_u64(vreinterpretq_u64_u8(k), 1)); }
	u o[8]; vst1q_u8((void *)o, x); vst1q_u8((void *)(o + 2), k); vst1q_u32((void *)(o + 4), veorq_u32(s, t)); vst1q_p64((void *)(o + 6), p); return fold(o, 8) ^ c; }
static __attribute__((noinline)) u k_div(void) { u h = 1; double d = 3.7; float f = 1.3f; float64x2_t v = vdupq_n_f64(2.5);
	for (u i = 1; i < 24000; i++) { h ^= (h * 6364136223846793005ull + i) / (i * 77777 + 3); h += (int64_t)(h ^ i << 40) / -(int64_t)(i + 9); h = h << 7 | h >> 57; h *= 0x9E3779B97F4A7C15ull; d = __builtin_sqrt(d * 1.7 + i) / (d + .3); f = __builtin_sqrtf(f + i) / (f + 1.1f);
		v = vdivq_f64(vsqrtq_f64(vaddq_f64(v, vdupq_n_f64(i))), vaddq_f64(v, vdupq_n_f64(1.5))); h += (u)(d * 1e9) ^ (u)(f * 1e6f) ^ (h >> 64 - 9); }
	u o[2]; vst1q_f64((void *)o, v); return h ^ fold(o, 2); }
static __attribute__((noinline)) u k_ldst(void) { /* every load/store shape, inside and outside the caches */
	fill(99); unsigned char *a = (void *)mem, *b = (void *)mem2; u h = 0; memset(mem2, 0, sizeof mem2); /* dc zva */
	for (int i = 0; i + 160 < 1 << 19; i += 144) {
		uint8x16x4_t q4 = vld4q_u8(a + i); vst4q_u8(b + i, q4); uint16x8x3_t q3 = vld3q_u16((void *)(a + i + 3)); vst3q_u16((void *)(b + i + 65), q3); uint32x4x2_t q2 = vld2q_u32((void *)(a + i + 7)); vst2q_u32((void *)(b + i + 113), q2);
		u x, y, z; asm volatile("ldp %0,%1,[%3]\n ldrsw %2,[%3,4]\n stp %1,%0,[%4]\n strh %w2,[%4,17]\n ldrsb %w2,[%3,9]\n strb %w2,[%4,21]\n ldur %2,[%3,5]\n stur %2,[%4,27]\n ldpsw %0,%1,[%3,8]\n add %2,%2,%0\n eor %2,%2,%1" : "=&r"(x), "=&r"(y), "=&r"(z) : "r"(a + i + 16), "r"(b + i + 32) : "memory"); h += z; }
	memmove(b + 700000, b + 3, 300001); memcpy(b + 400001, a + 5, 99999); return h ^ fold(mem2, 1 << 17); }
static __attribute__((noinline)) u k_atomic(void) { static u v[8]; memset(v, 0, sizeof v); u h = 0;
	for (int i = 0; i < 20000; i++) { h += __atomic_fetch_add(&v[i & 7], i * 31ull, __ATOMIC_SEQ_CST); h ^= __atomic_exchange_n(&v[i >> 3 & 7], h, __ATOMIC_ACQ_REL); u e = v[2]; __atomic_compare_exchange_n(&v[2], &e, e + 7, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED); __atomic_thread_fence(__ATOMIC_SEQ_CST); }
	return h ^ fold(v, 8); }
static __attribute__((noinline)) u f0(u x) { return x * 3 + 1; } static __attribute__((noinline)) u f1(u x) { return x ^ x >> 5; } static __attribute__((noinline)) u f2(u x) { return x < 99 ? x : f0(x >> 9) + x; } static __attribute__((noinline)) u f3(u x) { return f1(f2(x)) - 7; }
static __attribute__((noinline)) u k_branch(void) { u (*volatile fn[4])(u) = { f0, f1, f2, f3 }; u h = 12345;
	for (int i = 0; i < 90000; i++) { h = fn[h >> 13 & 3](h) * 0x9E3779B97F4A7C15ull; if (h & 1 << 20) h += i; else if (h & 1 << 22) h ^= h >> 3; switch (h >> 50 & 7) { case 0: h++; break; case 1: h ^= 5; break; case 2: h *= 9; break; case 3: h -= i; break; case 5: h = ~h; break; case 6: h = __builtin_bswap64(h); break; } }
	return h; }
static __attribute__((noinline)) u k_chase(void) { fill(7); u i = 0, h = 0; for (int n = 0; n < 100000; n++) { i = (mem[i] + n) & ((1 << 17) - 1); h = h * 31 + i; mem[i] += h; } return h ^ fold(mem, 1 << 17); }
static __attribute__((noinline)) u k_burst(void) { u h = 0; struct timespec t = { 0, 150000 }; /* idle to full power and back: voltage dips */
	for (int i = 0; i < 6; i++) { nanosleep(&t, 0); float32x4_t a = vdupq_n_f32(1.5f), b = vdupq_n_f32(1.25f), m = vdupq_n_f32(.9997f); uint8x16_t x = vdupq_n_u8(i); for (int j = 0; j < 30000; j++) { a = vfmaq_f32(m, a, m); b = vfmsq_f32(a, b, m); x = vaesmcq_u8(vaeseq_u8(x, vreinterpretq_u8_f32(b))); } u o[4]; vst1q_f32((void *)o, b); vst1q_u8((void *)(o + 2), x); h = h * 31 + fold(o, 4); }
	return h; }
static struct { const char *n; u (*f)(void); } K[NK] = { {"float",k_fma},{"double-matrix",k_dfma},{"crypto",k_crypto},{"divide-sqrt",k_div},{"load-store",k_ldst},{"atomics",k_atomic},{"branches",k_branch},{"random-memory",k_chase},{"idle-burst",k_burst} };
int main(int c, char **v) {
	if (c < 3) return 2;
	F = mmap(0, sizeof *F, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	S = mmap((void *)0x10000000, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); J = mmap((void *)0x20000000, (NB + 1) * BL * 4 + 4096, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
	if (S == MAP_FAILED || J == MAP_FAILED) { perror("mmap"); return 2; }
	int gen = !strcmp(v[1], "gen");
	if (gen) { rs = c > 3 ? strtoull(v[3], 0, 0) * 2 + 1 : 2026; long tried = 0; static stack_t ss; ss.ss_sp = malloc(65536); ss.ss_size = 65536; sigaltstack(&ss, 0);
		struct sigaction sa = { .sa_handler = ill, .sa_flags = SA_ONSTACK }; sigaction(SIGILL, &sa, 0); sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGTRAP, &sa, 0);
		for (int b = 0; b < NB; b++) for (int i = 0; i < NI;) { const char *t = T[(b * NI + i) % NT]; w x = 0; int k = 0; do { x = 0; u r = rnd(); for (int j = 0; j < 22; j++) x = x << 1 | (t[j] == 'x' ? r >> j & 1 : (w)(t[j] - '0')); x = x << 10 | (r >> 40 & 1023); tried++; } while (!usable(x) && ++k < 4000); if (k < 4000) F->code[b][i++] = x; else { fprintf(stderr, "class %s: nothing usable\n", t); return 1; } }
		F->magic = 0x4b52594f; fprintf(stderr, "tried %ld\n", tried);
	} else { FILE *f = fopen(v[2], "r"); if (!f || fread(F, sizeof *F, 1, f) != 1 || F->magic != 0x4b52594f) return 2; }
	for (int b = 0; b < NB; b++) emit(J + b * BL, F->code[b], NI);
	__builtin___clear_cache((char *)J, (char *)(J + NB * BL));
	if (gen) { int d = 0; for (int b = 0; b < NB; b++) { F->hash[b] = block(b); F->ok[b] = 1; }
		for (int r = 0; r < 12; r++) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(r % 4, &s); sched_setaffinity(0, sizeof s, &s); for (int b = 0; b < NB; b++) if (block(b) != F->hash[b]) F->ok[b] = 0; }
		for (int b = 0; b < NB; b++) d += !F->ok[b];
		for (int k = 0; k < NK; k++) { F->khash[k] = K[k].f(); if (F->khash[k] != K[k].f()) { fprintf(stderr, "%s not repeatable\n", K[k].n); return 1; } }
		FILE *f = fopen(v[2], "w"); fwrite(F, sizeof *F, 1, f); fclose(f); printf("blocks %d, not repeatable %d\n", NB, d); return 0; }
	double T1 = atof(v[3]); struct timespec a, n; clock_gettime(CLOCK_MONOTONIC, &a); long rounds = 0, bad = 0, runs = 0; long kb[NK + 1] = {0}; int b = getpid() * 37 % NB, k = getpid() % NK;
	do { u h = K[k].f(); runs++; if (h != F->khash[k]) { bad++; kb[k]++; } k = (k + 1) % NK;
		for (int i = 0; i < 100; i++, b = (b + 1) % NB) if (F->ok[b]) for (int r = 0; r < 4; r++) { runs++; if (block(b) != F->hash[b]) { bad++; kb[NK]++; } }
		rounds++; clock_gettime(CLOCK_MONOTONIC, &n);
	} while (n.tv_sec - a.tv_sec + (n.tv_nsec - a.tv_nsec) / 1e9 < T1);
	printf("checks %ld wrong %ld", runs, bad); for (int i = 0; i <= NK; i++) if (kb[i]) printf(" [%s %ld]", i < NK ? K[i].n : "random-instructions", kb[i]); puts(""); return bad != 0;
}
