/****************************************************************************
 * arch/loongarch/src/common/la64_tcbinfo.c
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

#include <arch/irq.h>
#include <nuttx/sched.h>
#include <sys/param.h>

/****************************************************************************
 * Private Data
 ****************************************************************************/

static const uint16_t g_reg_offs[] = {
    TCB_REG_OFF(REG_R0),
    TCB_REG_OFF(REG_R1),  TCB_REG_OFF(REG_R2),
    TCB_REG_OFF(REG_R3),  TCB_REG_OFF(REG_R4),
    TCB_REG_OFF(REG_R5),  TCB_REG_OFF(REG_R6),
    TCB_REG_OFF(REG_R7),  TCB_REG_OFF(REG_R8),
    TCB_REG_OFF(REG_R9),  TCB_REG_OFF(REG_R10),
    TCB_REG_OFF(REG_R11), TCB_REG_OFF(REG_R12),
    TCB_REG_OFF(REG_R13), TCB_REG_OFF(REG_R14),
    TCB_REG_OFF(REG_R15), TCB_REG_OFF(REG_R16),
    TCB_REG_OFF(REG_R17), TCB_REG_OFF(REG_R18),
    TCB_REG_OFF(REG_R19), TCB_REG_OFF(REG_R20),
    TCB_REG_OFF(REG_R21), TCB_REG_OFF(REG_R22),
    TCB_REG_OFF(REG_R23), TCB_REG_OFF(REG_R24),
    TCB_REG_OFF(REG_R25), TCB_REG_OFF(REG_R26),
    TCB_REG_OFF(REG_R27), TCB_REG_OFF(REG_R28),
    TCB_REG_OFF(REG_R29), TCB_REG_OFF(REG_R30),
    TCB_REG_OFF(REG_R31), TCB_REG_OFF(REG_ERA),

#if 0
#ifdef CONFIG_ARCH_FPU
  TCB_REG_OFF(REG_F0_NDX),
  TCB_REG_OFF(REG_F1_NDX),
  TCB_REG_OFF(REG_F2_NDX),
  TCB_REG_OFF(REG_F3_NDX),
  TCB_REG_OFF(REG_F4_NDX),
  TCB_REG_OFF(REG_F5_NDX),
  TCB_REG_OFF(REG_F6_NDX),
  TCB_REG_OFF(REG_F7_NDX),
  TCB_REG_OFF(REG_F8_NDX),
  TCB_REG_OFF(REG_F9_NDX),
  TCB_REG_OFF(REG_F10_NDX),
  TCB_REG_OFF(REG_F11_NDX),
  TCB_REG_OFF(REG_F12_NDX),
  TCB_REG_OFF(REG_F13_NDX),
  TCB_REG_OFF(REG_F14_NDX),
  TCB_REG_OFF(REG_F15_NDX),
  TCB_REG_OFF(REG_F16_NDX),
  TCB_REG_OFF(REG_F17_NDX),
  TCB_REG_OFF(REG_F18_NDX),
  TCB_REG_OFF(REG_F19_NDX),
  TCB_REG_OFF(REG_F20_NDX),
  TCB_REG_OFF(REG_F21_NDX),
  TCB_REG_OFF(REG_F22_NDX),
  TCB_REG_OFF(REG_F23_NDX),
  TCB_REG_OFF(REG_F24_NDX),
  TCB_REG_OFF(REG_F25_NDX),
  TCB_REG_OFF(REG_F26_NDX),
  TCB_REG_OFF(REG_F27_NDX),
  TCB_REG_OFF(REG_F28_NDX),
  TCB_REG_OFF(REG_F29_NDX),
  TCB_REG_OFF(REG_F30_NDX),
  TCB_REG_OFF(REG_F31_NDX),
  UINT16_MAX,                      /* fflags */
  UINT16_MAX,                      /* frm */
  TCB_REG_OFF(REG_FCSR_NDX),
#endif
#endif
};

/****************************************************************************
 * Public Data
 ****************************************************************************/

const struct tcbinfo_s g_tcbinfo used_data = {
    .pid_off = TCB_PID_OFF,
    .state_off = TCB_STATE_OFF,
    .pri_off = TCB_PRI_OFF,
    .name_off = TCB_NAME_OFF,
    .stack_off = TCB_STACK_OFF,
    .stack_size_off = TCB_STACK_SIZE_OFF,
    .regs_off = TCB_REGS_OFF,
    .regs_num = nitems(g_reg_offs),
    {
        .p = g_reg_offs,
    },
};

/****************************************************************************
 * Public Functions
 ****************************************************************************/
