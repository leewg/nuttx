/****************************************************************************
 * arch/loongarch/src/common/la64_vectors.S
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

#include <arch/syscall.h>
#include <arch/irq.h>
#include <arch/csr.h>
#include <arch/arch.h>

#include "la64_internal.h"
#include "la64_macros.h"

/****************************************************************************
 * Public Symbols
 ****************************************************************************/

  .file "la64_vectors.S"

#if 0
  .global machine_error_entry
  .global exception_common_entry
  .global tlbrefill_error_entry
  .extern la64_vint_handler
  .extern la64_exception_handler
  .extern la64_fatal_handler

  /* MERR vector entry */
  .section .vectors.merr, "ax"
machine_error_entry:
  csrwr   t0, LA_CSR_MERRSAVE
  la.abs  t0, real_machine_error_entry
  jirl  zero, t0, 0

  /* TLB Refill vector entry */
  .section .vectors.tlb, "ax"
tlbrefill_error_entry:
  csrwr   t0, LA_CSR_TLBRSAVE
  la.abs  t0, real_tlbrefill_error_entry
  jirl  zero, t0, 0

  /* Common Exception vector entry (Vector 0) */
  .section .vectors.eentry, "ax"
  .balign 128
exception_common_entry:
  BACKUP_T0T1
  la.abs  t1, real_exception_entry
  jirl  zero, t1, 0

  /* Interrupt Vector entry (Vector1~13) */
.macro BUILD_INT_VECTOR num
  .balign 128
vector_\num:
  BACKUP_T0T1
  la.abs  t1, common_int_handler
  jirl  zero, t1, 0
.endm

/* 1 ~ 13 entry */
BUILD_INT_VECTOR 1   /* EENTRY + 0x080: SWI0 */
BUILD_INT_VECTOR 2   /* EENTRY + 0x100: SWI1 */
BUILD_INT_VECTOR 3   /* EENTRY + 0x180: HWI0 */
BUILD_INT_VECTOR 4   /* EENTRY + 0x200: HWI1 */
BUILD_INT_VECTOR 5   /* EENTRY + 0x280: HWI2 */
BUILD_INT_VECTOR 6   /* EENTRY + 0x300: HWI3 */
BUILD_INT_VECTOR 7   /* EENTRY + 0x380: HWI4 */
BUILD_INT_VECTOR 8   /* EENTRY + 0x400: HWI5 */
BUILD_INT_VECTOR 9   /* EENTRY + 0x480: HWI6 */
BUILD_INT_VECTOR 10  /* EENTRY + 0x500: HWI7 */
BUILD_INT_VECTOR 11  /* EENTRY + 0x580: TI   */
BUILD_INT_VECTOR 12  /* EENTRY + 0x600: IPI  */
BUILD_INT_VECTOR 13  /* EENTRY + 0x680: PMC  */

  .text
SYM_FUNC_START(common_int_handler)
  SAVE_ALL
  move  a0, sp
  la.pcrel t0, la64_vint_handler
  jirl  ra, t0, 0

  move  sp, a0
  RESTORE_ALL_AND_RET
SYM_FUNC_END(common_int_handler)

SYM_FUNC_START(real_exception_entry)
  SAVE_ALL
  move  a0, sp
  la.pcrel t0, la64_exception_handler
  jirl  ra, t0, 0

  move  sp, a0
  RESTORE_ALL_AND_RET
SYM_FUNC_END(real_exception_entry)

SYM_FUNC_START(real_machine_error_entry)
  csrrd t1, LA_CSR_MERRCTL
  andi  t1, t1, 0x1
  beqz  t1, lbl_merr_return

  csrrd t1, LA_CSR_MERRSAVE
  SAVE_ALL

  move  a0, sp
  la.abs t1, la64_fatal_handler
  jirl  ra, t1, 0

lbl_merr_return:
  csrrd t8, LA_CSR_MERRSAVE
  ertn
SYM_FUNC_END(real_machine_error_entry)

SYM_FUNC_START(real_tlbrefill_error_entry)
  csrrd t8, LA_CSR_TLBRSAVE
  SAVE_ALL

  move  a0, sp
  //la.abs t8, la64_tlbrefill_handler
  la.abs t8, la64_exception_handler
  jirl  ra, t8, 0

  move  sp, a0
  RESTORE_ALL_AND_RET
SYM_FUNC_END(real_tlbrefill_error_entry)
#endif

#####################################################
# using 1009
#####################################################
  .extern do_vint
  .extern do_bp
  .extern do_fpe
  .extern do_fpu
  .extern do_lsx
  .extern do_lasx
  .extern do_lbt
  .extern do_ri
  .extern do_watch

  .balign 512
SYM_FUNC_START(handle_vint)
  BACKUP_T0T1
  SAVE_ALL
  move a0, sp
  ENTER_INT_STACK
  la.abs t0, do_vint
  jirl  ra, t0, 0

  move sp, a0
  RESTORE_ALL_AND_RET
SYM_FUNC_END(handle_vint)

