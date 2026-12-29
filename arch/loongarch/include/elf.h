/****************************************************************************
 * arch/loongarch/include/elf.h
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

#ifndef __ARCH_LOONGARCH_INCLUDE_ELF_H
#define __ARCH_LOONGARCH_INCLUDE_ELF_H

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* ELF header e_flags defines. */

/* The ABI of a file. */
#define EF_LARCH_ABI_LP32   0x00000001  /* LP32 ABI.  */
#define EF_LARCH_ABI_LP64   0x00000003  /* LP64 ABI  */
#define EF_LARCH_ABI        0x00000003

/* LoongArch relocation types used by the dynamic linker */
#define R_LARCH_NONE            0
#define R_LARCH_32              1
#define R_LARCH_64              2
#define R_LARCH_RELATIVE        3
#define R_LARCH_COPY            4
#define R_LARCH_JUMP_SLOT       5
#define R_LARCH_TLS_DTPMOD32    6
#define R_LARCH_TLS_DTPMOD64    7
#define R_LARCH_TLS_DTPREL32    8
#define R_LARCH_TLS_DTPREL64    9
#define R_LARCH_TLS_TPREL32     10
#define R_LARCH_TLS_TPREL64     11
#define R_LARCH_IRELATIVE       12

/* Static relocations (SOP stack mochine) */
#define R_LARCH_MARK_LA         20
#define R_LARCH_MARK_PCREL      21
#define R_LARCH_SOP_PUSH_PCREL      22
#define R_LARCH_SOP_PUSH_ABSOLUTE   23
#define R_LARCH_SOP_PUSH_DUP        24
#define R_LARCH_SOP_PUSH_GPREL      25
#define R_LARCH_SOP_PUSH_TLS_TPREL  26
#define R_LARCH_SOP_PUSH_TLS_GOT    27
#define R_LARCH_SOP_PUSH_TLS_GD     28
#define R_LARCH_SOP_PUSH_PLT_PCREL  29
#define R_LARCH_SOP_ASSERT          30
#define R_LARCH_SOP_NOT             31
#define R_LARCH_SOP_SUB             32
#define R_LARCH_SOP_SL              33
#define R_LARCH_SOP_SR              34
#define R_LARCH_SOP_ADD             35
#define R_LARCH_SOP_AND             36
#define R_LARCH_SOP_IF_ELSE         37
#define R_LARCH_SOP_POP_32_S_10_5   38
#define R_LARCH_SOP_POP_32_U_10_12  39
#define R_LARCH_SOP_POP_32_S_10_12  40
#define R_LARCH_SOP_POP_32_S_10_16  41
#define R_LARCH_SOP_POP_32_S_10_16_S2       42
#define R_LARCH_SOP_POP_32_S_5_20           43
#define R_LARCH_SOP_POP_32_S_0_5_10_16_S2   44
#define R_LARCH_SOP_POP_32_S_0_10_10_16_S2  45
#define R_LARCH_SOP_POP_32_U        46

/* ADD/SUB data relocations */
#define R_LARCH_ADD8                47
#define R_LARCH_ADD16               48
#define R_LARCH_ADD24               49
#define R_LARCH_ADD32               50
#define R_LARCH_ADD64               51
#define R_LARCH_SUB8                52
#define R_LARCH_SUB16               53
#define R_LARCH_SUB24               54
#define R_LARCH_SUB32               55
#define R_LARCH_SUB64               56
#define R_LARCH_GNU_VTINHERIT       57
#define R_LARCH_GNU_VTENTRY         58

/* PC-relative relocations (Linux 6.6 additions) */

#define R_LARCH_B16                 64
#define R_LARCH_B21                 65
#define R_LARCH_B26                 66
#define R_LARCH_ABS_HI20            67
#define R_LARCH_ABS_LO12            68
#define R_LARCH_ABS64_LO20          69
#define R_LARCH_ABS64_HI12          70
#define R_LARCH_PCALA_HI20          71
#define R_LARCH_PCALA_LO12          72
#define R_LARCH_PCALA64_LO20        73
#define R_LARCH_PCALA64_HI12        74
#define R_LARCH_GOT_PC_HI20         75
#define R_LARCH_GOT_PC_LO12         76
#define R_LARCH_GOT64_PC_LO20       77
#define R_LARCH_GOT64_PC_HI12       78
#define R_LARCH_GOT_HI20            79
#define R_LARCH_GOT_LO12            80
#define R_LARCH_GOT64_LO20          81
#define R_LARCH_GOT64_HI12          82
#define R_LARCH_TLS_LE_HI20         83
#define R_LARCH_TLS_LE_LO12         84
#define R_LARCH_TLS_LE64_LO20       85
#define R_LARCH_TLS_LE64_HI12       86
#define R_LARCH_TLS_IE_PC_HI20      87
#define R_LARCH_TLS_IE_PC_LO12      88
#define R_LARCH_TLS_IE64_PC_LO20    89
#define R_LARCH_TLS_IE64_PC_HI12    90
#define R_LARCH_TLS_IE_HI20         91
#define R_LARCH_TLS_IE_LO12         92
#define R_LARCH_TLS_IE64_LO20       93
#define R_LARCH_TLS_IE64_HI12       94
#define R_LARCH_TLS_LD_PC_HI20      95
#define R_LARCH_TLS_LD_HI20         96
#define R_LARCH_TLS_GD_PC_HI20      97
#define R_LARCH_TLS_GD_HI20         98
#define R_LARCH_32_PCREL            99
#define R_LARCH_RELAX               100
#define R_LARCH_DELETE              101
#define R_LARCH_ALIGN               102
#define R_LARCH_PCREL20_S2          103
#define R_LARCH_ADD6                105
#define R_LARCH_SUB6                106
#define R_LARCH_ADD_ULEB128         107
#define R_LARCH_SUB_ULEB128         108
#define R_LARCH_64_PCREL            109

#define EM_ARCH                     EM_LOONGARCH
#define EF_FLAG                     0

#define ELF64_R_TYPE(i)                     ((i) & 0xffffffff)

/****************************************************************************
 * Public Types
 ****************************************************************************/

#ifndef __ASSEMBLY__

/* ELF register definitions */

/*
 * General purpose have the following registers:
 *  Register    Number
 *  GPRs          32
 *  ORIG_A0       1
 *  ERA           1
 *  BADVADDR      1
 *  CRMD          1
 *  PRMD          1
 *  EUEN          1
 *  ECFG          1
 *  ESTAT         1
 *  Reserved      5
 */
#define ELF_NGREG   45

/*
 * Floating point have the following registers:
 *  Register    Number
 *  FPR       32
 *  FCC       1
 *  FCSR      1
 */
#define ELF_NFPREG	34

typedef unsigned long elf_greg_t;
typedef elf_greg_t elf_gregset_t[ELF_NGREG];

typedef double elf_fpreg_t;
typedef elf_fpreg_t elf_fpregset_t[ELF_NFPREG];

#endif /* __ASSEMBLY__ */
#endif /* __ARCH_LOONGARCH_INCLUDE_ELF_H */
