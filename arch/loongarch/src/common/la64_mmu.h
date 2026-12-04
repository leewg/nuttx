#ifndef ___ARCH_LOONGARCH_SRC_COMMON_LA64_MMU_H_
#define ___ARCH_LOONGARCH_SRC_COMMON_LA64_MMU_H_

#include <nuttx/config.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define LOONGARCH_DMW0_BASE  0x8000000000000000ULL
#define LOONGARCH_DMW1_BASE  0x9000000000000000ULL

#define la64_pgvaddr(pa)  ((uintptr_t)(pa) | LOONGARCH_DMW1_BASE)
#define la64_pgpaddr(va)  ((uintptr_t)(va) & 0x0000ffffffffffffULL)
#define la64_pgwipe(pa)   memset((void *)la64_pgvaddr(pa), 0, MMU_PAGE_SIZE)

#define MMU_PAGE_SHIFT    (12U)
#define MMU_PAGE_SIZE     (1UL << MMU_PAGE_SHIFT)
#define MMU_PAGE_MASK     (MMU_PAGE_SIZE - 1)
#define MMU_PAGE_ENTRIES  (MMU_PAGE_SIZE / sizeof(uintptr_t))

#define MMU_PGT_LEVELS    (4U)
#define MMU_L1_PGD        (1U)
#define MMU_L2_PUD        (2U)
#define MMU_L3_PMD        (3U)
#define MMU_L4_PTE        (4U)

#define MMU_L1_PAGE_SIZE  (0x8000000000ULL)
#define MMU_L2_PAGE_SIZE  (0x40000000ULL)
#define MMU_L3_PAGE_SIZE  (0x200000ULL)
#define MMU_L4_PAGE_SIZE  (0x1000ULL)

#define MMU_SECTION_ALIGN       (MMU_L3_PAGE_SIZE)
#define MMU_SECTION_ALIGN_MASK  (MMU_L3_PAGE_SIZE - 1)
#define MMU_USER_MAX_VADDR      (1ULL << 48)

#define PTE_V           (1ULL << 0)
#define PTE_D           (1ULL << 1)
#define PTE_PLV_KERN    (1ULL << 2)
#define PTE_PLV_USER    (3ULL << 2)
#define PTE_MAT_SUC     (0ULL << 4)
#define PTE_MAT_CC      (1ULL << 4)
#define PTE_G           (1ULL << 6)
#define PTE_P           (1ULL << 7)
#define PTE_W           (1ULL << 8)
#define PTE_NR          (1ULL << 61)
#define PTE_NX          (1ULL << 62)
#define PTE_RPLV        (1ULL << 63)

#define PTE_PA_MASK     0x0000fffffffff000ULL
#define MMU_UPGT_FLAGS  (0ULL)
#define MMU_KPGT_FLAGS  (0ULL)

#define MMU_UTEXT_FLAGS (PTE_V | PTE_P | PTE_PLV_USER | PTE_MAT_CC)
#define MMU_UDATA_FLAGS (PTE_V | PTE_P | PTE_D | PTE_W | \
                         PTE_PLV_USER | PTE_MAT_CC | PTE_NX)

#ifndef __ASSEMBLY__

static inline bool la64_uservaddr(uintptr_t vaddr)
{
  return vaddr < MMU_USER_MAX_VADDR;
}

static inline uintptr_t mmu_pte_to_paddr(uintptr_t pte)
{
  return pte & PTE_PA_MASK;
}

static inline uintptr_t mmu_get_pgdl_pgbase(void)
{
  uintptr_t pgdl;
  __asm__ __volatile__("csrrd %0, %1" : "=r"(pgdl) : "i"(LOONGARCH_CSR_PGDL));
  return pgdl;
}

static inline void mmu_write_pgdl(uintptr_t pgd_pa, uint16_t asid)
{
  uint64_t asid_val = asid & 0x3ff;
  __asm__ __volatile__(
    "dbar 0\n"
    "csrwr %0, %2\n"
    "csrwr %1, %3\n"
    "ibar 0\n"
    :
    : "r"(asid_val), "r"(pgd_pa),
      "i"(LOONGARCH_CSR_ASID), "i"(LOONGARCH_CSR_PGDL)
    : "memory");
}

static inline void mmu_inv_tlb_by_vaddr(uintptr_t vaddr)
{
  uint64_t asid;
  __asm__ __volatile__("csrrd %0, %1" : "=r"(asid) : "i"(LOONGARCH_CSR_ASID));
  __asm__ __volatile__(
    "dbar 0\n"
    "invtlb 0x5, %0, %1\n"
    :
    : "r"(asid & 0x3ff), "r"(vaddr & ~MMU_PAGE_MASK)
    : "memory");
}

static inline void mmu_inv_tlb_by_asid(uint16_t asid)
{
  __asm__ __volatile__(
    "dbar 0\n"
    "invtlb 0x4, %0, $zero\n"
    :
    : "r"((uint64_t)(asid & 0x3ff))
    : "memory");
}

static inline void mmu_inv_tlb_all(void)
{
  __asm__ __volatile__("dbar 0\n invtlb 0x0, $zero, $zero\n" ::: "memory");
}

static inline uint16_t mmu_get_asid(void)
{
  uint64_t asid;
  __asm__ __volatile__("csrrd %0, %1" : "=r"(asid) : "i"(LOONGARCH_CSR_ASID));
  return (uint16_t)(asid & 0x3ff);
}

/* Compatibility names used by the initial kernel-mode implementation. */
#define mmu_inv_tlb_asid(asid) mmu_inv_tlb_by_asid(asid)
#define mmu_invalidate_tlb_by_vaddr(vaddr) mmu_inv_tlb_by_vaddr(vaddr)

void mmu_ln_setentry(uint32_t ptlevel, uintptr_t lnvaddr, uintptr_t paddr,
                     uintptr_t vaddr, uint64_t mmuflags);
uint64_t mmu_ln_getentry(uint32_t ptlevel, uintptr_t lnvaddr, uintptr_t vaddr);
void mmu_ln_restore(uint32_t ptlevel, uintptr_t lnvaddr, uintptr_t vaddr,
                    uintptr_t entry);

#define mmu_ln_clear(ptlevel, lnvaddr, vaddr) \
  mmu_ln_restore(ptlevel, lnvaddr, vaddr, 0)

void mmu_ln_map_region(uint32_t ptlevel, uintptr_t lnvaddr, uintptr_t paddr,
                       uintptr_t vaddr, size_t size, uint64_t mmuflags);
size_t mmu_get_region_size(uint32_t ptlevel);

#endif /* __ASSEMBLY__ */
#endif /* ___ARCH_LOONGARCH_SRC_COMMON_LA64_MMU_H_ */
