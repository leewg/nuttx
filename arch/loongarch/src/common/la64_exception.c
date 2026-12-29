/****************************************************************************
 * arch/loongarch64/src/common/la64_exception.c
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
#include <nuttx/debug.h>
#include <stdint.h>
#include <string.h>
#include <syscall.h>

#include <arch/barriers.h>
#include <arch/csr.h>
#include <arch/irq.h>
#include <arch/ls2k0300/chip.h>
#include <nuttx/arch.h>
#include <nuttx/sched.h>

#include "la64_internal.h"
#include "la64_percpu.h"
#include "sched/sched.h"
#include "signal/signal.h"

/****************************************************************************
 * Public Functions
 ****************************************************************************/

extern void handle_ade(void);
extern void handle_ale(void);
extern void handle_sys(void);
extern void handle_bp(void);
extern void handle_ri(void);
extern void handle_fpu(void);
extern void handle_fpe(void);
extern void handle_reserved(void);
extern void handle_watch(void);
extern void handle_vint(void);
extern void handle_tlb_refill(void);
extern char except_vec_cex;
extern uintptr_t dispatch_syscall(uint64_t arg0, uint64_t arg1, uint64_t arg2,
                                  uint64_t arg3, uint64_t arg4, uint64_t arg5,
                                  uint64_t nbr, uint64_t *cxt);

void *g_exception_table[EXCCODE_INT_START] = {
    [0 ... EXCCODE_INT_START - 1] = handle_reserved,

    [EXCCODE_ADE] = handle_ade,
    [EXCCODE_ALE] = handle_ale,
    [EXCCODE_SYS] = handle_sys,
    [EXCCODE_BP] = handle_bp,
    [EXCCODE_INE] = handle_ri,
    [EXCCODE_FPDIS] = handle_fpu,
    [EXCCODE_FPE] = handle_fpe,
    [EXCCODE_WATCH] = handle_watch,
};

#define ECFG_VS_128B (7 << CSR_ECFG_VS_SHIFT)
#define VECSIZE 0x200
#define SZ_4K 0x1000
#define SZ_16K 0x4000
#define SZ_64K 0x10000

unsigned long eentry;
unsigned long tlbrentry;
long exception_handlers[VECSIZE * 128 / sizeof(long)] locate_data(".data")
    aligned_data(SZ_64K);

static void configure_exception_vector(void) {
  eentry = (unsigned long)exception_handlers;
  tlbrentry = (unsigned long)exception_handlers + 80 * VECSIZE;

  csr_write64(eentry, LA_CSR_EENTRY);
  csr_write64(eentry + (81 * VECSIZE), LA_CSR_MERRENTRY);
  csr_write64(tlbrentry, LA_CSR_TLBRENTRY);
}

void set_handler(unsigned long offset, void *addr, unsigned long size) {
  memcpy((void *)(eentry + offset), addr, size);
  UP_DSB();
  UP_ISB();
}

void set_merr_handler(unsigned long offset, void *addr, unsigned long size) {
  unsigned long uncac_eentry = TO_UNCAC(eentry);
  memcpy((void *)(uncac_eentry + offset), addr, size);

  UP_DSB();
  UP_ISB();
}

int dispatch_ext_irq_default(int irq, void *cnxt, void *arg) {
  _err("ext irq! no one pay attention to\n");
  return 0;
}

int dispatch_hwi_irq_default(int irq, void *cnxt, void *arg) {
  _err("hwi4~7 irq! no one pay attention to\n");
  return 0;
}

int dispatch_swi_irq_default(int irq, void *cnxt, void *arg) { return 0; }

void la64_exception_attach(void) {
  uint32_t i;

  // irq_attach(LA_IRQ_SWI0, dispatch_syscall, NULL);
  // irq_attach(LA_IRQ_SWI1, la64_swint, NULL);

  irq_attach(LA_IRQ_SWI0, dispatch_swi_irq_default, NULL);
  irq_attach(LA_IRQ_HWI4, dispatch_hwi_irq_default, NULL);
  irq_attach(LA_IRQ_HWI5, dispatch_hwi_irq_default, NULL);
  irq_attach(LA_IRQ_HWI6, dispatch_hwi_irq_default, NULL);
  irq_attach(LA_IRQ_HWI7, dispatch_hwi_irq_default, NULL);

  for (i = LA_EXT_IRQ_BASE; i < LA_EXT_IRQ_BASE + 128; i++)
    irq_attach(i, dispatch_ext_irq_default, NULL);
}

