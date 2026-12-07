#include <assert.h>
#include <errno.h>
#include <sys/types.h>
#include <regex.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include <meta_common.h>
#include <meta_regex.h>

struct regex_tag {
    regex_t re;
    regmatch_t matches[64];

    // Save result so we can check for errors
    int result;

    // We must compile before we search.
    int compiled_ok;

    int nmatch;
    int too_many_groups;
};

regex regex_new(void)
{
    regex p;

    if ((p = malloc(sizeof *p)) != NULL)
        memset(p, 0, sizeof *p);

    return p;
}

void regex_free(regex p)
{
    if (p == NULL)
        return;

    if (p->compiled_ok)
        regfree(&p->re);

    free(p);
}

status_t regex_comp(regex p, const char *expr)
{
    size_t maxmatches = sizeof p->matches / sizeof *p->matches;
    int cflags = REG_EXTENDED;

    assert(p != NULL);
    assert(expr != NULL);

    if (p->compiled_ok)
        regfree(&p->re);

    p->compiled_ok = 0;
    p->nmatch = 0;
    p->too_many_groups = 0;

    p->result = regcomp(&p->re, expr, cflags);
    if (p->result != 0)
        return failure;

    if (p->re.re_nsub >= maxmatches) {
        regfree(&p->re);
        p->too_many_groups = 1;
        return fail(E2BIG);
    }

    p->compiled_ok = 1;
    return success;
}

int regex_exec(regex p, const char *haystack)
{
    int eflags = 0;
    size_t maxmatches = sizeof p->matches / sizeof *p->matches;

    assert(p != NULL);
    assert(haystack != NULL);
    assert(p->compiled_ok);

    p->nmatch = 0;
    p->result = regexec(&p->re, haystack, maxmatches, p->matches, eflags);
    if (p->result != 0)
        return p->result == REG_NOMATCH ? 0 : -1;

    p->nmatch = (int)(p->re.re_nsub + 1);
    return p->nmatch;
}

size_t regex_error(regex p, char *buf, size_t bufsize)
{
    assert(p != NULL);
    if (p->too_many_groups) {
        const char msg[] = "Too many subexpressions";

        if (bufsize > 0)
            snprintf(buf, bufsize, "%s", msg);

        return sizeof msg;
    }

    return regerror(p->result, &p->re, buf, bufsize);
}

status_t regex_get_match_index(regex p, int index, size_t *pso, size_t *peo)
{
    assert(p != NULL);
    assert(pso != NULL);
    assert(peo != NULL);
    assert(p->compiled_ok);
    assert(index >= 0 && index < p->nmatch);

    if (p->matches[index].rm_so == -1)
        return fail(ENOENT);

    *pso = (size_t)p->matches[index].rm_so;
    *peo = (size_t)p->matches[index].rm_eo;
    return success;
}

status_t regex_get_match(regex p, int index, const char *src, char *dest, size_t destsize)
{
    assert(p != NULL);
    assert(index >= 0);
    assert(src != NULL);
    assert(dest != NULL);
    assert(destsize > 0);

    size_t so, eo;
    if (!regex_get_match_index(p, index, &so, &eo))
        return failure;

    if (eo - so + 1 > destsize)
        return fail(ENOSPC);

    memcpy(dest, &src[so], eo - so);
    dest[eo - so] = '\0';
    return success;
}

#ifdef CHECK_REGEX

static int check_group_limit(regex p)
{
    char expr[64 * 3 + 1];
    char haystack[65];
    char errbuf[64];
    const char msg[] = "Too many subexpressions";

    for (size_t i = 0; i < 64; i++)
        memcpy(expr + 3 * i, "(a)", 3);

    memset(haystack, 'a', 64);
    haystack[63] = '\0';
    expr[63 * 3] = '\0';

    // 63 subexpressions plus the full match fit in matches[64].
    if (!regex_comp(p, expr) || regex_exec(p, haystack) != 64)
        return 77;

    for (int j = 0; j < 64; j++) {
        size_t so, eo;
        if (!regex_get_match_index(p, j, &so, &eo))
            return 77;
        if (so != (size_t)(j == 0 ? 0 : j - 1) ||
            eo != (size_t)(j == 0 ? 63 : j))
            return 77;
    }

    // The next subexpression must be rejected, not silently truncated.
    expr[63 * 3] = '(';
    expr[64 * 3] = '\0';
    errno = 0;
    if (regex_comp(p, expr) != failure || errno != E2BIG)
        return 77;
    if (p->compiled_ok || p->nmatch != 0)
        return 77;

    if (regex_error(p, NULL, 0) != sizeof msg ||
        regex_error(p, errbuf, sizeof errbuf) != sizeof msg ||
        memcmp(errbuf, msg, sizeof msg) != 0)
        return 77;

    // A short error buffer is terminated; the return value is unchanged.
    memset(errbuf, 'x', sizeof errbuf);
    if (regex_error(p, errbuf, 4) != sizeof msg ||
        memcmp(errbuf, "Too", 4) != 0 || errbuf[4] != 'x')
        return 77;

    // Recompilation must work and must clear the wrapper error.
    if (!regex_comp(p, "(a)") || p->nmatch != 0 || p->too_many_groups ||
        regex_exec(p, "a") != 2)
        return 77;

    return 0;
}

