/****************************************************************************
 * arch/loonarch64/src/common/la64_switchcontext.c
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

#include <sched.h>
#include <syscall.h>
#include <assert.h>
#include <nuttx/debug.h>

#include <nuttx/arch.h>
#include <nuttx/sched.h>

#include "sched/sched.h"
#include "group/group.h"
#include "clock/clock.h"
#include "la64_internal.h"
#include "syslog.h"

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: up_switch_context
 *
 * Description:
 *   A task is currently in the ready-to-run list but has been prepped
 *   to execute. Restore its context, and start execution.
 *
 * Input Parameters:
 *   tcb: Refers to the head task of the ready-to-run list
 *     which will be executed.
 *   rtcb: Refers to the running task which will be blocked.
 *
 ****************************************************************************/

void up_switch_context(struct tcb_s *tcb, struct tcb_s *rtcb)
{
#if 0
  syslog(LOG_EMERG, "up_switch_context: from=%p to=%p tcb->start=0x%lx to_sp=0x%lx to_tp=0x%lx era=0x%lx prmd=0x%lx \n",
      rtcb, tcb, tcb->start,
      tcb->xcp.regs ? tcb->xcp.regs[REG_SP] : 0,
      tcb->xcp.regs ? tcb->xcp.regs[REG_TP] : 0,
      tcb->xcp.regs ? tcb->xcp.regs[REG_ERA] : 0,
      tcb->xcp.regs ? tcb->xcp.regs[REG_PRMD] : 0);
#endif
#ifdef CONFIG_ARCH_KERNEL_STACK
  /*
   * user thread,   KS2 = xcp.ktopsk (thread's kernel stack to KS2)
   * kernel thread, KS2 = 0
   */
  __dcsrwr(tcb->xcp.ktopstk ? (uint64_t)tcb->xcp.ktopstk : 0, LA_CSR_KS2);
#endif

  if (!up_interrupt_context())
  {
    la64_switchcontext();
  }
  UNUSED(rtcb);
#if 0
  syslog(LOG_EMERG, "up_switch_context done crmd=0x%lx, 0x%lx\n",
      tcb->xcp.regs ? tcb->xcp.regs[REG_CRMD] : -1, csr_read32(LA_CSR_CRMD));
  syslog(LOG_EMERG, "up_switch_context done prmd=0x%lx, 0x%lx\n",
      tcb->xcp.regs ? tcb->xcp.regs[REG_PRMD] : -1, csr_read32(LA_CSR_PRMD));
#endif
}