/****************************************************************************
 * Name: trap_init
 *
 * Description:
 *
 ****************************************************************************/

void trap_init(void) {
  uint32_t ecfg, i;

#ifdef CONFIG_BUILD_PROTECTED
  /* 0x0_00000000 ~ 0x0_08000000 128MB for kernel space
   * 0x0_08000000 ~ 0x0_10000000 128MB for user space
   */
  la64_setup_protected_mapping(0x08000000);
#endif

  ecfg = csr_read32(LA_CSR_ECFG);
  ecfg &= ~CSR_ECFG_VS;
  ecfg |= ECFG_VS_128B;
  csr_write32(ecfg, LA_CSR_ECFG);

  configure_exception_vector();

  for (i = 0; i < 64; i++)
    set_handler(i * VECSIZE, handle_reserved, VECSIZE);

  set_handler(80 * VECSIZE, handle_tlb_refill, VECSIZE);

  for (i = EXCCODE_TLBL; i <= EXCCODE_TLBPE; i++) {
    set_handler(i * VECSIZE, g_exception_table[i], VECSIZE);
  }

  for (i = EXCCODE_ADE; i < EXCCODE_BTDIS; i++)
    set_handler(i * VECSIZE, g_exception_table[i], VECSIZE);

  for (i = EXCCODE_INT_START; i < EXCCODE_INT_END; i++)
    set_handler(i * VECSIZE, handle_vint, VECSIZE);

  set_merr_handler(81 * VECSIZE, &except_vec_cex, VECSIZE);
}

/****************************************************************************
 * Name: la64_dump_ctx
 *
 * Description:
 *
 ****************************************************************************/

static void la64_dump_ctx(uint64_t *regs) {
  int i;

  _alert("========== NuttX Core Register Dump ==========\n");
  for (i = 0; i < 32; i += 4)
    _alert("R%d-R%d: 0x%016lx 0x%016lx 0x%016lx 0x%016lx\n", i, i + 3, regs[i],
           regs[i + 1], regs[i + 2], regs[i + 3]);

  _alert("ERA  : 0x%016lx, live=0x%016x\n", regs[REG_ERA],
         csr_read32(LA_CSR_ERA));
  _alert("PRMD : 0x%016lx, live=0x%016x\n", regs[REG_PRMD],
         csr_read32(LA_CSR_PRMD));
#ifdef CONFIG_ARCH_FPU
  _alert("EUEN : 0x%016lx, live=0x%016x\n", regs[REG_EUEN],
         csr_read32(LA_CSR_EUEN));
#endif
#ifdef LA64_DEBUG
  _alert("CRMD : 0x%016lx, live=0x%016x\n", regs[REG_CRMD],
         csr_read32(LA_CSR_CRMD));
  _alert("ESTAT: 0x%016lx, live=0x%016x\n", regs[REG_ESTAT],
         csr_read32(LA_CSR_ESTAT));
  _alert("BADV : 0x%016lx, live=0x%016lx\n", regs[REG_BADV],
         csr_read64(LA_CSR_BADV));
#else
  _alert("CRMD : live=0x%016x\n", csr_read32(LA_CSR_CRMD));
  _alert("ESTAT: live=0x%016x\n", csr_read32(LA_CSR_ESTAT));
  _alert("BADV : live=0x%016lx\n", csr_read64(LA_CSR_BADV));
#endif
}

void do_ade(uint64_t *regs, bool user) {
  la64_lowputc('A');
  la64_dump_ctx(regs);

  if ((regs[REG_PRMD] & CSR_PRMD_PPLV) == CSR_PRMD_PPLV_USER) {
    /* TODO termination user task */
    return;
  }

  PANIC();
}

void do_ale(uint64_t *regs, bool user) {
  la64_lowputc('a');
  la64_dump_ctx(regs);

  if ((regs[REG_PRMD] & CSR_PRMD_PPLV) == CSR_PRMD_PPLV_USER) {
    /* TODO termination user task */
    return;
  }

  PANIC();
}

