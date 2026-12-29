/****************************************************************************
 * arch/loongarch/src/common/la64_addrenv_utils.c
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
#include <nuttx/addrenv.h>
#include <nuttx/irq.h>
#include <nuttx/pgalloc.h>
#include <nuttx/sched.h>

#include <arch/barriers.h>

#include "la64_mmu.h"

#ifdef CONFIG_BUILD_KERNEL

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: la64_get_pgtable
 *
 * Description:
 *   Get the physical address of the final level page table(Level 4 PTE)
 *   corresponding to 'vaddr'. If one does not exist, it will be allocated.
 *
 * Input Parameters:
 *   addrenv - Pointer to a structure describing the address environment
 *   vaddr - Virtual address to query for
 *
 * Returned Value:
 *   The physical address of the corresponding final level page table, or
 *   NULL if one does not exist, and there is no free memory to allocate one
 *
 ****************************************************************************/

uintptr_t la64_get_pgtable(arch_addrenv_t *addrenv, uintptr_t vaddr)
{
  uintptr_t paddr;
  uintptr_t ptprev;
  uint32_t  ptlevel;

  if (addrenv == NULL || addrenv->pgd == 0)
  {
    return 0;
  }

  /* Walk from level 1(PGD) down to Level 3(PMD) to obtain Level 4(PTE) */
  paddr = addrenv->pgd;
  ptprev = la64_pgvaddr(paddr);

  for(ptlevel = MMU_L1_PGD; ptlevel < MMU_PGT_LEVELS; ptlevel++)
  {
    paddr = mmu_pte_to_paddr(mmu_ln_getentry(ptlevel, ptprev, vaddr));
    if (paddr == 0)
    {
      paddr = mm_pgalloc(1);
      if (paddr == 0)
      {
        return 0;
      }
      la64_pgwipe(paddr);
      mmu_ln_setentry(ptlevel, ptprev, paddr, vaddr, MMU_UPGT_FLAGS);
    }

    ptprev = la64_pgvaddr(paddr);
  }

  /* Flush the data cache, so the changes are committed to memory */
  UP_DMB();

  return paddr;
}

/****************************************************************************
 * Name: la64_map_pages
 *
 * Description:
 *   Map physical pages into a continuous virtual memory block.
 *
 * Input Parameters:
 *   addrenv - Pointer to a structure describing the address environment.
 *   pages - A pointer to the first element in a array of physical address,
 *     each corresponding to one page of memory.
 *   npages - The number of pages in the list of physical pages to be mapped.
 *   vaddr - The virtual address corresponding to the beginning of the
 *     (continuous) virtual address region.
 *   prot - MMU flags to use.
 *
 * Returned Value:
 *   Zero (OK) is returned on success; a negated errno value is returned
 *   on failure.
 *
 ****************************************************************************/

int la64_map_pages(arch_addrenv_t *addrenv, uintptr_t *pages,
    unsigned int npages, uintptr_t vaddr, int prot)
{
  uintptr_t ptlast;
  uintptr_t paddr;

  /* Add the references to pages[] into the caller's address environment */

  for (; npages > 0; npages--)
  {
    paddr = la64_get_pgtable(addrenv, vaddr);
    if (paddr == 0)
    {
      return -ENOMEM;
    }

    /* Get the address of the last level page table */

    ptlast = la64_pgvaddr(paddr);
    if (!ptlast)
    {
      return -ENOMEM;
    }

    /* Then add the reference */

    paddr = *pages++;
    mmu_ln_setentry(MMU_L4_PTE, ptlast, paddr, vaddr, prot);
    vaddr += MM_PGSIZE;
  }

  /* Flush the data cache, so the changes are committed to memory */

  UP_DMB();

  return OK;
}

/****************************************************************************
 * Name: la64_unmap_pages
 *
 * Description:
 *   Unmap a previously mapped virtual memory region.
 *
 * Input Parameters:
 *   addrenv - Pointer to a structure describing the address environment.
 *   vaddr - The virtual address corresponding to the beginning of the
 *     (continuous) virtual address region.
 *   npages - The number of pages to be unmapped
 *
 * Returned Value:
 *   Zero (OK) is returned on success; a negated errno value is returned
 *   on failure.
 *
 ****************************************************************************/

int la64_unmap_pages(arch_addrenv_t *addrenv, uintptr_t vaddr,
                      unsigned int npages)
{
  uintptr_t ptprev;
  uintptr_t ptlevel;
  uintptr_t paddr;

  if (addrenv == NULL || addrenv->pgd == 0)
  {
    return -EFAULT;
  }

  /* Remove the references from the caller's address environment */

  for (; npages > 0; npages--)
  {
    ptprev = la64_pgvaddr(addrenv->pgd);

    /* Get the current final level entry corresponding to this vaddr */
    for (ptlevel = MMU_L1_PGD; ptlevel < MMU_PGT_LEVELS; ptlevel++)
    {
      paddr = mmu_pte_to_paddr(mmu_ln_getentry(ptlevel, ptprev, vaddr));
      if (paddr == 0)
      {
        return -EFAULT;
      }
      ptprev = la64_pgvaddr(paddr);
    }

    /* Then wipe the reference */

    mmu_ln_clear(MMU_L4_PTE, ptprev, vaddr);
    vaddr += MM_PGSIZE;
  }

  /* Flush the data cache, so the changes are committed to memory */

  UP_DMB();

  return OK;
}

#endif /* CONFIG_BUILD_KERNEL */
