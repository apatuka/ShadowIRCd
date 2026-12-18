#ifndef SHADOW_OPER_HASH_H
#define SHADOW_OPER_HASH_H
#define OPER_HASH_SIZE 128
int oper_hash(char result[OPER_HASH_SIZE], const char *password);
int oper_verify(const char *hash, const char *password);
int oper_hash_valid(const char *hash);
#endif