static int check_match_state(regex p)
{
    size_t so, eo;

    // Reuse a compiled expression. Check offsets, not just substrings.
    if (!regex_comp(p, "(a)?(b)") || regex_exec(p, "xxab") != 3)
        return 77;
    if (!regex_get_match_index(p, 1, &so, &eo) || so != 2 || eo != 3)
        return 77;
    if (regex_exec(p, "xxb") != 3)
        return 77;
    if (regex_get_match_index(p, 1, &so, &eo) != failure || errno != ENOENT)
        return 77;
    if (!regex_get_match_index(p, 2, &so, &eo) || so != 2 || eo != 3)
        return 77;

    // White-box checks: retrieving an old match would violate the API.
    if (regex_exec(p, "xxx") != 0 || p->nmatch != 0)
        return 77;
    if (regex_exec(p, "b") != 3 || !regex_comp(p, "a") || p->nmatch != 0)
        return 77;
    if (regex_exec(p, "a") != 1 || regex_comp(p, "(") != failure ||
        p->compiled_ok || p->nmatch != 0)
        return 77;
    if (!regex_comp(p, "b") || regex_exec(p, "b") != 1)
        return 77;

    return 0;
}

int main(void)
{
    regex p;
    char errbuf[1000];

    static const struct {
        const char *re;
        const char *haystack;

        // We expect a compilation result (most times 0), and an
        // execution result. The latter varies with the expression.
        status_t compres;
        int expected;
        // NULL denotes an unmatched group; "" denotes an empty match.
        const char *matches[10];
    } tests[] = {
        { "[a-c-e]",                    "abc",              failure,  -1, { NULL } },    // intentional error
        { "abc",                        "abc",              success,   1, { "abc", NULL } },
        { "abc",                        "def",              success,   0, { NULL } },
        { "(abc)",                      "abc",              success,   2, { "abc", "abc" } },
        { "foobar",                     "xxfoobarxx",       success,   1, {"foobar",  NULL } },
        { "(foo)(bar)",                 "xxfoobarxx",       success,   3, { "foobar", "foo", "bar", NULL } },
        { "ab*",                        "abc",              success,   1, { "ab", NULL } },
        { "ab*",                        "abcdefghiabcde",   success,   1, { "ab", NULL } },
        { "ab.*",                       "xxabcdefghiabcde", success,   1, { "abcdefghiabcde", NULL } },
        { "(abc|def)",                  "abc",              success,   2, { "abc", "abc", NULL } },
        { "abc",                        "xabc",             success,   1, { "abc", NULL } },
        { "abc",                        "abcx",             success,   1, { "abc", NULL } },
        { "abc",                        "xabcx",            success,   1, { "abc", NULL } },
        { "abc",                        "abc abc",          success,   1, { "abc", NULL } },
        { "(abc)",                      "abc abc",          success,   2, { "abc", "abc", NULL } },
        { "(abc){1,}",                  "abcabcabc",        success,   2, { "abcabcabc", "abc", NULL } },
        { "(@index\\()([^)]*)\\)",      "@index(foo)",      success,   3, { "@index(foo)", "@index(", "foo", NULL } },
        { "@(index|xref)(\\([^)]*\\))", "@index(foo)",      success,   3, { "@index(foo)", "index", "(foo)", NULL } },
        { "@(index|xref)\\([^\\)]*\\)", "@xref(bar)",       success,   2, { "@xref(bar)", "xref" } },
        { "@(index|xref)\\([^)]*\\)",   "@xref(baz",        success,   0, { NULL } },
        { "(a)?(b)",                    "b",                success,   3, { "b", NULL, "b" } },
        { "(a)?(b)",                    "ab",               success,   3, { "ab", "a", "b" } },
        { "(a*)(b)",                    "b",                success,   3, { "b", "", "b" } },
        { "(a)|(b)",                    "b",                success,   3, { "b", NULL, "b" } },
        { "(a)|(b)",                    "a",                success,   3, { "a", "a", NULL } },
        { "(a)|(b)",                    "c",                success,   0, { NULL } },
        { "((a)(b))?(c)",              "c",                success,   5, { "c", NULL, NULL, NULL, "c" } },
        { "(a)?(b)?(c)",                "c",                success,   4, { "c", NULL, NULL, "c" } },
        { "(a*)",                       "",                 success,   2, { "", "" } },
        { "^$",                         "",                 success,   1, { "" } },
        { "^$",                         "a",                success,   0, { NULL } },
        { "(a|ab)",                     "xab",              success,   2, { "ab", "ab" } },
        { "([[:alpha:]]+)([[:digit:]]+)", "abc123",          success,   3, { "abc123", "abc", "123" } },
    };
    size_t i, n;
    int retcode = 0;

    p = regex_new();
    assert(p != NULL);

    n = sizeof tests / sizeof *tests;
    for (i = 0; i < n; i++) {
        int nfound;

        if (regex_comp(p, tests[i].re) != tests[i].compres) {
            regex_error(p, errbuf, sizeof errbuf);
            fprintf(stderr, "Failed to compile %s. Error: %s\n",
                tests[i].re, errbuf);
            retcode = 77;
            continue;
        }

        // Don't exec if we wanted compilation to fail
        if (tests[i].compres == failure)
            continue;

        nfound = regex_exec(p, tests[i].haystack);
        if (nfound != tests[i].expected) {
            fprintf(stderr, "Searched for \"%s\" in \"%s\". Got %d matches. Expected %d\n",
                tests[i].re, tests[i].haystack, nfound, tests[i].expected);
            retcode = 77;
            continue;
        }

        for (int j = 0; j < nfound; j++) {
            size_t so = 123, eo = 456;
            char buf[1024];
            char buf2[1024];
            const char *expected = tests[i].matches[j];
            status_t result;

            if (expected == NULL) {
                // Both getters must fail without modifying their output.
                errno = 0;
                if (regex_get_match_index(p, j, &so, &eo) != failure ||
                    errno != ENOENT || so != 123 || eo != 456) {
                    fprintf(stderr, "test %zu: expected unmatched index %d\n", i, j);
                    retcode = 77;
                }

                memset(buf, 'x', sizeof buf);
                memset(buf2, 'x', sizeof buf2);
                errno = 0;
                if (regex_get_match(p, j, tests[i].haystack, buf2, sizeof buf2) != failure ||
                    errno != ENOENT || memcmp(buf, buf2, sizeof buf) != 0) {
                    fprintf(stderr, "test %zu: expected unmatched group %d\n", i, j);
                    retcode = 77;
                }
                continue;
            }

            if (!regex_get_match_index(p, j, &so, &eo)) {
                fprintf(stderr, "Failed to retrieve result for test %zu, elem %d\n", i, j);
                retcode = 77;
                continue;
            }

            if (eo < so || eo > strlen(tests[i].haystack) || eo - so >= sizeof buf) {
                fprintf(stderr, "test %zu: invalid offsets for group %d\n", i, j);
                retcode = 77;
                continue;
            }

            memcpy(buf, &tests[i].haystack[so], eo - so);
            buf[eo - so] = '\0';
            if (strcmp(expected, buf) != 0) {
                fprintf(stderr, "test %zu: buf(%d): expected %s, got %s\n",
                    i, j, expected, buf);
                retcode = 77;
            }

            // A larger destination must work too.
            memset(buf2, 'x', sizeof buf2);
            result = regex_get_match(p, j, tests[i].haystack, buf2, sizeof buf2);
            if (result == failure || memcmp(buf, buf2, eo - so + 1) != 0) {
                fprintf(stderr, "test %zu: copy failed for group %d\n", i, j);
                retcode = 77;
            }

            // Exact fit, including the terminating NUL (also for empty matches).
            memset(buf2, 'x', sizeof buf2);
            result = regex_get_match(p, j, tests[i].haystack, buf2, eo - so + 1);
            if (result == failure || memcmp(buf, buf2, eo - so + 1) != 0 ||
                (eo - so + 1 < sizeof buf2 && buf2[eo - so + 1] != 'x')) {
                fprintf(stderr, "test %zu: exact fit failed for group %d\n", i, j);
                retcode = 77;
            }

            // One byte too small: ENOSPC, no writes. Zero size is a precondition.
            if (eo != so) {
                memset(buf, 'x', sizeof buf);
                memset(buf2, 'x', sizeof buf2);
                errno = 0;
                result = regex_get_match(p, j, tests[i].haystack, buf2, eo - so);
                if (result != failure || errno != ENOSPC ||
                    memcmp(buf, buf2, sizeof buf) != 0) {
                    fprintf(stderr, "test %zu: expected ENOSPC for group %d\n", i, j);
                    retcode = 77;
                }
            }
        }
    }

    if (check_group_limit(p) != 0) {
        fprintf(stderr, "Group limit test failed\n");
        retcode = 77;
    }
    if (check_match_state(p) != 0) {
        fprintf(stderr, "Match state test failed\n");
        retcode = 77;
    }

    regex_free(p);
    return retcode;
}

#endif
