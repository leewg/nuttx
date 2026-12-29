/****************************************************************************
 * libs/libc/machine/loongarch/arch_elf.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>

#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <nuttx/debug.h>
#include <stdlib.h>
#include <string.h>

#include <arch/barriers.h>
#include <nuttx/elf.h>

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* Instruction immediate field helpers */
#define LA64_S_10_5(v) (((v) & 0x1f) << 10)
#define LA64_S_10_12(v) (((v) & 0xfff) << 10)
#define LA64_S_10_16(v) (((v) & 0xffff) << 10)
#define LA64_S_5_20(v) (((v) & 0xfffff) << 5)
#define LA64_U_10_12(v) (((v) & 0xfff) << 10)
#define LA64_U(v) ((v) & 0xffffffff)

/* SOP stack depth */

#define LA64_SOP_STACK_DEPTH 16

/****************************************************************************
 * Private Data Types
 ****************************************************************************/

struct la64_sop_stack_s {
  uint64_t stack[LA64_SOP_STACK_DEPTH];
  int top;
};

/****************************************************************************
 * Private Data
 ****************************************************************************/

static struct la64_sop_stack_s g_sop_stack;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static inline uint16_t la64_read_u16(uintptr_t addr) {
  uint16_t v;
  memcpy(&v, (const void *)addr, sizeof(v));
  return v;
}

static inline void la64_write_u16(uintptr_t addr, uint16_t v) {
  memcpy((void *)addr, &v, sizeof(v));
}

static inline uint32_t la64_read_u32(uintptr_t addr) {
  uint32_t v;
  memcpy(&v, (const void *)addr, sizeof(v));
  return v;
}

static inline void la64_write_u32(uintptr_t addr, uint32_t v) {
  memcpy((void *)addr, &v, sizeof(v));
}

static inline uint64_t la64_read_u64(uintptr_t addr) {
  uint64_t v;
  memcpy(&v, (const void *)addr, sizeof(v));
  return v;
}

static inline void la64_write_u64(uintptr_t addr, uint64_t v) {
  memcpy((void *)addr, &v, sizeof(v));
}

static void la64_sop_push(struct la64_sop_stack_s *s, uint64_t v) {
  ASSERT(s->top < LA64_SOP_STACK_DEPTH);
  s->stack[s->top++] = v;
}

static uint64_t la64_sop_pop(struct la64_sop_stack_s *s) {
  ASSERT(s->top > 0);
  return s->stack[--s->top];
}

/****************************************************************************
 * Name: la64_patch_insn
 *
 * Description:
 *   Patch an instruction immediate field based on the relocation type.
 *
 ****************************************************************************/

static int la64_patch_insn(uint32_t *insn, uint64_t val, uint32_t rtype) {
  uint32_t v = (uint32_t)val;

  switch (rtype) {
  case R_LARCH_SOP_POP_32_S_10_5:
    *insn = (*insn & ~LA64_S_10_5(0x1f)) | LA64_S_10_5(v);
    break;

  case R_LARCH_SOP_POP_32_S_10_12:
    *insn = (*insn & ~LA64_S_10_12(0xfff)) | LA64_S_10_12(v);
    break;

  case R_LARCH_SOP_POP_32_S_10_16:
    *insn = (*insn & ~LA64_S_10_16(0xffff)) | LA64_S_10_16(v);
    break;

  case R_LARCH_SOP_POP_32_S_10_16_S2:
    *insn = (*insn & ~LA64_S_10_16(0xffff)) | LA64_S_10_16(v >> 2);
    break;

  case R_LARCH_SOP_POP_32_S_5_20:
    *insn = (*insn & ~LA64_S_5_20(0xfffff)) | LA64_S_5_20(v);
    break;

  case R_LARCH_SOP_POP_32_S_0_5_10_16_S2:
    /* I21 format: offs[15:0] -> bits [25:10], offs[20:16] -> bits [4:0] */
    v >>= 2;
    *insn = (*insn & ~(LA64_S_10_16(0xffff) | 0x1f)) | LA64_S_10_16(v) |
            ((v >> 16) & 0x1f);
    break;

  case R_LARCH_SOP_POP_32_S_0_10_10_16_S2:
    /* I26 format: offs[15:0] -> bits [25:10], offs[25:16] -> bits [9:0] */
    v >>= 2;
    *insn = (*insn & ~(LA64_S_10_16(0xffff) | 0x3ff)) | LA64_S_10_16(v) |
            ((v >> 16) & 0x3ff);
    break;

  case R_LARCH_SOP_POP_32_U_10_12:
    *insn = (*insn & ~LA64_U_10_12(0xfff)) | LA64_U_10_12(v);
    break;

  case R_LARCH_SOP_POP_32_U:
    *insn = LA64_U(v);
    break;

  default:
    berr("ERROR: Unsupported SOP pop type: %u\n", rtype);
    return -EINVAL;
  }

  UP_ISB();
  return OK;
}

