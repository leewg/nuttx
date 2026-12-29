/****************************************************************************
 * arch/loongarch/src/common/la64_swint.c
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

#include <inttypes.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <nuttx/debug.h>
#include <errno.h>

#include <arch/irq.h>
#include <nuttx/addrenv.h>
#include <nuttx/sched.h>
#include <nuttx/userspace.h>

#ifdef CONFIG_LIB_SYSCALL
#  include <syscall.h>
#endif

#include "sched/sched.h"
#include "signal/signal.h"
#include "la64_internal.h"
//#include "addrenv.h"

/****************************************************************************
 * Private Types
 ****************************************************************************/
typedef uintptr_t (*syscall_t)(unsigned int, ...);

/****************************************************************************
 * Private Functions
 ****************************************************************************/

#ifdef CONFIG_LIB_SYSCALL

/****************************************************************************
 * Name: syscall_dispatch
 *
 * Description:
 *   Call the stub function corresponding to the system call.
 *   NOTE the non-standard parameter passing:
 *     A0 = param0
 *     A1 = param1
 *     A2 = param2
 *     A3 = param3
 *     A4 = param4
 *     A5 = param5
 *     A6 = context (aka SP)
 *     A7 = SYS_ call number
 *
 ****************************************************************************/

uint64_t dispatch_syscall(uint64_t arg0, uint64_t arg1, uint64_t arg2, uint64_t arg3,
    uint64_t arg4, uint64_t arg5, uint64_t nbr, uint64_t *context)
{
    struct tcb_s *rtcb = this_task();
    syscall_t syscall_fn;
    uint64_t ret;

#if 0
  uint64_t *regs = (uintptr_t *)context;
  syslog(LOG_INFO, "TCB(%p) ERA=0x%16lx, SP=0x%16lx\n",
      rtcb,
      rtcb->xcp.regs ? rtcb->xcp.regs[REG_ERA] : 0,
      rtcb->xcp.regs ? rtcb->xcp.regs[REG_SP] : 0);
  syslog(LOG_EMERG, "regs(%p) ERA = 0x%016lx, SP = 0x%016lx,\n",
      regs, regs[REG_ERA], regs[REG_SP]);

  syslog(LOG_EMERG, "a0 = 0x%016lx, a1 = 0x%016lx, a2 = 0x%016lx\n", arg0, arg1, arg2);
  syslog(LOG_EMERG, "a3 = 0x%016lx, a4 = 0x%016lx, a5 = 0x%016lx\n", arg3, arg4, arg5);
  syslog(LOG_EMERG, "a6 = 0x%016lx, a7 = 0x%016lx,\n", nbr, (uintptr_t)context);

  syslog(LOG_EMERG, "dispatch_syscall: nbr=%ld, maxsyscall=%ld\n", nbr, SYS_maxsyscall);
#endif


    /* Valid system call ? */
    if (nbr > SYS_maxsyscall)
    {
        /* Nope, get out */
        return -ENOSYS;
    }

    /* Set the user register context to TCB */
    rtcb->xcp.sregs = context;
    /* Indicate that we are in a syscall handler */
    rtcb->flags |= TCB_FLAG_SYSCALL;
    /* Offset a0 to account for the reserved syscall */
    /* Find the system call from the lookup table */
    syscall_fn = (syscall_t)g_stublookup[nbr - CONFIG_SYS_RESERVED];
    if (syscall_fn == NULL) { return -ENOSYS; }

    /* Run the system call, save return value locally */
    ret = syscall_fn((unsigned int )(nbr - CONFIG_SYS_RESERVED),
        arg0, arg1, arg2, arg3, arg4, arg5);

    /* System call is now done */
    rtcb->flags &= ~TCB_FLAG_SYSCALL;

    /* Update percpu_s regs */
    //la64_set_current_regs(cpu, NULL);

    /* Unmask any pending signals now */
    nxsig_unmask_pendingsignal();

    return ret;
}
#endif /* CONFIG_LIB_SYSCALL */