SYM_FUNC_START(handle_sys)
  BACKUP_T0T1
  SAVE_ALL

  move  a0, sp    /* a0 = regs */
  //ENTER_INT_STACK
  la.abs  t0, do_syscall
  jirl  ra, t0, 0

  move  sp, a0
  RESTORE_ALL_AND_RET
SYM_FUNC_END(handle_sys)

SYM_FUNC_START(handle_tlb_refill)
  csrwr t0, LA_CSR_TLBRSAVE
  csrrd t0, LA_CSR_PGD
#if ARCH_PGT_MAX_LEVELS > 3
  lddir t0, t0, 3 /* Iterate PGD -> PUD */
#endif
#if ARCH_PGT_MAX_LEVELS > 2
  lddir t0, t0, 2 /* Iterate PUD -> PME */
#endif
#if ARCH_PGT_MAX_LEVELS > 1
  lddir t0, t0, 1 /* Iterate PMD -> PTE */
#endif
  ldpte t0, 0     /* load even pte */
  ldpte t0, 1     /* load odd pte */
  tlbfill         /* fill tlb */
  csrrd t0, LA_CSR_TLBRSAVE
  ertn
SYM_FUNC_END(handle_tlb_refill)

SYM_FUNC_START(except_vec_cex)
  b cache_parity_error
SYM_FUNC_END(except_vec_cex)

  .macro build_prep_badv
#ifdef LA64_DEBUG
  csrrd t0, LA_CSR_BADV
  st.d  t0, sp, TP_BADV
#endif
  .endm

  .macro build_prep_fcsr
  movfcsr2gr  a1, $fcsr0
  .endm

  .macro build_prep_none
  .endm

  .macro BUILD_HANDLER exception handler prep
  .balign 512
  SYM_FUNC_START(handle_\exception)
  BACKUP_T0T1
  SAVE_ALL
  build_prep_\prep
  move a0, sp
  ENTER_INT_STACK
  la.abs  t0, do_\handler
  jirl  ra, t0, 0
  move sp, a0
  RESTORE_ALL_AND_RET
  SYM_FUNC_END(handle_\exception)
  .endm

  BUILD_HANDLER ade ade badv
  BUILD_HANDLER ale ale badv
  BUILD_HANDLER bp bp none
  BUILD_HANDLER fpe fpe fcsr
  BUILD_HANDLER fpu fpu none
  BUILD_HANDLER lsx lsx none
  BUILD_HANDLER lasx lasx none
  BUILD_HANDLER lbt lbt none
  BUILD_HANDLER ri ri none
  BUILD_HANDLER watch watch none
  BUILD_HANDLER reserved reserved none

/****************************************************************************
 * Function: la64_jump_to_user
 *
 * Description:
 *  Routine to jump to user space, called when a user process is started and
 *  the kernel is ready to give control to the user task in user space.
 *
 * la64_jump_to_user(entry, a0, a1, a2, sp, regs)
 *     entry:  process entry point
 *     a0:     parameter 0 for process
 *     a1:     parameter 1 for process
 *     a2:     parameter 2 for process
 *     sp:     user stack pointer
 *     regs:   integer register save area to use
 *
 ****************************************************************************/

SYM_FUNC_START(la64_jump_to_user)
  /* a0 = entry, a1 = taskentry, a2 = argc, a3 = argv, a4 = sp, a5 = regs */
  move  t0, a5    /* t0 = task ctx save space */

  st.d  a0, t0, TP_ERA
  st.d  a1, t0, TP_A0 /* taskentry */
  st.d  a2, t0, TP_A1 /* argc */
  st.d  a3, t0, TP_A2 /* argv */
  st.d  a4, t0, TP_SP /* user sp */

#if 0
  li.d  t1, (CSR_PRMD_PPLV_USER | CSR_PRMD_PIE)
  csrwr t1, LA_CSR_PRMD

  li.d  t1, (CSR_CRMD_PLV_USER | CSR_CRMD_IE)
  csrwr t1, LA_CSR_CRMD
#else
  li.d  t1, (CSR_PRMD_PPLV_USER | CSR_PRMD_PIE | CSR_PRMD_PWE)
  st.d  t1, t0, TP_PRMD          /* 写进 regs，供 RESTORE_SOME 恢复 */
#endif

  /* sp point to ready regs */
  move  sp, t0
  RESTORE_ALL_AND_RET
SYM_FUNC_END(la64_jump_to_user)

/****************************************************************************
 * Data Section (Interrupt Stack Space)
 ****************************************************************************/

#define STACK_ALLOC_SIZE (INT_STACK_SIZE * CONFIG_SMP_NCPUS)
#if CONFIG_ARCH_INTERRUPTSTACK > 15
  .section .bss
  .balign 16
  .global g_intstackalloc
  .global g_intstacktop
  .type   g_intstackalloc, object
  .type   g_intstacktop, object
g_intstackalloc:
  .skip STACKFRAME_ALIGN_UP(STACK_ALLOC_SIZE)
g_intstacktop:
  .size g_intstacktop, 0
  .size g_intstackalloc, STACKFRAME_ALIGN_DOWN(STACK_ALLOC_SIZE)
#endif
