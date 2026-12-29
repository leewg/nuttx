/****************************************************************************
 * arch/loongarch/src/common/la64_addrenv.c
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
 * Address Environment Interfaces
 *
 * Low-level interfaces used in binfmt/ to instantiate tasks with address
 * environments.  These interfaces all operate on type arch_addrenv_t which
 * is an abstract representation of a task group's address environment and
 * must be defined in arch/arch.h if CONFIG_ARCH_ADDRENV is defined.
 *
 *   up_addrenv_create   - Create an address environment
 *   up_addrenv_destroy  - Destroy an address environment.
 *   up_addrenv_vtext    - Returns the virtual base address of the .text
 *                         address environment
 *   up_addrenv_vdata    - Returns the virtual base address of the .bss/.data
 *                         address environment
 *   up_addrenv_heapsize - Returns the size of the initial heap allocation.
 *   up_addrenv_select   - Instantiate an address environment
 *   up_addrenv_clone    - Copy an address environment from one location to
 *                        another.
 *
 * Higher-level interfaces used by the tasking logic.  These interfaces are
 * used by the functions in sched/ and all operate on the thread which whose
 * group been assigned an address environment by up_addrenv_clone().
 *
 *   up_addrenv_attach   - Clone the address environment assigned to one TCB
 *                         to another.  This operation is done when a pthread
 *                         is created that share's the same address
 *                         environment.
 *   up_addrenv_detach   - Release the threads reference to an address
 *                         environment when a task/thread exits.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>

#include <errno.h>
#include <assert.h>
#include <string.h>
#include <nuttx/debug.h>

#include <nuttx/addrenv.h>
#include <nuttx/arch.h>
#include <nuttx/compiler.h>
#include <nuttx/irq.h>
#include <nuttx/pgalloc.h>

#include <arch/barriers.h>

#include "addrenv.h"
#include "la64_mmu.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* LoongArch support 10bit ASID(0~1023), 0 reserved for kernel/idle */
#define ASID_MIN  1
#define ASID_MAX  1023
#define ASID_BITMAP_WORDS ((ASID_MAX+64)/64)

/* The default top address of the process user virtual stack(falls in the
 * high bit of eht 48-bit lower half to avoid conflict with the heap */
#ifndef CONFIG_ARCH_STACK_VBASE
#define CONFIG_ARCH_STACK_VBASE 0x00007fff00000000ULL
#endif

/* ASID bitmap management and circular cursor */
static uint64_t g_asid_bitmap[ASID_BITMAP_WORDS];
static uint16_t g_next_asid = ASID_MIN;

/****************************************************************************
 * Public Data
 ****************************************************************************/


/****************************************************************************
 * Private Functions
 ****************************************************************************/

/****************************************************************************
 * Name: la64_alloc_asid
 *
 * Description:
 *  Allocate a free ASID from 1~1023.
 *  If a wraparound or reuse occurs, refresh the old TLB entry for the
 *  corresponding ASID to prevent stale mappings from being hit.
 *
 ****************************************************************************/

static uint16_t la64_alloc_asid(void)
{
  irqstate_t flags = enter_critical_section();
  uint16_t asid = 0;

  for (uint16_t i = 0; i < ASID_MAX; i++)
  {
    uint16_t cand = g_next_asid;
    g_next_asid = (cand >= ASID_MAX) ? ASID_MIN : (cand + 1);

    size_t word = cand >> 6;
    uint64_t mask = 1ULL << (cand & 63);

    if ((g_asid_bitmap[word] & mask) == 0)
    {
      g_asid_bitmap[word] |= mask;
      asid = cand;
      break;
    }
  }

  /* Extreme case: If the number of concurrently active processes exceeds 1023,
   * force reuse and globally refresh the TLB */
  if (asid == 0)
  {
    asid = g_next_asid;
    g_next_asid = (asid >= ASID_MAX) ? ASID_MIN : (asid + 1);
    mmu_inv_tlb_all();
  }
  else
  {
    mmu_inv_tlb_by_asid(asid);
  }

  leave_critical_section(flags);
  return asid;
}

