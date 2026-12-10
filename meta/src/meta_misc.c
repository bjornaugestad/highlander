/*
 * Copyright (C) 2001-2022 Bjorn Augestad, bjorn.augestad@gmail.com
 * All Rights Reserved. See COPYING for license details
 */

/*
 * File contains misc functions, some to replace non-ansi functions
 * like strcasecmp()
 */

#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <assert.h>
#include <ctype.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>

#include <meta_misc.h>

int find_word(const char *s, size_t wordidx)
{
    const char *str = s;

    assert(s != NULL);

    /* Loop 0..n times to skip words */
    while (wordidx--) {
        /* Skip until one space */
        while (*str != '\0' && *str != ' ')
            str++;

        /* Skip the space(even multiple) */
        while (*str != '\0' && *str == ' ')
            str++;
    }

    /* if index out of range (or empty input string) */
    if (*str == '\0')
        return -1;

    return (int)(str - s);
}

status_t get_word_from_string(const char *src, char *dest,
    size_t destsize, size_t wordidx)
{
    int i;

    assert(src != NULL);
    assert(dest != NULL);
    assert(destsize > 1);

    i = find_word(src, wordidx);

    /* if wordidx out of range */
    if (i == -1)
        return fail(ERANGE);

    /* copy the word */
    src += i;
    return copy_word(src, dest, ' ', destsize);
}

void trim(char *s)
{
    ltrim(s);
    rtrim(s);
}

void ltrim(char *s)
{
    char *org = s;

    while (isspace((unsigned char)*s))
        s++;

    if (org != s)
        memmove(org, s, strlen(s) + 1);
}

void rtrim(char *s)
{
    size_t n = strlen(s);

    while (n-- > 0 && isspace((unsigned char)s[n]))
        s[n] = '\0';
}


status_t copy_word(const char *src, char dest[],
    int separator, size_t destsize)
{
    size_t i = 0;

    assert(src != NULL);
    assert(dest != NULL);
    assert(separator != '\0');
    assert(destsize > 0);

    while (*src != '\0' && *src != separator && i < destsize)
        dest[i++] = *src++;

    if (i == destsize)
        return fail(ENOSPC);

    dest[i] = '\0';
    return success;
}

void remove_trailing_newline(char *s)
{
    size_t i;

    assert(s != NULL);

    i = strlen(s);
    if (i > 0) {
        i--;
        if (s[i] == '\n')
            s[i] = '\0';
    }
}

status_t get_extension(const char *src, char *dest, size_t destsize)
{
    assert(src != NULL);
    assert(dest != NULL);
    assert(destsize > 1);

    const char *dot = strrchr(src, '.');
    if (dot == NULL)
        return failure;

    // Is there a slash in the extension? Happens if src is e.g. /foo.bar/baz
    if (strchr(dot + 1, '/'))
        return failure;

    // skip dot
    dot++;

    // copy extension to dest
    size_t dotlen = strlen(dot);
    if (dotlen + 1 > destsize)
        return fail(ENOSPC);

    memcpy(dest, dot, dotlen + 1); // Include '\0'
    return success;
}


/*
 * This is probably bad, but the need for speed forces us to
 * do it this way. I cannot see any security issues unless the
 * user of Highlander actually wants it to fail, so here we go.
 * Decide the mime type for a file, based on extension.
 */

const char *get_mime_type(const char *filename)
{
    static struct {
        const char *ext;
        const char *mime;
    } map[] = {
        { "css",	"text/css" },
        { "html",	"text/html" },
        { "htm",	"text/html" },
        { "c",		"text/plain" },
        { "cpp",	"text/plain" },
        { "cxx",	"text/plain" },
        { "h",		"text/plain" },
        { "java",	"text/plain" },
        { "txt",	"text/plain" },
        { "xml",	"text/xml" },
        { "rtf",	"text/rtf" },
        { "sgml",	"text/sgml" },

        { "jpeg",	"image/jpeg" },
        { "jpg",	"image/jpeg" },
        { "png",	"image/png" },
        { "tiff",	"image/tiff" },
        { "gif",	"image/gif" },
    };

    size_t i, nelem = sizeof map / sizeof *map;
    char ext[100];

    if (get_extension(filename, ext, sizeof ext)) {
        for (i = 0; i < nelem; i++) {
            if (strcmp(map[i].ext, ext) == 0) {
                return map[i].mime;
            }
        }
    }

    return "application/octet-stream";
}