void do_bp(uint64_t *regs, bool user) {
  _err("BP: Breakpoint at ERA=0x%016" PRIxPTR "\n", regs[REG_ERA]);
  regs[REG_ERA] += 4;
}

void do_ri(uint64_t *regs, bool user) {
  _err("INE: Illegal instruction at ERA=0x%016lx\n", regs[REG_ERA]);

  if (!user) {
    PANIC();
  } else {
    /* TODO termination user task */
    PANIC();
  }
}

void do_reserved(uint64_t *regs) {
  la64_lowputc('r');
  _err("Reserved exception: ERA=0x%016lx\n", regs[REG_ERA]);
  la64_dump_ctx(regs);

  /* Print a small backtrace to help find the kernel call chain that led here */
  {
    void *bt[16];
    int n = la64_backtrace_reg(regs, bt);
    if (n > 0) {
      backtrace_symbols_fd(bt, n, STDERR_FILENO);
    }
  }

  PANIC();
}

void cache_parity_error(void) {
  uint64_t merrera, merrctl;

  __asm__ __volatile__("csrrd %0, 0x30" : "=r"(merrera));
  __asm__ __volatile__("csrrd %0, 0x31" : "=r"(merrctl));

  _err("Cache error: MERRERA=0x%016lx MERRCTL=0x%016lx\n", merrera, merrctl);
  PANIC();
}

void do_fpe(uint64_t *regs) {
  _err("FPE exception: ERA=0x%016lx\n", regs[REG_ERA]);
  la64_dump_ctx(regs);
  PANIC();
}

void do_fpu(uint64_t *regs) {
  _err("FPU exception: ERA=0x%016lx\n", regs[REG_ERA]);
  la64_dump_ctx(regs);
  PANIC();
}
void do_lsx(uint64_t *regs) {
  _err("LSX exception: ERA=0x%016lx\n", regs[REG_ERA]);
  la64_dump_ctx(regs);
  PANIC();
}
void do_lasx(uint64_t *regs) {
  _err("LASX exception: ERA=0x%016lx\n", regs[REG_ERA]);
  la64_dump_ctx(regs);
  PANIC();
}
void do_lbt(uint64_t *regs) {
  _err("LBT exception: ERA=0x%016lx\n", regs[REG_ERA]);
  la64_dump_ctx(regs);
  PANIC();
}
void do_watch(uint64_t *regs) {
  _err("WATCH exception: ERA=0x%016lx\n", regs[REG_ERA]);
  la64_dump_ctx(regs);
  PANIC();
}

uint64_t *hwi_dispatch(uint32_t ip, uint64_t *regs) {
  uint32_t map_off, route_ip;
  uint32_t en, sr, idx, irq;

  route_ip = ip >> 2;

  for (map_off = 0; map_off < 4; map_off++) {
    if (getreg8(INTC_BASE + LS2K0300_EXTIOI_MAP + map_off) != route_ip)
      continue;

    en = getreg32(INTC_BASE + LS2K0300_EXTIOI_IEN0 + map_off * 4);
    sr = getreg32(INTC_BASE + LS2K0300_EXTIOI_CORE_ISR0 + map_off * 4);

    // syslog(LOG_EMERG, "hwi: map_off=%d,route_ip=%d, en=0x%08x, sr=0x%08x\n",
    // map_off, route_ip, en, sr);

    sr &= en;
    idx = 0;

    while (sr != 0) {
      idx = __builtin_ctz(sr);
      putreg32(1U << idx, INTC_BASE + LS2K0300_EXTIOI_ISR0 + map_off * 4);
      irq = LA_EXT_IRQ_BASE + map_off * 32 + idx;

      regs = la64_doirq(irq, regs);

      sr &= ~(1U << idx);
    }
  }
  return regs;
}

/****************************************************************************
 * Name: do_vint
 *
 * Description: IS[1~13]
 *
 ****************************************************************************/