/****************************************************************************
 * Name: la64_free_asid
 *
 * Description:
 *   Reclaim the ASID occupied by the process and invalidate its TLB entry.
 *
 ****************************************************************************/

static void la64_free_asid(uint16_t asid)
{
  if (asid >= ASID_MIN && asid <= ASID_MAX)
  {
    irqstate_t flags = enter_critical_section();
    mmu_inv_tlb_by_asid(asid);
    g_asid_bitmap[asid>>6] &= ~(1ULL << (asid & 63));
    leave_critical_section(flags);
  }
}

static int vaddr_is_shm(uintptr_t vaddr)
{
#if defined(CONFIG_ARCH_SHM_VBASE) && defined(ARCH_SHM_VEND)
  return vaddr >= CONFIG_ARCH_SHM_VBASE && vaddr < ARCH_SHM_VEND;
#else
  UNUSED(vaddr);
  return false;
#endif
}

/****************************************************************************
 * Name: create_region
 *
 * Description:
 *  Allocate physical memory page by page for the specified virtual range
 *  [vbase, vbase+size] and establish a 4-level page table mapping.
 *
 ****************************************************************************/

static int create_region(arch_addrenv_t *addrenv, uintptr_t vaddr,
    size_t size, uint64_t mmuflags)
{
  uintptr_t ptlast;
  uintptr_t paddr;
  int       npages;
  int       i;

  npages = MM_NPAGES(size);

  for (i = 0; i < npages; i++)
  {
    paddr = la64_get_pgtable(addrenv, vaddr);
    if (paddr == 0)
    {
      return -ENOMEM;
    }
    ptlast = la64_pgvaddr(paddr);

    paddr = mm_pgalloc(1);
    if (paddr == 0)
    {
      return -ENOMEM;
    }

    la64_pgwipe(paddr);
    mmu_ln_setentry(MMU_L4_PTE, ptlast, paddr, vaddr, mmuflags);
    vaddr += MM_PGSIZE;
  }

  UP_DMB();

  return npages;
}

/****************************************************************************
 * Name: destroy_pgtable_recursive
 *
 * Description:
 *  Recursively traverse the 4-level page table releasing all leaf physical
 *  page and the physical pages occupied by the intermediate-level page tables
 *  themselves.
 *
 ****************************************************************************/