void fs_lower(char *s)
{
    assert(s != NULL);

    while (*s != '\0') {
        if (isupper((unsigned char)*s))
            *s = (char)tolower((unsigned char)*s);

        s++;
    }
}

status_t get_basename(const char *name, const char *suffix, char *dest, size_t destsize)
{
    const char *s;

    assert(name != NULL);
    assert(dest != NULL);
    assert(destsize > 0);

    // Find and skip last slash, if any
    if ((s = strrchr(name, '/')) != NULL)
        s++;
    else
        s = name;

    // Now we have the full filename
    size_t len = strlen(s);

    // Figure out where to insert the '\0' to remove the suffix
    if (suffix != NULL) {
        size_t slen = strlen(suffix);

        if (slen < len && strcmp(s + len - slen, suffix) == 0)
            len -= slen;
    }

    // Be sure we have room
    if (len >= destsize)
        return fail(ENOSPC);

    memcpy(dest, s, len);
    dest[len] = '\0';

    return success;
}


#ifdef CHECK_MISCFUNC

static void check_trim(void)
{
    size_t i, n;
    char buf[1024];

    static const struct {
        const char *in, *out;
    } tests[] = {
        { "foo", "foo" },
        { "  foo", "foo" },
        { "  foo   ", "foo" },
        { "foo   ", "foo" },
    };

    n = sizeof tests / sizeof *tests;
    for (i = 0; i < n; i++) {
        strcpy(buf, tests[i].in);
        trim(buf);
        if (strcmp(buf, tests[i].out))
            printf("Expected %s, got %s\n", tests[i].out, buf);
    }
}

static void check_ltrim(void)
{
    size_t i, n;
    char buf[1024];

    static const struct {
        const char *in, *out;
    } tests[] = {
        { "foo", "foo" },
        { " foo", "foo" },
        { "  foo", "foo" },
        { "\t\tfoo", "foo" },
        { "foo\t ", "foo\t " },
    };

    n = sizeof tests / sizeof *tests;
    for (i = 0; i < n; i++) {
        strcpy(buf, tests[i].in);
        ltrim(buf);
        if (strcmp(buf, tests[i].out))
            printf("%s:%d:error:Expected %s, got %s\n", __FILE__, __LINE__, tests[i].out, buf);
    }
}

static void check_rtrim(void)
{
    size_t i, n;
    char buf[1024];

    static const struct {
        const char *in, *out;
    } tests[] = {
        { "", "" },
        { "	", "" },
        { "foo", "foo" },
        { "foo ", "foo" },
        { "foo 	 ", "foo" },
        { " foo", " foo" },
        { "foo", "foo" },
        { "foo", "foo" },
    };

    n = sizeof tests / sizeof *tests;
    for (i = 0; i < n; i++) {
        strcpy(buf, tests[i].in);
        rtrim(buf);
        if (strcmp(buf, tests[i].out))
            printf("Expected %s, got %s\n", tests[i].out, buf);
    }
}

static void check_get_basename(void)
{
    char buf[1024];
    size_t i, n;
    static const struct {
        const char *in, *suffix, *out;
    } tests[] = {
        { "", ".c", "" },
        { "foo", ".c", "foo" },
        { "foo.c", ".c", "foo" },
        { "foo.cc", ".c", "foo.cc" },
    };

    n = sizeof tests / sizeof *tests;
    for (i = 0; i < n; i++) {
        get_basename(tests[i].in, tests[i].suffix, buf, sizeof buf);
        if (strcmp(buf, tests[i].out))
            printf("Expected %s, got %s\n", tests[i].out, buf);
    }
}

static void check_find_word(void)
{
    size_t i, n;
    static const struct {
        const char *in; size_t index; int result;
    } tests[] = {
        { " foo bar", 0, 0},
    };

    n = sizeof tests / sizeof *tests;
    for (i = 0; i < n; i++) {
        int idx = find_word(tests[i].in, tests[i].index);
        if (idx != tests[i].result)
            printf("%s:%d:Expected %d, got %d\n", 
                __FILE__, __LINE__, tests[i].result, idx);
    }
}

int main(void)
{
    check_trim();
    check_ltrim();
    check_rtrim();
    check_find_word();
    check_get_basename();
    return 0;
}
#endif