/****************************************************************************
 * Name: la64_syscall
 *
 * Description:
 *   task switch syscall
 *
 ****************************************************************************/

uint64_t *la64_syscall(uint64_t *regs)
{
  int cpu = this_cpu();
  struct tcb_s **running_task = &g_running_tasks[cpu];
  struct tcb_s *tcb = this_task();
  uint64_t nbr;

  DEBUGASSERT(regs != NULL);

  up_set_interrupt_context(true);

  nbr = regs[REG_A7];
#ifdef CONFIG_DEBUG_SYSCALL_INFO
  syslog(LOG_EMERG, "la64_syscall Entry: nbr=%ld regs=%p ERA=0x%lx\n", (long)nbr, regs, (unsigned long)regs[REG_ERA]);
  syslog(LOG_EMERG, "la64_syscall: nbr=%ld this_task=%p xcp.regs=%p regs=%p\n", (long)regs[REG_A7], tcb, tcb ? tcb->xcp.regs : NULL, regs);
#endif

  if (nbr != SYS_restore_context)
  {
    regs[REG_ERA] += 4;
    (*running_task)->xcp.regs = regs;
  }

  switch (nbr)
    {
      case SYS_restore_context:
        /* Restore the cpu lock */
        restore_critical_section(tcb, cpu);
#ifdef CONFIG_ARCH_ADDRENV
        addrenv_switch(tcb);
        tcb = this_task();
        *running_task = tcb;
#endif
        break;

      case SYS_switch_context:

#ifdef CONFIG_ARCH_ADDRENV
        addrenv_switch(tcb);
        tcb = this_task();
#endif
        /* Updata scheduler parameters */
        nxsched_switch_context(*running_task, tcb);
        *running_task = tcb;
        restore_critical_section(tcb, cpu);
        break;

#if !defined(CONFIG_BUILD_FLAT) && defined(CONFIG_ENABLE_ALL_SIGNALS)
      case SYS_signal_handler:
        {
          struct tcb_s *rtcb = this_task();

          /* Remember the caller's return address */
          DEBUGASSERT(rtcb->xcp.sigreturn == 0);
          rtcb->xcp.sigreturn = regs[REG_ERA];

          /* Set up to return to the user-space trampoline function in unprivileged mode. */
#if defined(CONFIG_BUILD_PROTECTED)
          regs[REG_ERA] = (uint64_t)USERSPACE->signal_handler;
#else
          regs[REG_ERA] = (uint64_t)ARCH_DATA_RESERVE ->ar_sigtramp;
#endif
          regs[REG_PRMD] |= (CSR_PRMD_PPLV_USER | CSR_PRMD_PIE); /* User mode */

          /* Change the parameter ordering to match the expectation of struct
           * userspace_s signal_handler.
           */
          regs[REG_A0] = regs[REG_A1];  /* sighand */
          regs[REG_A1] = regs[REG_A2];  /* signal */
          regs[REG_A2] = regs[REG_A3];  /* info */
          regs[REG_A3] = regs[REG_A4];  /* ucontext */

#ifdef CONFIG_ARCH_KERNEL_STACK
          /* If we are signalling a user process, then we must be operating
           * on the kernel stack now. We need to switch back to the user stack
           * before dispatching the signal handler to the user code.
           * The existence of an allocated kernel stack is sufficient information
           * to make this decision.
           */
          if (rtcb->xcp.kstack != NULL)
          {
            uintptr_t usp;
            uintptr_t *usr_regs;

            /* Store the current kernel stack pointer so it is not lost */
            rtcb->xcp.kstkptr = (uintptr_t *)regs[REG_SP];

            /* Copy 'info' into user stack */
            usr_regs = (uintptr_t *)((uintptr_t)rtcb->xcp.ktopstk - XCPTCONTEXT_SIZE);
            usp = usr_regs[REG_SP];

            /* Create a fram for info and copy the kernel info */
            usp = usp - sizeof(siginfo_t);
            memcpy((void *)usp, (void *)regs[REG_A2], sizeof(siginfo_t));

            /* Now set the updated SP and user copy of 'info' to A2 */
            regs[REG_SP] = usp;
            regs[REG_A2] = usp;
          }
#endif
        }
        break;
#endif

#if !defined(CONFIG_BUILD_FLAT) && defined(CONFIG_ENABLE_ALL_SIGNALS)
      case SYS_signal_handler_return:
        {
          struct tcb_s *rtcb = this_task();

          /* Set up to return to the kernel mode signal dispatching logic */

          DEBUGASSERT(rtcb->xcp.sigreturn != 0);
          regs[REG_ERA] = rtcb->xcp.sigreturn;
          regs[REG_PRMD] |= (CSR_PRMD_PPLV_KERNEL | CSR_PRMD_PIE); /* Privileged mode */

          rtcb->xcp.sigreturn = 0;
#ifdef CONFIG_ARCH_KERNEL_STACK
          /* We must retore the original kernel stack pointer before
           * returning to the kernel mode signal trampoline.
           */
          if (rtcb->xcp.kstack != NULL)
          {
            DEBUGASSERT(rtcb->xcp.kstkptr != NULL);

            regs[REG_SP] = (uintptr_t)rtcb->xcp.kstkptr;
            rtcb->xcp.kstkptr = rtcb->xcp.ktopstk;
          }
#endif
        }
        break;
#endif

      default:
        DEBUGPANIC();
        break;
    }

  regs = tcb->xcp.regs;

#ifdef CONFIG_DEBUG_SYSCALL_INFO
  syslog(LOG_EMERG, "switch-return: running_task=%p tcb=%p regs=%p era=0x%lx sp=0x%lx tp=0x%lx ra=0x%lx a0=0x%lx a7=0x%lx\n",
      *running_task, tcb, regs, regs[REG_ERA], regs[REG_SP], regs[REG_TP], regs[REG_RA], regs[REG_A0], regs[REG_A7]);
#endif

  (*running_task)->xcp.regs = NULL;

  //syslog(LOG_EMERG, "Restoring task entry ERA = 0x%" PRIx64 ", SP = 0x%" PRIx64 "\n", regs[REG_ERA], regs[REG_R3]);

  /* Report what happened.  That might difficult in the case of a context switch */
#ifdef CONFIG_DEBUG_SYSCALL_INFO
  if (regs[REG_A7] <= SYS_switch_context)
    {
      //sinfo("SWInt Return: Context switch!, regs = %p\n", regs);
    }
  else
    {
      //sinfo("SWInt Return: %" PRIxPTR "\n", regs[REG_A7]);
    }
#endif
  up_set_interrupt_context(false);

  return regs;
}

uint64_t *do_syscall(uint64_t *regs)
{
  uint32_t nbr = (uint32_t)regs[REG_A7];
  uint64_t prmd = regs[REG_PRMD];

  if (nbr >= CONFIG_SYS_RESERVED)
  {
    if ((prmd & CSR_PRMD_PPLV) != CSR_PRMD_PPLV_USER)
    {
      _err("Security Alert: Kernel mode task issued standard syscall %d!\n", nbr);
      PANIC();
    }
  }

  if (nbr > SYS_maxsyscall)
  {
    regs[REG_A0] = -ENOSYS;
    regs[REG_ERA] += 4;
    return regs;
  }

  if (nbr < CONFIG_SYS_RESERVED)
  {
    return la64_syscall(regs);
  }

  regs[REG_ERA] += 4;
  regs[REG_A0] = dispatch_syscall( regs[REG_A0], regs[REG_A1],
                                   regs[REG_A2], regs[REG_A3],
                                   regs[REG_A4], regs[REG_A5],
                                   nbr, regs);

  return regs;
}