static void destroy_pgtable_recursive(uint32_t ptlevel, uintptr_t lntable_pa,
                                      uintptr_t base_vaddr)
{
  uintptr_t *lntable;
  size_t    region_size;
  int       i;

  if (lntable_pa == 0)
  {
    return;
  }

  lntable = (uintptr_t *)la64_pgvaddr(lntable_pa);
  region_size = mmu_get_region_size(ptlevel);

  for (i = 0; i < MMU_PAGE_ENTRIES; i++)
  {
    uint64_t entry = lntable[i];
    uintptr_t child_pa;
    uintptr_t cur_vaddr = base_vaddr + ((uintptr_t)i * region_size);

    if (entry == 0)
    {
      continue;
    }

    child_pa = mmu_pte_to_paddr(entry);

    if (ptlevel < MMU_PGT_LEVELS)
    {
      /* Recursively free lower-level page tables (PGD->PUD->PMD->PTE) */
      destroy_pgtable_recursive(ptlevel + 1, child_pa, cur_vaddr);
    }
    else
    {
      /* Leaf level(Level 4 PTE): free map user physical page */
      if (!vaddr_is_shm(cur_vaddr) && child_pa != 0)
      {
        mm_pgfree(child_pa, 1);
      }
    }

    lntable[i] = 0;
  }

  /* Free the 4KB physical page currently occupied by the
   * page table itself */
  mm_pgfree(lntable_pa, 1);
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: up_addrenv_create
 *
 * Description:
 *   This function is called when a new task is created in order to
 *   instantiate an address environment for the new task group.
 *   up_addrenv_create() is essentially the allocator of the physical
 *   memory for the new task.
 *
 * Input Parameters:
 *   textsize - The size (in bytes) of the .text address environment needed
 *     by the task.  This region may be read/execute only.
 *   datasize - The size (in bytes) of the .data/.bss address environment
 *     needed by the task.  This region may be read/write only.  NOTE: The
 *     actual size of the data region that is allocated will include a
 *     OS private reserved region at the beginning.  The size of the
 *     private, reserved region is give by ARCH_DATA_RESERVE_SIZE.
 *   heapsize - The initial size (in bytes) of the heap address environment
 *     needed by the task.  This region may be read/write only.
 *   addrenv - The location to return the representation of the task address
 *     environment.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_create(size_t textsize, size_t datasize, size_t heapsize,
                      arch_addrenv_t *addrenv)
{
  int       ret;
  uintptr_t resvbase;
  uintptr_t resvsize;
  uintptr_t textbase;
  uintptr_t database;
  uintptr_t heapbase;

  DEBUGASSERT(addrenv != NULL);
  DEBUGASSERT(MM_ISALIGNED(ARCH_ADDRENV_VBASE));

  /* Make sure the address environment is wiped before doing anything */
  memset(addrenv, 0, sizeof(arch_addrenv_t));

  /* Allocate root PGD table (Level 1) */
  addrenv->pgd = mm_pgalloc(1);
  if (addrenv->pgd == 0)
  {
    serr("ERROR: Failed to Allocate root PGD table\n");
    return -ENOMEM;
  }

  la64_pgwipe(addrenv->pgd);
  addrenv->asid = la64_alloc_asid();

  /* Note: Kernel runs in DMW1 directly-mapped window, so no kernel page table
   * mapping need to be copied into user PGD.
   */

#if (CONFIG_ARCH_TEXT_VBASE != 0x0) && (CONFIG_ARCH_HEAP_VBASE != 0x0)
  resvbase = CONFIG_ARCH_DATA_VBASE;
  resvsize = ARCH_DATA_RESERVE_SIZE;
  textbase = CONFIG_ARCH_TEXT_VBASE;
  database = resvbase + MM_PGALIGNUP(resvsize);
  heapbase = CONFIG_ARCH_HEAP_VBASE;
#else
  resvbase = ARCH_ADDRENV_VBASE;
  resvsize = ARCH_DATA_RESERVE_SIZE;
  textbase = resvbase + MM_PGALIGNUP(resvsize);
  database = textbase + MM_PGALIGNUP(textsize);
  heapbase = database + MM_PGALIGNUP(datasize);
#endif

  /* Allocate 1 extra page for heap, temporary fix for #5811 */

  heapsize = heapsize + MM_PGALIGNUP(CONFIG_DEFAULT_TASK_STACKSIZE);

  /* Map the reserved area */

  ret = create_region(addrenv, resvbase, resvsize, MMU_UDATA_FLAGS);
  if (ret < 0)
  {
    berr("ERROR: Failed to create reserved region: %d\n", ret);
    goto errout;
  }

  /* Map .text region */
  ret = create_region(addrenv, textbase, textsize, MMU_UTEXT_FLAGS);
  if (ret < 0)
    {
      berr("ERROR: Failed to create .text region: %d\n", ret);
      goto errout;
    }

  /* Map .bss/.data region */
  ret = create_region(addrenv, database, datasize, MMU_UDATA_FLAGS);
  if (ret < 0)
    {
      berr("ERROR: Failed to create .bss/.data region: %d\n", ret);
      goto errout;
    }

  /* Map heap region */
  ret = create_region(addrenv, heapbase, heapsize, MMU_UDATA_FLAGS);
  if (ret < 0)
    {
      berr("ERROR: Failed to create heap region: %d\n", ret);
      goto errout;
    }

  /* Save the heap base and initial size allocated. These will be needed when
   * the heap data structures are initialized.
   */

  addrenv->heapvbase = heapbase;
  addrenv->heapsize = MM_PGALIGNUP(heapsize);

  /* Save the text base */

  addrenv->textvbase = textbase;

  /* Save the data base */

  addrenv->datavbase = database;

  /* When all is set and done, flush the data caches */

  UP_ISB();
  UP_DMB();

  return OK;

errout:
  up_addrenv_destroy(addrenv);
  return ret;
}

/****************************************************************************
 * Name: up_addrenv_destroy
 *
 * Description:
 *   This function is called when a final thread leaves the task group and
 *   the task group is destroyed.  This function then destroys the defunct
 *   address environment, releasing the underlying physical memory.
 *
 * Input Parameters:
 *   addrenv - The address environment to be destroyed.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_destroy(arch_addrenv_t *addrenv)
{
  DEBUGASSERT(addrenv);

  /* Make sure the caches are flushed before doing this */

  UP_ISB();
  UP_DMB();

  if (addrenv->pgd != 0)
  {
    destroy_pgtable_recursive(MMU_L1_PGD, addrenv->pgd, 0);
    addrenv->pgd = 0;
  }

  if (addrenv->asid != 0)
  {
    la64_free_asid(addrenv->asid);
    addrenv->asid = 0;
  }

  /* Recursively destroy it all, need to table walk */

  /* Things start from the beginning of the user virtual memory */

  memset(addrenv, 0, sizeof(arch_addrenv_t));
  return OK;
}

