/* Physical memory manager: hands out RAM in 4 KB pages. */
#ifndef PMM_H
#define PMM_H

#include "types.h"

void  pmm_init(void);
void *page_alloc(usize count);           /* NULL if no room */
void  page_free(void *addr, usize count);
usize pmm_total_pages(void);
usize pmm_free_pages(void);

#endif
