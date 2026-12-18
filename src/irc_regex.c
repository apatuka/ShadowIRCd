#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#if PCRE2_MAJOR == 10 && PCRE2_MINOR < 30
#error "PCRE2 10.30 or newer is required"
#endif
#include <stdlib.h>
#include <stdio.h>
#include "irc_regex.h"

struct irc_regex {
    pcre2_code *code;
    pcre2_match_data *data;
    pcre2_match_context *context;
};

void irc_regex_free(struct irc_regex *rx)
{
    if (!rx) return;
    pcre2_match_context_free(rx->context);
    pcre2_match_data_free(rx->data);
    pcre2_code_free(rx->code);
    free(rx);
}

struct irc_regex *irc_regex_compile(const char *pattern, int ignore_case,
                                    char *message, size_t size)
{
    int err;
    PCRE2_SIZE offset;
    struct irc_regex *rx = calloc(1, sizeof(*rx));
    if (message && size) snprintf(message, size, "Cannot allocate regular expression");
    if (!rx) return NULL;
    rx->code = pcre2_compile((PCRE2_SPTR)pattern, PCRE2_ZERO_TERMINATED,
                            ignore_case ? PCRE2_CASELESS : 0, &err, &offset, NULL);
    if (!rx->code) {
        if (message && size) {
            PCRE2_UCHAR detail[160];
            if (pcre2_get_error_message(err, detail, sizeof(detail)) >= 0)
                snprintf(message, size, "%s at offset %zu", (char *)detail, (size_t)offset);
            else
                snprintf(message, size, "PCRE2 error %d", err);
        }
        irc_regex_free(rx);
        return NULL;
    }
    rx->data = pcre2_match_data_create(1, NULL);
    rx->context = pcre2_match_context_create(NULL);
    if (!rx->data || !rx->context) {
        irc_regex_free(rx);
        return NULL;
    }
    pcre2_set_match_limit(rx->context, 100000);
    pcre2_set_depth_limit(rx->context, 256);
    pcre2_set_heap_limit(rx->context, 1024); /* KiB */
    return rx;
}

int irc_regex_match(struct irc_regex *rx, const char *text)
{
    return rx && pcre2_match(rx->code, (PCRE2_SPTR)text, PCRE2_ZERO_TERMINATED,
                             0, 0, rx->data, rx->context) >= 0;
}

int irc_regex_test(const char *pattern, const char *text)
{
    struct irc_regex *rx = irc_regex_compile(pattern, 1, NULL, 0);
    int match = irc_regex_match(rx, text);
    irc_regex_free(rx);
    return match;
}