/****************************************************************************
 * Name: up_addrenv_vtext
 *
 * Description:
 *   Return the virtual address associated with the newly create .text
 *   address environment.  This function is used by the binary loaders in
 *   order get an address that can be used to initialize the new task.
 *
 * Input Parameters:
 *   addrenv - The representation of the task address environment previously
 *      returned by up_addrenv_create.
 *   vtext - The location to return the virtual address.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_vtext(arch_addrenv_t *addrenv, void **vtext)
{
  DEBUGASSERT(addrenv && vtext);
  *vtext = (void *)addrenv->textvbase;
  return OK;
}

/****************************************************************************
 * Name: up_addrenv_vdata
 *
 * Description:
 *   Return the virtual address associated with the newly create .text
 *   address environment.  This function is used by the binary loaders in
 *   order get an address that can be used to initialize the new task.
 *
 * Input Parameters:
 *   addrenv - The representation of the task address environment previously
 *      returned by up_addrenv_create.
 *   textsize - For some implementations, the text and data will be saved
 *      in the same memory region (read/write/execute) and, in this case,
 *      the virtual address of the data just lies at this offset into the
 *      common region.
 *   vdata - The location to return the virtual address.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_vdata(arch_addrenv_t *addrenv, uintptr_t textsize,
                     void **vdata)
{
  DEBUGASSERT(addrenv && vdata);
  *vdata = (void *)addrenv->datavbase;
  return OK;
}

/****************************************************************************
 * Name: up_addrenv_vheap
 *
 * Description:
 *   Return the heap virtual address associated with the newly created
 *   address environment.  This function is used by the binary loaders in
 *   order get an address that can be used to initialize the new task.
 *
 * Input Parameters:
 *   addrenv - The representation of the task address environment previously
 *      returned by up_addrenv_create.
 *   vheap - The location to return the virtual address.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

#ifdef CONFIG_BUILD_KERNEL
int up_addrenv_vheap(const arch_addrenv_t *addrenv, void **vheap)
{
  DEBUGASSERT(addrenv && vheap);
  *vheap = (void *)addrenv->heapvbase;
  return OK;
}
#endif

/****************************************************************************
 * Name: up_addrenv_heapsize
 *
 * Description:
 *   Return the initial heap allocation size.  That is the amount of memory
 *   allocated by up_addrenv_create() when the heap memory region was first
 *   created.  This may or may not differ from the heapsize parameter that
 *   was passed to up_addrenv_create()
 *
 * Input Parameters:
 *   addrenv - The representation of the task address environment previously
 *     returned by up_addrenv_create.
 *
 * Returned Value:
 *   The initial heap size allocated is returned on success; a negated
 *   errno value on failure.
 *
 ****************************************************************************/

