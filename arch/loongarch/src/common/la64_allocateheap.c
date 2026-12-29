/****************************************************************************
 * arch/loongarch64/src/common/la64_allocateheap.c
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
#include <nuttx/nuttx.h>

#include <stdint.h>
#include <sys/types.h>
#include <nuttx/debug.h>

#include <nuttx/arch.h>
#include <nuttx/board.h>
#include <arch/board/board.h>

#include "la64_internal.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/****************************************************************************
 * Private Data
 ****************************************************************************/

/****************************************************************************
 * Private Functions
 ****************************************************************************/

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: up_allocate_heap/up_allocate_kheap
 *
 * Description:
 *   This function will be called to dynamically set aside the heap region.
 *
 *   - For the normal "flat" build, this function returns the size of the
 *     single heap.
 *   - For the protected build (CONFIG_BUILD_PROTECTED=y) with both kernel-
 *     and user-space heaps (CONFIG_MM_KERNEL_HEAP=y), this function
 *     provides the size of the unprotected, user-space heap.
 *   - For the kernel build (CONFIG_BUILD_KERNEL=y), this function provides
 *     the size of the protected, kernel-space heap.
 *
 *   If a protected kernel-space heap is provided, the kernel heap must be
 *   allocated by an analogous up_allocate_kheap(). A custom version of this
 *   file is needed if memory protection of the kernel heap is required.
 *
 *   The following memory map is assumed for the flat build:
 *
 *     .data region.  Size determined at link time.
 *     .bss  region  Size determined at link time.
 *     IDLE thread stack.  Size determined by CONFIG_IDLETHREAD_STACKSIZE.
 *     Heap.  Extends to the end of SRAM.
 *
 *   The following memory map is assumed for the kernel build:
 *
 *     Kernel .data region.  Size determined at link time.
 *     Kernel .bss  region  Size determined at link time.
 *     Kernel IDLE thread stack.  Size determined by CONFIG_IDLETHREAD_STACKSIZE.
 *     Padding for alignment
 *     User .data region.  Size determined at link time.
 *     User .bss region  Size determined at link time.
 *     Kernel heap.  Size determined by CONFIG_MM_KERNEL_HEAPSIZE.
 *     User heap.  Extends to the end of SRAM.
 *
 ****************************************************************************/

#ifdef CONFIG_BUILD_KERNEL
void weak_function up_allocate_kheap(void **heap_start, size_t *heap_size)
#else
void weak_function up_allocate_heap(void **heap_start, size_t *heap_size)
#endif
{
#if defined (CONFIG_BUILD_KERNEL)
  /* Kernel mode: place kernel heap after g_idle_topstack (and aligned _end),
   * strictly bounded within the first 128MB kernel DMW window.
   */

  uintptr_t kheap_base = (uintptr_t)g_idle_topstack;
  uintptr_t end_align = (((uintptr_t)_end) + 15U) & ~(uintptr_t)15U;
  uintptr_t kram_end = (uintptr_t)CONFIG_RAM_START + (128UL * 1024UL * 1024UL);
  size_t avail;

  if (kheap_base < end_align)
  {
    kheap_base = end_align;
  }
  if (kheap_base >= kram_end)
  {
    *heap_start = NULL;
    *heap_size = 0;
    syslog(LOG_EMERG, "kernel: invalid kheap_base=%p\n", (void *)kheap_base);
    return;
  }
  avail = (size_t)(kram_end - kheap_base);

#ifdef CONFIG_MM_KERNEL_HEAPSIZE
  *heap_size = (avail < (size_t)CONFIG_MM_KERNEL_HEAPSIZE) ?
                avail : (size_t)CONFIG_MM_KERNEL_HEAPSIZE;
#else
  *heap_size = avail;
#endif

  *heap_start = (void *)kheap_base;

  syslog(LOG_EMERG, "kernel: kheap_start=%p, kheap_size=0x%"PRIx64"\n",
         *heap_start, *heap_size);
#elif defined(CONFIG_BUILD_PROTECTED) && defined(CONFIG_MM_KERNEL_HEAP)
  /* Get the unaligned size and position of the user-space heap.
   * This heap begins after the user-space .bss section at an offset
   * of CONFIG_MM_KERNEL_HEAPSIZE (subject to alignment).
   */

  uintptr_t ubase = (uintptr_t)USERSPACE->us_bssend  + CONFIG_MM_KERNEL_HEAPSIZE;
  size_t    usize = (uintptr_t)USERSPACE->us_heapend - ubase;

  /* Return the user-space heap settings */

  *heap_start = (void *)ubase;
  *heap_size  = usize;
  syslog(LOG_EMERG, "protected: heap_start=0x%p, heap_size=0x%"PRIx64"\n", *heap_start, *heap_size);
#else

  /* Return the user-space heap settings */

  *heap_start = (void *)g_idle_topstack;
  *heap_size = CONFIG_RAM_END - (size_t)g_idle_topstack;
  syslog(LOG_EMERG, "flat: heap_start=0x%p, heap_size=0x%"PRIx64"\n", *heap_start, *heap_size);
#endif
}

/****************************************************************************
 * Name: up_allocate_kheap
 *
 * Description:
 *   For the kernel build (CONFIG_BUILD_PROTECTED/KERNEL=y) with both kernel-
 *   and user-space heaps (CONFIG_MM_KERNEL_HEAP=y), this function allocates
 *   the kernel-space heap.  A custom version of this function is needed if
 *   memory protection of the kernel heap is required.
 *
 ****************************************************************************/

#if defined(CONFIG_BUILD_PROTECTED) && defined(CONFIG_MM_KERNEL_HEAP)
void weak_function up_allocate_kheap(void **heap_start, size_t *heap_size)
{
  /* Get the unaligned size and position of the user-space heap.
   * This heap begins after the user-space .bss section at an offset
   * of CONFIG_MM_KERNEL_HEAPSIZE (subject to alignment).
   */

  uintptr_t ubase = (uintptr_t)USERSPACE->us_bssend +
                    CONFIG_MM_KERNEL_HEAPSIZE;

  /* Return the kernel heap settings (i.e., the part of the heap region
   * that was not dedicated to the user heap).
   */

  *heap_start = (void *)USERSPACE->us_bssend;
  *heap_size = ubase - (uintptr_t)USERSPACE->us_bssend;

  syslog(LOG_EMERG, "protected: kheap_start=0x%p, kheap_size=0x%"PRIx64"\n", *heap_start, *heap_size);
}
#endif