/****************************************************************************
 * Name: la64_patch_branch
 *
 * Description:
 *   Patch LoongArch PC-relative branch instruction offset (Linux 6.6
 *additions). B16:  offs[15:0]  -> bits [25:10] B21:  offs[15:0]  -> bits
 *[25:10], offs[20:16] -> bits [4:0] B26:  offs[15:0]  -> bits [25:10],
 *offs[25:16] -> bits [9:0]
 *
 ****************************************************************************/

static int la64_patch_branch(uint32_t *insn, int64_t off, uint32_t rtype) {
  int64_t v;

  if ((off & 3) != 0) {
    berr("ERROR: Unaligned branch offset: %" PRIx64 " (type=%u)\n", off, rtype);
    return -EINVAL;
  }

  v = off >> 2;

  switch (rtype) {
  case R_LARCH_B16:
    if (v < -(1LL << 15) || v >= (1LL << 15)) {
      berr("ERROR: B16 offset overflow: %" PRId64 "\n", off);
      return -EINVAL;
    }

    *insn = (*insn & ~(0xffff << 10)) | (((uint32_t)v & 0xffff) << 10);
    break;

  case R_LARCH_B21:
    if (v < -(1LL << 20) || v >= (1LL << 20)) {
      berr("ERROR: B21 offset overflow: %" PRId64 "\n", off);
      return -EINVAL;
    }

    *insn = (*insn & ~((0xffffU << 10) | 0x1fU)) |
            (((uint32_t)v & 0xffffU) << 10) | (((uint32_t)v >> 16) & 0x1fU);
    break;

  case R_LARCH_B26:
    if (v < -(1LL << 25) || v >= (1LL << 25)) {
      berr("ERROR: B26 offset overflow: %" PRId64 "\n", off);
      return -EINVAL;
    }

    *insn = (*insn & ~((0xffffU << 10) | 0x3ffU)) |
            (((uint32_t)v & 0xffffU) << 10) | (((uint32_t)v >> 16) & 0x3ffU);
    break;

  default:
    return -EINVAL;
  }

  UP_ISB();
  return OK;
}

/****************************************************************************
 * Name: la64_apply_uleb128
 *
 * Description:
 *   Apply R_LARCH_ADD_ULEB128 / R_LARCH_SUB_ULEB128 in-place.
 *   Both relocations always appear in pairs on the same ULEB128 slot.
 *
 ****************************************************************************/

