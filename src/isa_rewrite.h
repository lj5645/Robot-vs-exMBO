/* Loader side of the ISA rewrite (#33, #66, #9): reads a G3ISA4 table (scripts/isa_rewrite.py),
 * builds one machine-code stub per site in an area next to the image and patches each site with a
 * jmp into its stub (or an int3). The MOVBE/BMI1/LZCNT stubs save the guest's registers, call
 * isa_emulate and jump back; the RCPPS/RSQRTPS/RCPSS/RSQRTSS stubs compute 1/x or
 * 1/sqrt(x) in SSE registers, cut to an estimate's 12 bits, so the result is the same on every host
 * (#9) and the guest's own refinement gets the kind of input it was written for. Runs at load time,
 * before the image is protected; libc is fine here. */
#ifndef EXMBO_ISA_REWRITE_H
#define EXMBO_ISA_REWRITE_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "isa_emulate.h"
#include "cpu_check.h"

typedef struct {
    IsaSite *sites; uint64_t *hits;      /* hits[i] belongs to sites[i] */
    uint32_t count, unsupported;
    /* RCP/RSQRT census (#9): the scanner's count of every RCP/RSQRT encoding in the executable
     * segments (`candidates`) split into rewritten-able sites (`fp_live`), sites the stubs cannot
     * express (`fp_unsupported`), encodings its function table proves are data (`data`) and
     * encodings outside every FDE (`unproven`: neither code nor data). The loader refuses a table
     * where the four do not add up, so a live site can never vanish, and `unproven != 0` keeps the
     * caller from advertising exact FP. */
    uint32_t candidates, data, unproven, fp_live, fp_unsupported;
    uint64_t image_size; uint8_t sha256[32];
    unsigned char *image, *stubs;        /* set by isa_rewrite_apply */
} IsaTable;
/* rewritten = jmp + relocated + chained + stub_only + int3; skipped and unsupported_needed are
 * outside it. `mismatch` counts RCP/RSQRT sites whose bytes no longer match the table (a patch
 * or hook changed them): those are never downgraded, the caller must refuse to start.
 * `fp_total` is every live RCP/RSQRT site the rewrite was asked for and `fp` the ones it really
 * rewrote exactly: the exact-FP capability bit may only be advertised when they are equal. */
typedef struct { uint32_t rewritten, jmp, relocated, chained, stub_only, int3, skipped, unsupported_needed, mismatch, fp, fp_total; } IsaReport;
enum { ISA_STUB_BYTES = 256 };
/* Where a stub keeps the 32 one-float constants its RCP/RSQRT sequence takes from memory. */
enum { ISA_STUB_ONESHIFT = ISA_STUB_BYTES - 32 };
/* ...and, before them, the mask that leaves a result the precision of a hardware estimate. */
enum { ISA_STUB_MASKSHIFT = ISA_STUB_BYTES - 64 };
/* Keeps sign, exponent and the top 12 fraction bits (relative error below 2^-12, the
 * instructions' own bound is 1.5 * 2^-12). */
#define ISA_FP_ESTIMATE_MASK 0xfffff800u

/* Parses a G3ISA4 file (spec 4.4). NULL and one stderr line ("ISA: <reason>") when invalid. */
IsaTable *isa_table_load(const char *path);
/* 0 when size and sha256 match the image. */
int isa_table_matches(const IsaTable *t, const unsigned char *image, uint64_t size);
size_t isa_stub_area_size(const IsaTable *t);           /* count * ISA_STUB_BYTES */
unsigned isa_site_set(const IsaSite *s);                 /* CPU_SET_* of the kind */
/* Rewrites the sites whose set is in `sets` (spec 5.4). Writes nothing and returns
 * unsupported_needed > 0 when a needed site is UNSUPPORTED. `stubs` has isa_stub_area_size bytes, RW.
 * A JMP_RELOCATE site whose next instruction no longer matches becomes INT3 (its mode in t changes);
 * each skipped or downgraded site gets one stderr line. An RCP/RSQRT site never changes mode: its
 * bytes must still match, or `mismatch` counts it and nothing is patched. A live RCP/RSQRT site the
 * stubs cannot rewrite (no rel32 range, no room for the stub, a broken chain) is counted in
 * fp_total but not in fp, so the caller does not advertise exact FP for a partial rewrite. */
IsaReport isa_rewrite_apply(IsaTable *t, unsigned char *image, unsigned char *stubs, unsigned sets);

/* The SSE state of the interrupted thread: the 16 XMM registers, 128 bits each (reg[i] holds
 * xmm<i>, in the order the CPU stores them, lane 0 = bits 31:0), and its MXCSR. A signal handler
 * starts with the host's default FP control word, not the thread's, so the trap path carries the
 * interrupted MXCSR here too. A VEX instruction's clear of bits 255:128 is not represented: the
 * scanners never leave a VEX RCP/RSQRT site trapped. */
typedef struct { uint32_t reg[16][4]; uint32_t mxcsr; } IsaXmm;
/* Runs a trapped RCP/RSQRT site (legacy scalar or packed encoding) on regs and the thread's SSE
 * state: isa_emulate_fp computes the same exact 1/x / 1/sqrt(x) as the stubs — 1.0f/denom in SSE
 * under xmm->mxcsr (the guest runs with MXCSR pinned to the console's 12-bit 0x9fc0), cut to
 * ISA_FP_ESTIMATE_MASK — and writes the destination register; a scalar leaves bits 127:32 of the
 * destination as they were (a register source's upper lanes are not copied into a legacy dst).
 * The thread's MXCSR after the arithmetic (status flags included) is stored back into xmm->mxcsr;
 * the caller's own MXCSR is restored before returning. Memory operands are read from the image as
 * isa_emulate_set_image laid it out (RIP-relative: image + disp). `image` is the loaded image
 * base for RIP-relative operands. */
void isa_emulate_fp(const IsaSite *site, const IsaRegs *regs, IsaXmm *xmm, const unsigned char *image);
/* int3 at `address` (the CC byte): 1 when it is a rewritten INT3 site; regs updated (and xmm, when
 * the site is an RCP/RSQRT one; xmm is required for those and ignored otherwise), *next_rip = site
 * + its length. 0 otherwise, with regs, xmm and *next_rip untouched (a trapped RCP/RSQRT site
 * returns 0 when xmm is NULL: the caller could not hand over the thread's registers). */
int isa_rewrite_trap(IsaTable *t, uintptr_t address, IsaRegs *regs, IsaXmm *xmm, uintptr_t *next_rip);
/* Site index whose stub holds rip, or -1. */
int isa_rewrite_site_of_stub(const IsaTable *t, uintptr_t rip);
/* "ISA: most executed sites:" then up to 10 lines "  0x<offset> <mnemonic> <hits>" (hits > 0 only),
 * descending hits, ties by ascending offset. */
void isa_rewrite_report(const IsaTable *t, FILE *out);
/* "movbe", "lzcnt", "tzcnt", "andn", "bextr", "blsi", "blsmsk", "blsr", "vcvtph2ps", "vcvtps2ph",
 * "rcpps", "rsqrtps", "rcpss", "rsqrtss"; "?" otherwise. */
const char *isa_kind_name(uint8_t kind);

#endif
