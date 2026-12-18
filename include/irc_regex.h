#ifndef SHADOW_IRC_REGEX_H
#define SHADOW_IRC_REGEX_H
#include <stddef.h>
struct irc_regex;
struct irc_regex *irc_regex_compile(const char *, int, char *, size_t);
int irc_regex_match(struct irc_regex *, const char *);
void irc_regex_free(struct irc_regex *);
int irc_regex_test(const char *, const char *);
#endif
