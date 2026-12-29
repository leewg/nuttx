/**************************************************************************** *
 * boards/loongarch/ls2k0300/pai_evb/scripts/ld-protected.mem
 * ****************************************************************************/

#include <nuttx/config.h>

#ifdef CONFIG_BUILD_KERNEL

/*
 * Kernel mode: only kernel RAM is statically defined.
 * User address space is dynamically created by up_addrenv_craete().
 */
#define KSRAM_START  0x9000000000000000
#define KSRAM_SIZE	 (128 * 1024 * 1024)

#elif defined(CONFIG_BUILD_PROTECTED)

/*
 * PROTECTED mode:
 * 1. kernel ram: 128MB, DMW0, 0x9000_0000_0000_0000
 * 2. user   ram: 128MB, MMU , 0x0000_0000_0800_0000
 */
# define KSRAM_START  0x9000000000000000
# define KSRAM_SIZE   (128 * 1024 * 1024)

# define USRAM_START  0x0000000008000000
# define USRAM_SIZE   (128 * 1024 * 1024)

#else

/*
 * FLAT mode:
 * all 256MB RAM allocate for kernel space,
 */
# define KSRAM_START  CONFIG_RAM_START
# define KSRAM_SIZE   (256 * 1024 * 1024)

# define USRAM_START  0
# define USRAM_SIZE   0

#endif

MEMORY
{
  /* kerne (128MB)：DMW0 map */
  ksram (rwx) : ORIGIN = KSRAM_START, LENGTH = KSRAM_SIZE

#ifdef CONFIG_BUILD_PROTECTED
  /* user  (128MB)：MMU map */
  usram (rwx) : ORIGIN = USRAM_START, LENGTH = USRAM_SIZE
#endif
}
