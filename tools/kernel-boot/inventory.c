/*- SPDX-License-Identifier: BSD-2-Clause
 * Read-only FreeBSD loaded-module inventory for kernel boot qualification.
 * cc -std=c11 -Wall -Wextra -Werror inventory.c -lmd -o inventory
 * Output is private test data: module name, actual path, on-disk SHA-256.
 * An on-disk digest alone is not proof of the bytes already loaded in RAM.
 */
#include <sys/param.h>
#include <sys/linker.h>
#include <sha256.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int field_valid(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    for (; *p; ++p) if (iscntrl(*p)) return 0;
    return *s != 0;
}
int main(void)
{
    struct kld_file_stat info;
    char digest[SHA256_DIGEST_STRING_LENGTH];
    int id = 0;
    while ((id = kldnext(id)) > 0) {
        memset(&info, 0, sizeof(info));
        info.version = sizeof(info);
        if (kldstat(id, &info) < 0) { perror("kldstat"); return 1; }
        if (!field_valid(info.name) || !field_valid(info.pathname)) {
            fputs("module inventory has an empty or invalid field\n", stderr);
            return 1;
        }
        if (!SHA256_File(info.pathname, digest)) { perror(info.pathname); return 1; }
        printf("%s\t%s\t%s\n", info.name, info.pathname, digest);
    }
    if (id < 0) { perror("kldnext"); return 1; }
    return ferror(stdout) ? 1 : 0;
}
