/****************************************************************************
 * arch/loongarch/src/common/la64_mmu.c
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

#include <assert.h>
#include <debug.h>

#include <nuttx/config.h>
#include <nuttx/arch.h>
#include <nuttx/irq.h>

#include "la64_internal.h"
#include "la64_mmu.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/****************************************************************************
 * Private Data
 ****************************************************************************/

static const size_t g_pgt_sizes[MMU_PGT_LEVELS] =
{
  MMU_L1_PAGE_SIZE,
  MMU_L2_PAGE_SIZE,
  MMU_L3_PAGE_SIZE,
  MMU_L4_PAGE_SIZE
};

static const uint8_t g_pgt_shift[MMU_PGT_LEVELS + 1] =
{
  0,  /* unused (1-based indexing) */
  39, /* MMU_L1_PGD */
  30, /* MMU_L2_PUD */
  21  /* MMU_L3_PMD */
  12  /* MMU_L4_PMD */
};

/****************************************************************************
 * Private Functions
 ****************************************************************************/


/****************************************************************************
 * Public Functions
 ****************************************************************************/

void mmu_ln_setentry(uint32_t ptlevel, uintptr_t lnvaddr, uintptr_t paddr,
                     uintptr_t vaddr, uint64_t mmuflags)
{
  uintptr_t *lntable = (uintptr_t *)lnvaddr;
  size_t index;

  DEBUGASSERT(ptlevel >= MMU_L1_PGD && ptlevel <= MMU_PGT_LEVELS);
  DEBUGASSERT(lnvaddr != 0);

  index = (vaddr >> g_pgt_shift[ptlevel]) & (MMU_PAGE_ENTRIES - 1);

  if (ptlevel < MMU_PGT_LEVELS)
  {
    /* LoongArch LDDIR directly reads directory entries as the physical
     * base address of the next-level page table.
     * Therefor, intermediate directory entries(PGD/PMD) can only store pure
     * physical address and can't contain permission flags
     */
    lntable[index] = (uint64_t)(paddr & PTE_PA_MASK);
  }
  else
  {
    lntable[index] = (uint64_t)(paddr & PTE_PA_MASK) | mmuflags;
  }

  /* Update with memory by flushing the cache(s) */
  mmu_invalidate_tlb_by_vaddr(vaddr);
}

uintptr_t mmu_ln_getentry(uint32_t ptlevel, uintptr_t lnvaddr,
                          uintptr_t vaddr)
{
  uintptr_t *lntable = (uintptr_t *)lnvaddr;
  uint32_t  index;

  DEBUGASSERT(ptlevel >= MMU_L1_PGD && ptlevel <= MMU_PGT_LEVELS);
  DEBUGASSERT(lnvaddr != 0);

  index = (vaddr >> g_pgt_shift[ptlevel]) & (MMU_PAGE_ENTRIES - 1);
  return lntable[index];
}

void mmu_ln_restore(uint32_t ptlevel, uintptr_t lnvaddr, uintptr_t vaddr,
                    uintptr_t entry)
{
  uintptr_t *lntable = (uintptr_t *)lnvaddr;
  uint32_t  index;

  DEBUGASSERT(ptlevel >= MMU_L1_PGD && ptlevel <= MMU_PGT_LEVELS);
  DEBUGASSERT(lnvaddr != 0);

  index = (vaddr >> g_pgt_shift[ptlevel]) & (MMU_PAGE_ENTRIES - 1);
  lntable[index] = entry;

  /* Update with memory by flushing the cache(s) */
  mmu_inv_tlb_by_vaddr(mmu_get_asid(), vaddr & MMU_PAGE_MASK);
}

void mmu_ln_map_region(uint32_t ptlevel, uintptr_t lnvaddr, uintptr_t paddr,
                       uintptr_t vaddr, size_t size, uint64_t mmuflags)
{
  DEBUGASSERT(ptlevel >= MMU_L1_PGD && ptlevel <= MMU_PGT_LEVELS);

  while (Paddr < end_paddr)
  {
    mmu_ln_setentry(ptlevel, lnvaddr, paddr, vaddr, mmuflags);
    paddr += page_size;
    vaddr += page_size;
  }
}

size_t mmu_get_region_size(uint32_t ptlevel)
{
  DEBUGASSERT(ptlevel >= MMU_L1_PGD && ptlevel <= MMU_PGT_LEVELS);

  return g_pgt_sizes[ptlevel - 1];
}
