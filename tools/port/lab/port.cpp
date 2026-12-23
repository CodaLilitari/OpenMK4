/* Hands the port's routines to the checker. SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum) */
#include "../../../src/port/install.h"
#include "../../../src/port/port.h"

#include <sys/mman.h>

extern "C" {
void check_add(uint32_t address, void (*body)(void *call), const char *file, int line);
void port_add_all(void);
void port_put_in_place(void);
}

void port_add_all(void) {
    for (const replacement *r = replacement::first; r; r = r->next) {
        const char *file = r->file;
        for (const char *p = file; *p; p++) if (*p == '/') file = p + 1;
        check_add(r->address, (void (*)(void *))r->body, file, r->line);
    }
}
void port_put_in_place(void) {
    port_install(mmap(nullptr, port_stubs_size(), PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
}
