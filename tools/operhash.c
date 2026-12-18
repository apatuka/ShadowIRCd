/* Offline helper. Passwords are never accepted on the command line. */
#include <stdio.h>
#include <string.h>
#include <sodium.h>
#include "oper_hash.h"

int main(void)
{
    char password[514], hash[OPER_HASH_SIZE];
    int ok = 0;
    if (fgets(password, sizeof(password), stdin)) {
        size_t n = strcspn(password, "\r\n");
        password[n] = 0;
        if (n <= 480 && oper_hash(hash, password) && oper_verify(hash, password)) {
            puts(hash);
            ok = 1;
        }
    }
    sodium_memzero(password, sizeof(password));
    return ok ? 0 : 1;
}
