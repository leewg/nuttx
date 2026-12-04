/****************************************************************************
 * arch/loongarch/src/ls2k0300/ls2k0300_mm_init.c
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
#include <nuttx/arch.h>

#include <stdint.h>
#include <assert.h>
#include <nuttx/debug.h>

#include <arch/board/board_memorymap.h>

#include "ls2k0300_memorymap.h"

#include "la64_internal.h"
#include "la64_mmu.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* 4KB page, 4 page leveels, 512 entries per table */
#define LA64_PTE_SHIFT  12
#define LA64_PTE_WIDTH  9
#define LA64_PMD_SHIFT  21
#define LA64_PUD_SHIFT  30
#define LA64_PGD_SHIFT  39

/****************************************************************************
 * Private Types
 ****************************************************************************/


/****************************************************************************
 * Private Data
 ****************************************************************************/

/* Empty lower and upper roots. User address space replace PGDL when
 * addrenv_switch() selects a task. The kernel's current RAM/DMMI access
 * is expected to use LoongArch DMW mappings. */

static uint64_t g_la64_invalid_pgdl[512] aligned_data(4096) locate_data(".bss");
static uint64_t g_la64_invalid_pgdh[512] aligned_data(4096) locate_data(".bss");

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void la64_setup_ptwalker(void)
{
  unsigned long pwctl0, pwctl1;
  unsigned long pgd_i = 0, pgd_w = 0;
  unsigned long pud_i = 0, pud_w = 0;
  unsigned long pmd_i = 0, pmd_w = 0;
  unsigned long pte_i = 0, pte_w = 0;

  pgd_i = PGDIR_SHIFT;
  pgd_w = PaGE_SHIFT - 3;
#if CONFIG_PGTABLE_LEVELS > 3
  pud_i = PUD_SHIFT;
  pud_w = PAGE_SHIFT - 3;
#endif
#if CONFIG_PGTABLE_LEVELS > 2
  pmd_i = PMD_SHIFT;
  pmd_w = PAGE_SHIFT - 3;
#endif
  pte_i = PAGE_SHIFT;
  pte_w = PAGE_SHIFT - 3;

  pwctl0 = pte_i | pte_w << 5 | pmd_i << 10 | pmd_w << 15 | pud_i << 20 | pud_w << 25;
  pwctl1 = pgd_i | pgd_w << 6;

  csr_write64(pwctl0, LA_CSR_PWCTL0);
  csr_write64(pwctl1, LA_CSR_PWCTL1);

  csr_write64((uint64_t)g_la64_invalid_pgdh, LA_CSR_PGDH);
  csr_write64((uint64_t)g_la64_invalid_pgdl, LA_CSR_PGDL);
}

/****************************************************************************
 * Name: dump_pgtable  dump one pagetable
 ****************************************************************************/

static void dump_pgtable(const size_t * pgt, uint32_t len, const char * name)
{
  minfo("%s at %lx\n", name, (size_t)pgt);
  for (uint32_t i = 0; i < len ; i++)
    {
      uintptr_t pte = (uintptr_t)pgt[i];
      if (pte & PTE_VALID)
        {
          minfo("#%03d paddr:%09lx flags:%03x %s\n", i,
                mmu_pte_to_paddr(pte), MMUFD(pte),
                (pte & PTE_LEAF_MASK)? "" : ">>>");
        }
    }
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: ls2k0300_mm_init
 *
 * Description:
 *  Setup kernel mappings when using CONFIG_BUILD_KERNEL. Sets up kernel MMU
 *  mappings. Function also sets the first address environment (satp value).
 *
 ****************************************************************************/

void ls2k0300_mm_init(void)
{
  minfo("mmu_enable: pgdh=%lx, pgdl=%lx\n", g_la64_invalid_pgdh, g_la64_invalid_pgdl);

  write_csr_pagesize(PS_DEFAULT_SIZE);
  write_csr_stlbpgsize(PS_DEFAULT_SIZE);
  write_csr_tlbrefill_pagesize(PS_DEFAULT_SIZE);

  la64_setup_ptwalker();
}
