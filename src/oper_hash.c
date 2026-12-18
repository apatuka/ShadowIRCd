#include <sodium.h>
#include <string.h>
#include "oper_hash.h"

#if OPER_HASH_SIZE < crypto_pwhash_STRBYTES
#error "OPER_HASH_SIZE is too small for the installed libsodium"
#endif

int oper_hash(char result[OPER_HASH_SIZE], const char *password)
{
    return password && *password && sodium_init() >= 0 &&
        crypto_pwhash_str_alg(result, password, strlen(password),
                              crypto_pwhash_OPSLIMIT_INTERACTIVE,
                              crypto_pwhash_MEMLIMIT_INTERACTIVE,
                              crypto_pwhash_ALG_ARGON2ID13) == 0;
}

int oper_hash_valid(const char *hash)
{
    return hash && !strncmp(hash, "$argon2id$", 10) &&
        strlen(hash) < OPER_HASH_SIZE && sodium_init() >= 0 &&
        crypto_pwhash_str_needs_rehash(hash, crypto_pwhash_OPSLIMIT_INTERACTIVE,
                                      crypto_pwhash_MEMLIMIT_INTERACTIVE) >= 0;
}

int oper_verify(const char *hash, const char *password)
{
    return password && *password && oper_hash_valid(hash) &&
        crypto_pwhash_str_verify(hash, password, strlen(password)) == 0;
}