#ifdef CONFIG_BUILD_KERNEL
ssize_t up_addrenv_heapsize(const arch_addrenv_t *addrenv)
{
  DEBUGASSERT(addrenv);
  return (ssize_t)addrenv->heapsize;
}
#endif

/****************************************************************************
 * Name: up_addrenv_select
 *
 * Description:
 *   After an address environment has been established for a task (via
 *   up_addrenv_create()), this function may be called to instantiate
 *   that address environment in the virtual address space.  This might be
 *   necessary, for example, to load the code for the task from a file or
 *   to access address environment private data.
 *
 * Input Parameters:
 *   addrenv - The representation of the task address environment previously
 *     returned by up_addrenv_create.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_select(const arch_addrenv_t *addrenv)
{
  DEBUGASSERT(addrenv && addrenv->pgd);
  mmu_write_pgdl(addrenv->pgd, addrenv->asid);

  UP_DMB();
  UP_ISB();

  return OK;
}

/****************************************************************************
 * Name: up_addrenv_coherent
 *
 * Description:
 *   Flush D-Cache and invalidate I-Cache in preparation for a change in
 *   address environments.  This should immediately precede a call to
 *   up_addrenv_select();
 *
 * Input Parameters:
 *   addrenv - Describes the address environment to be made coherent.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_coherent(const arch_addrenv_t *addrenv)
{
  /* Nothing needs to be done */
  UNUSED(addrenv);
  UP_DMB();
  UP_ISB();

  return OK;
}

/****************************************************************************
 * Name: up_addrenv_clone
 *
 * Description:
 *   Duplicate an address environment.  This does not copy the underlying
 *   memory, only the representation that can be used to instantiate that
 *   memory as an address environment.
 *
 * Input Parameters:
 *   src - The address environment to be copied.
 *   dest - The location to receive the copied address environment.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_clone(const arch_addrenv_t *src,
                     arch_addrenv_t *dest)
{
  DEBUGASSERT(src && dest);
  memcpy(dest, src, sizeof(arch_addrenv_t));
  return OK;
}

/****************************************************************************
 * Name: up_addrenv_attach
 *
 * Description:
 *   This function is called from the core scheduler logic when a thread
 *   is created that needs to share the address environment of its task
 *   group.
 *
 * Input Parameters:
 *   ptcb  - The tcb of the parent task.
 *   tcb   - The tcb of the thread needing the address environment.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_attach(struct tcb_s *ptcb, struct tcb_s *tcb)
{
  /* There is nothing that needs to be done */

  UNUSED(ptcb);
  UNUSED(tcb);
  return OK;
}

/****************************************************************************
 * Name: up_addrenv_detach
 *
 * Description:
 *   This function is called when a task or thread exits in order to release
 *   its reference to an address environment.  The address environment,
 *   however, should persist until up_addrenv_destroy() is called when the
 *   task group is itself destroyed.  Any resources unique to this thread
 *   may be destroyed now.
 *
 * Input Parameters:
 *   tcb - The TCB of the task or thread whose the address environment will
 *     be released.
 *
 * Returned Value:
 *   Zero (OK) on success; a negated errno value on failure.
 *
 ****************************************************************************/

int up_addrenv_detach(struct tcb_s *tcb)
{
  /* There is nothing that needs to be done */

  UNUSED(tcb);
  return OK;
}