uint64_t *do_vint(uint64_t *regs) {
  struct la64_percpu_s *percpu = la64_my_percpu();
  percpu->cur_regs = (uintptr_t)regs;

  uint32_t estat = csr_read32(LA_CSR_ESTAT) & 0x3fff;

  // syslog(LOG_EMERG, "VINT! ESTAT = 0x%x, regs = 0x%p\n", estat, regs);
  if ((estat & CSR_ESTAT_IS) == 0) {
    percpu->cur_regs = 0;

    return regs;
  }

  if (estat & ECFGF_TIMER) {                  // TI entry
    uint32_t birq = LA_LOC_IRQ_BASE + INT_TI; /* TI */
    regs = la64_doirq(birq, regs);
    // syslog(LOG_EMERG, "timer int, regs = 0x%016lx\n", regs);
  }

  if (estat & ECFGF_IPI) {
    uint32_t birq = LA_LOC_IRQ_BASE + INT_IPI; /* TI */
    // regs = la64_doirq(birq, regs);
  }

  if (estat & 0x3fc) { // hwi(HWI0 ~ HWI7) entry
    if (estat & ECFGF_IP0) {
      regs = hwi_dispatch(ECFGF_IP0, regs);
    }
    if (estat & ECFGF_IP1) {
      regs = hwi_dispatch(ECFGF_IP1, regs);
    }
    if (estat & ECFGF_IP2) {
      regs = hwi_dispatch(ECFGF_IP2, regs);
    }
    if (estat & ECFGF_IP3) {
      regs = hwi_dispatch(ECFGF_IP3, regs);
    }
    if (estat & (ECFGF_IP4 | ECFGF_IP5 | ECFGF_IP6 |
                 ECFGF_IP7)) { // HWI7~HWI7 unused in ext mode
      int hwi = __builtin_ctz(estat & 0x3c0);
      uint32_t birq = LA_LOC_IRQ_BASE + hwi;

      regs = la64_doirq(birq, regs);
    }
  }

  if (estat & ECFGF_SIP0) { // swi entry
    int swi = __builtin_ctz(estat & 0x3);
    uint32_t birq;

    csr_xchg32(0x0, 0x1 << swi, LA_CSR_ESTAT);
    birq = LA_LOC_IRQ_BASE + swi;

    _err("SWI%d RA=0x%lx, SP=0x%lx\n", swi, regs[REG_RA], regs[REG_SP]);

    regs = la64_doirq(birq, regs);
  }

  percpu->cur_regs = 0;
  // syslog(LOG_EMERG, "VINT_END! ESTAT = 0x%x, regs = 0x%x\n",
  // csr_read32(LA_CSR_ESTAT), regs);
  return regs;
}

#ifdef CONFIG_ARCH_FPU
/****************************************************************************
 * Name: la64_fpu_lazy_load
 *
 * Description:
 *
 ****************************************************************************/
void la64_fpu_disable_dispatch(uint64_t *regs) {
  sderr("========== NuttX Core Register Dump ==========\n");
#if 0
    int cpu = up_cpu_index();
    struct tcb_s *curr_tcb  = (struct tcb_s *)g_percpu_ctx[cpu].current_tcb;
    struct tcb_s *owner_tcb = (struct tcb_s *)g_percpu_ctx[cpu].current_fpu_owner;
    uint32_t euen;

    /* The task that triggers the FPU exception must be the current tcb */
    DEBUGASSERT(curr_tcb != NULL);

    euen = read_csr_euen();
    if (!(euen & 1))
        write_csr_euen(euen | 1);

    if (owner_tcb != curr_tcb)
    {
        /* Physical FPU is being consumed by other tasks (the previous task) */
        if (owner_tcb != NULL)
        {
            /* FPU of previous task is tripped and writen to its tcb backup area */
            la64_fpu_save_to_tcb(&owner_tcb->xcp.fpu);

            /* To re-trigger the lazy flow next run, clear the FPU flag of previous task */
            if (owner_tcb->xcp.regs != NULL)
            {
                owner_tcb->xcp.regs[REG_EUEN] &= ~1;
            }
        }

        la64_fpu_restore_from_tcb(&curr_tcb->xcp.fpu);

        g_percpu_ctx[cpu].current_fpu_owner = (uint64_t)curr_tcb;
    }

    /* The EUEN value of stack is forcibly set to 1. When the assembly layer subsequently executes
     * restore_all and ertn, the hardware allows the FPU to run.
     */
    regs[REG_EUEN] |= 1;
#endif
}
#endif

