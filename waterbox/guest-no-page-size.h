/* Included before every file of the guest build: musl's <limits.h>
 * defines PAGE_SIZE as a macro, which stands in for Odin's own constants
 * of that name (Sh4::PAGE_SIZE...). It is included once here and the macro
 * taken away; the header's guard keeps it away. Odin's CMakeLists.txt does
 * the same for Android's C library (__BIONIC_NO_PAGE_SIZE_MACRO). */
#include <limits.h>
#undef PAGE_SIZE
#undef PAGESIZE