static void la64_apply_uleb128(uint8_t *p, uint64_t val, bool is_add) {
  uint64_t cur = 0;
  uint32_t shift = 0;
  uint8_t *q = p;
  uint8_t byte;

  do {
    byte = *q++;
    cur |= (uint64_t)(byte & 0x7fU) << shift;
    shift += 7;
  } while ((byte & 0x80U) != 0);

  cur = is_add ? (cur + val) : (cur - val);

  /* Write back with the same encoded byte length */

  while (p < q) {
    byte = (uint8_t)(cur & 0x7fU);
    cur >>= 7;
    if (p + 1 < q) {
      byte |= 0x80U;
    }

    *p++ = byte;
  }
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: up_checkarch
 *
 * Description:
 *   Given the ELF header in 'hdr', verify that the ELF file is appropriate
 *   for the current, configured architecture.  Every architecture that uses
 *   the ELF loader must provide this function.
 *
 * Input Parameters:
 *   hdr - The ELF header read from the ELF file.
 *
 * Returned Value:
 *   True if the architecture supports this ELF file.
 *
 ****************************************************************************/

bool up_checkarch(const Elf_Ehdr *ehdr) {
  if (ehdr->e_machine != EM_LOONGARCH) {
    berr("ERROR: Not for LoongArch: e_machine=%04x\n", ehdr->e_machine);
    return false;
  }

  if (ehdr->e_ident[EI_CLASS] != ELFCLASS64) {
    berr("ERROR: Need 64-bit objects: e_ident[EI_CLASS]=%02x\n",
         ehdr->e_ident[EI_CLASS]);
    return false;
  }

  if (ehdr->e_ident[EI_DATA] != ELFDATA2LSB) {
    berr("ERROR: Wrong endian-ness: e_ident[EI_DATA]=%02x\n",
         ehdr->e_ident[EI_DATA]);
    return false;
  }

  return true;
}

/****************************************************************************
 * Name: up_relocate
 *
 * Description:
 *   Perform an architecture-specific ELF relocation.  Every architecture
 *   that uses the ELF loader must provide this function.
 *
 * Input Parameters:
 *   rel - The relocation type
 *   sym - The ELF symbol structure containing the fully resolved value.
 *         There are a few relocation types for a few architectures that do
 *         not require symbol information.  For those, this value will be
 *         NULL.  Implementations of these functions must be able to handle
 *         that case.
 *   addr - The address that requires the relocation.
 *
 * Returned Value:
 *   Zero (OK) if the relocation was successful.  Otherwise, a negated errno
 *   value indicating the cause of the relocation failure.
 *
 ****************************************************************************/

int up_relocate(const Elf_Rel *rel, const Elf_Sym *sym, uintptr_t addr,
                void *arch_data) {
  berr("ERROR: REL relocation not supported on LoongArch\n");
  return -ENOSYS;
}

/****************************************************************************
 * Name: up_relocateadd
 *
 * Description:
 *   LoongArch RELA relocation handler (psABI v2.00+).
 *
 *   Supports SOP stack machine relocations, direct PC-relative/PCALA
 *   relocations, B16/B21/B26 branch relocations, and ADD/SUB data
 *   relocations (including ADD6/SUB6 and ADD_ULEB128/SUB_ULEB128).
 *
 ****************************************************************************/

int up_relocateadd(const Elf_Rela *rel, const Elf_Sym *sym, uintptr_t addr,
                   void *arch_data) {
  uint32_t rtype = ELF64_R_TYPE(rel->r_info);
  uint64_t sym_val = (sym != NULL) ? (uint64_t)sym->st_value : 0;
  uint64_t s_a = sym_val + (uint64_t)rel->r_addend;
  int64_t pc_rel = (int64_t)s_a - (int64_t)addr;
  uint32_t *insn = (uint32_t *)addr;
  uint64_t v;

  switch (rtype) {
    /* ---- Standard / marker relocations ---- */

  case R_LARCH_NONE:
  case R_LARCH_RELAX:      /* Linker relaxation marker */
  case R_LARCH_ALIGN:      /* Linker alignment marker */
  case R_LARCH_DELETE:     /* Linker delete marker */
  case R_LARCH_MARK_LA:    /* SOP sequence marker */
  case R_LARCH_MARK_PCREL: /* SOP sequence marker */
    g_sop_stack.top = 0;
    return OK;

  case R_LARCH_32:
    la64_write_u32(addr, (uint32_t)s_a);
    UP_ISB();
    return OK;

  case R_LARCH_64:
    la64_write_u64(addr, s_a);
    UP_ISB();
    return OK;

  case R_LARCH_RELATIVE:
    la64_write_u64(addr, (uint64_t)addr + (uint64_t)rel->r_addend);
    UP_ISB();
    return OK;

  case R_LARCH_32_PCREL:
    la64_write_u32(addr, (uint32_t)pc_rel);
    UP_ISB();
    return OK;

  case R_LARCH_64_PCREL:
    la64_write_u64(addr, (uint64_t)pc_rel);
    UP_ISB();
    return OK;

    /* ---- Branch relocations (PC-relative) ---- */

  case R_LARCH_B16:
  case R_LARCH_B21:
  case R_LARCH_B26:
    return la64_patch_branch(insn, pc_rel, rtype);

  case R_LARCH_PCREL20_S2:
    if ((pc_rel & 3) != 0 || pc_rel < -(1LL << 21) || pc_rel >= (1LL << 21)) {
      berr("ERROR: PCREL20_S2 out of range/unaligned: %" PRIx64 "\n", pc_rel);
      return -EINVAL;
    }

    *insn = (*insn & ~(0xfffffU << 5)) |
            (((uint32_t)(pc_rel >> 2) & 0xfffffU) << 5);
    UP_ISB();
    return OK;

    /* ---- psABI v2.00 ABS/PCALA relocations ---- */

  case R_LARCH_ABS_HI20:
    *insn =
        (*insn & ~(0xfffffU << 5)) | (((uint32_t)(s_a >> 12) & 0xfffffU) << 5);
    UP_ISB();
    return OK;

  case R_LARCH_ABS_LO12:
    *insn = (*insn & ~(0xfffU << 10)) | (((uint32_t)s_a & 0xfffU) << 10);
    UP_ISB();
    return OK;

  case R_LARCH_ABS64_LO20:
    *insn =
        (*insn & ~(0xfffffU << 5)) | (((uint32_t)(s_a >> 32) & 0xfffffU) << 5);
    UP_ISB();
    return OK;

  case R_LARCH_ABS64_HI12:
    *insn =
        (*insn & ~(0xfffU << 10)) | (((uint32_t)(s_a >> 52) & 0xfffU) << 10);
    UP_ISB();
    return OK;

  case R_LARCH_PCALA_HI20: {
    /* +0x800 compensates for sign-extension of paired PCALA_LO12 */
    int64_t val = (int64_t)((s_a + 0x800ULL) & ~0xfffULL) -
                  (int64_t)((uint64_t)addr & ~0xfffULL);
    *insn =
        (*insn & ~(0xfffffU << 5)) | (((uint32_t)(val >> 12) & 0xfffffU) << 5);
    UP_ISB();
    return OK;
  }

  case R_LARCH_PCALA_LO12:
    *insn = (*insn & ~(0xfffU << 10)) | (((uint32_t)s_a & 0xfffU) << 10);
    UP_ISB();
    return OK;

  case R_LARCH_PCALA64_LO20: {
    int64_t val = (int64_t)((s_a + 0x800ULL) & ~0xfffULL) -
                  (int64_t)((uint64_t)addr & ~0xfffULL);
    if (s_a & 0x80000000ULL) {
      val += 0x100000000LL;
    }

    *insn =
        (*insn & ~(0xfffffU << 5)) | (((uint32_t)(val >> 32) & 0xfffffU) << 5);
    UP_ISB();
    return OK;
  }

  case R_LARCH_PCALA64_HI12: {
    int64_t val = (int64_t)((s_a + 0x800ULL) & ~0xfffULL) -
                  (int64_t)((uint64_t)addr & ~0xfffULL);
    if (s_a & 0x80000000ULL) {
      val += 0x100000000LL;
    }

    *insn =
        (*insn & ~(0xfffU << 10)) | (((uint32_t)(val >> 52) & 0xfffU) << 10);
    UP_ISB();
    return OK;
  }

    /* ---- SOP stack machine ---- */

  case R_LARCH_SOP_PUSH_PCREL:
    la64_sop_push(&g_sop_stack, (uint64_t)pc_rel);
    return OK;

  case R_LARCH_SOP_PUSH_ABSOLUTE:
    la64_sop_push(&g_sop_stack, s_a);
    return OK;

  case R_LARCH_SOP_PUSH_PLT_PCREL:
    la64_sop_push(&g_sop_stack, (uint64_t)pc_rel);
    return OK;

  case R_LARCH_SOP_PUSH_DUP:
    v = la64_sop_pop(&g_sop_stack);
    la64_sop_push(&g_sop_stack, v);
    la64_sop_push(&g_sop_stack, v);
    return OK;

  case R_LARCH_SOP_ASSERT:
    ASSERT(la64_sop_pop(&g_sop_stack) != 0);
    return OK;

  case R_LARCH_SOP_NOT:
    la64_sop_push(&g_sop_stack, !la64_sop_pop(&g_sop_stack));
    return OK;

  case R_LARCH_SOP_SUB: {
    uint64_t a = la64_sop_pop(&g_sop_stack);
    uint64_t b = la64_sop_pop(&g_sop_stack);
    la64_sop_push(&g_sop_stack, b - a);
  }
    return OK;

  case R_LARCH_SOP_SL: {
    uint64_t a = la64_sop_pop(&g_sop_stack);
    uint64_t b = la64_sop_pop(&g_sop_stack);
    la64_sop_push(&g_sop_stack, b << a);
  }
    return OK;

  case R_LARCH_SOP_SR: {
    uint64_t a = la64_sop_pop(&g_sop_stack);
    uint64_t b = la64_sop_pop(&g_sop_stack);
    la64_sop_push(&g_sop_stack, b >> a);
  }
    return OK;

  case R_LARCH_SOP_ADD: {
    uint64_t a = la64_sop_pop(&g_sop_stack);
    uint64_t b = la64_sop_pop(&g_sop_stack);
    la64_sop_push(&g_sop_stack, b + a);
  }
    return OK;

  case R_LARCH_SOP_AND: {
    uint64_t a = la64_sop_pop(&g_sop_stack);
    uint64_t b = la64_sop_pop(&g_sop_stack);
    la64_sop_push(&g_sop_stack, b & a);
  }
    return OK;

  case R_LARCH_SOP_IF_ELSE: {
    uint64_t a = la64_sop_pop(&g_sop_stack);
    uint64_t b = la64_sop_pop(&g_sop_stack);
    uint64_t c = la64_sop_pop(&g_sop_stack);
    la64_sop_push(&g_sop_stack, a ? b : c);
  }
    return OK;

  case R_LARCH_SOP_POP_32_S_10_5:
  case R_LARCH_SOP_POP_32_U_10_12:
  case R_LARCH_SOP_POP_32_S_10_12:
  case R_LARCH_SOP_POP_32_S_10_16:
  case R_LARCH_SOP_POP_32_S_10_16_S2:
  case R_LARCH_SOP_POP_32_S_5_20:
  case R_LARCH_SOP_POP_32_S_0_5_10_16_S2:
  case R_LARCH_SOP_POP_32_S_0_10_10_16_S2:
  case R_LARCH_SOP_POP_32_U:
    return la64_patch_insn(insn, la64_sop_pop(&g_sop_stack), rtype);

    /* ---- ADD/SUB data relocations ---- */

  case R_LARCH_ADD6: {
    uint8_t *p = (uint8_t *)addr;
    *p = (*p & 0xc0U) | ((*p + (uint8_t)s_a) & 0x3fU);
  }
    return OK;

  case R_LARCH_ADD8:
    *(uint8_t *)addr += (uint8_t)s_a;
    return OK;

  case R_LARCH_ADD16:
    la64_write_u16(addr, la64_read_u16(addr) + (uint16_t)s_a);
    return OK;

  case R_LARCH_ADD24: {
    uint8_t *p = (uint8_t *)addr;
    uint32_t cur = p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
    cur += (uint32_t)s_a;
    p[0] = cur & 0xff;
    p[1] = (cur >> 8) & 0xff;
    p[2] = (cur >> 16) & 0xff;
  }
    return OK;

  case R_LARCH_ADD32:
    la64_write_u32(addr, la64_read_u32(addr) + (uint32_t)s_a);
    return OK;

  case R_LARCH_ADD64:
    la64_write_u64(addr, la64_read_u64(addr) + s_a);
    return OK;

  case R_LARCH_SUB6: {
    uint8_t *p = (uint8_t *)addr;
    *p = (*p & 0xc0U) | ((*p - (uint8_t)s_a) & 0x3fU);
  }
    return OK;

  case R_LARCH_SUB8:
    *(uint8_t *)addr -= (uint8_t)s_a;
    return OK;

  case R_LARCH_SUB16:
    la64_write_u16(addr, la64_read_u16(addr) - (uint16_t)s_a);
    return OK;

  case R_LARCH_SUB24: {
    uint8_t *p = (uint8_t *)addr;
    uint32_t cur = p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
    cur -= (uint32_t)s_a;
    p[0] = cur & 0xff;
    p[1] = (cur >> 8) & 0xff;
    p[2] = (cur >> 16) & 0xff;
  }
    return OK;

  case R_LARCH_SUB32:
    la64_write_u32(addr, la64_read_u32(addr) - (uint32_t)s_a);
    return OK;

  case R_LARCH_SUB64:
    *(uint64_t *)addr -= s_a;
    la64_write_u64(addr, la64_read_u64(addr) - s_a);
    return OK;

  case R_LARCH_ADD_ULEB128:
    la64_apply_uleb128((uint8_t *)addr, s_a, true);
    return OK;

  case R_LARCH_SUB_ULEB128:
    la64_apply_uleb128((uint8_t *)addr, s_a, false);
    return OK;

    /* ---- TLS / dynamic linker (not supported in static NuttX) ---- */

  case R_LARCH_COPY:
  case R_LARCH_JUMP_SLOT:
  case R_LARCH_TLS_DTPMOD32:
  case R_LARCH_TLS_DTPMOD64:
  case R_LARCH_TLS_DTPREL32:
  case R_LARCH_TLS_DTPREL64:
  case R_LARCH_TLS_TPREL32:
  case R_LARCH_TLS_TPREL64:
  case R_LARCH_IRELATIVE:
    berr("ERROR: Dynamic/TLS relocation not supported: %u\n", rtype);
    return -EINVAL;

  default:
    berr("ERROR: Unsupported LoongArch relocation: %u\n", rtype);
    return -EINVAL;
  }
}