#if 1
/****************************************************************************
 * Name: la64_fatal_handler
 *
 * Description:
 *
 ****************************************************************************/

void la64_fatal_handler(uint64_t *regs) {
  FAR struct la64_percpu_s *percpu = la64_my_percpu();
  uint64_t era = regs[REG_ERA];
  uint64_t estat = csr_read32(LA_CSR_ESTAT);
  uint64_t badv  = csr_read64(LA_CSR_BADV);
  uint64_t ecode = (estat & CSR_ESTAT_EXC) >> CSR_ESTAT_EXC_SHIFT;

  percpu->cur_regs = (uintptr_t)regs;

  syslog(LOG_EMERG, "\n==================================================\n");
  syslog(LOG_EMERG, "FATAL HARDWARE EXCEPTION: Machine Check / Bus Error\n");
  syslog(LOG_EMERG, "==================================================\n");
#if CONFIG_SMP_NCPUS > 1
  syslog(LOG_EMERG, "  CPU:    %" PRIu32 "\n", percpu->cpu);
#endif
  syslog(LOG_EMERG, "  ESTAT:  0x%016" PRIx64 " [Ecode: 0x%016" PRIx64 "]\n",
         estat, ecode);
  syslog(LOG_EMERG, "  ERA:    0x%016" PRIx64 " (Fault PC)\n", era);
  syslog(LOG_EMERG, "  BADV:   0x%016" PRIx64 " (Fault Address)\n", badv);
  syslog(LOG_EMERG, "--------------------------------------------------\n");

  up_dump_register(regs);

  PANIC_WITH_REGS("Fatal Machine Check / Bus Error!", regs);

  for (;;)
    ;
}
#endif

#ifdef CONFIG_BUILD_PROTECTED
void la64_setup_protected_mapping(uintptr_t phys_base) {
  uint64_t tlbidx, tlbhi, tlblo0, tlblo1;

  /* set idx and page size (PS, 2^26=64MB) */
  tlbidx = (26 << CSR_TLBIDX_PS_SHIFT) & CSR_TLBIDX_SIZEM;
  tlbidx |= 0;
  csr_write32(tlbidx, LA_CSR_TLBIDX);

  /* user vaddr start 0x0_08000000 */
  tlbhi = 0x08000000;
  csr_write64(tlbhi, LA_CSR_TLBEHI);

  /* even page, low 64MB phy space
   * G=0, MAT=1 (Cached), PLV=3, D=1, V=1
   */
  tlblo0 = ((phys_base >> CSR_TLBLO0_PFN_SHIFT) << CSR_TLBLO0_PFN_SHIFT);
  tlblo0 |= (1 << CSR_TLBLO0_CCA_SHIFT);
  tlblo0 |= CSR_TLBLO0_PLV;
  tlblo0 |= CSR_TLBLO0_WE;
  tlblo0 |= CSR_TLBLO0_V;
  csr_write64(tlblo0, LA_CSR_TLBELO0);

  /* odd page, high 64MB phy space
   * G=0, MAT=1 (Cached), PLV=3, D=1, V=1
   */
  tlblo1 = (((phys_base + 64 * 1024 * 1024) >> CSR_TLBLO1_PFN_SHIFT)
            << CSR_TLBLO1_PFN_SHIFT);
  tlblo1 |= (1 << CSR_TLBLO1_CCA_SHIFT);
  tlblo1 |= CSR_TLBLO0_PLV;
  tlblo1 |= CSR_TLBLO0_WE;
  tlblo1 |= CSR_TLBLO0_V;
  csr_write64(tlblo1, LA_CSR_TLBELO1);

  __asm__ __volatile__("tlbwr  \n\t"
                       //"tlbclr \n\t"
                       :
                       :
                       : "memory");

  syslog(LOG_EMERG,
         "TLBREHI:  0x%016" PRIx64 ", TLBLO0: 0x%016" PRIx64
         ", TLBLO0: 0x%016" PRIx64 "\n",
         csr_read64(LA_CSR_TLBEHI), csr_read64(LA_CSR_TLBELO0),
         csr_read64(LA_CSR_TLBELO1));
}
#endif
