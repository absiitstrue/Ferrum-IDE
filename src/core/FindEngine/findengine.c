#define _GNU_SOURCE

#include "findengine.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static char *fe_strdup(const char *s) {
    if (!s) {
        s = "";
    }
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (!p) {
        return NULL;
    }
    memcpy(p, s, n + 1);
    return p;
}

static void fe_set_str(char **dst, const char *src) {
    if (!dst) {
        return;
    }
    free(*dst);
    *dst = fe_strdup(src);
}

static char *fe_strndup(const char *s, size_t len) {
    char *p = (char *)malloc(len + 1);
    if (!p) {
        return NULL;
    }
    if (len > 0 && s) {
        memcpy(p, s, len);
    }
    p[len] = '\0';
    return p;
}

static int fe_str_empty(const char *s) {
    return !s || s[0] == '\0';
}

static int fe_str_contains_char(const char *s, char ch) {
    return s && strchr(s, ch) != NULL;
}

static int fe_starts_with_ci(const char *s, const char *prefix) {
    if (!s || !prefix) {
        return 0;
    }
    size_t plen = strlen(prefix);
    return strncasecmp(s, prefix, plen) == 0;
}

static int fe_equals_ci(const char *a, const char *b) {
    if (!a || !b) {
        return 0;
    }
    return strcasecmp(a, b) == 0;
}

static void fe_replace_backslashes(char *s) {
    if (!s) {
        return;
    }
    for (char *p = s; *p; ++p) {
        if (*p == '\\') {
            *p = '/';
        }
    }
}

static char *fe_trim_copy(const char *s) {
    if (!s) {
        return fe_strdup("");
    }
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        --len;
    }
    return fe_strndup(s, len);
}

static const char *searchTr(const char *sourceText) {
    return sourceText ? sourceText : "";
}

static char *normalizedPath(const char *path) {
    char resolved[PATH_MAX];
    char *base = NULL;
    if (path && path[0] != '\0' && realpath(path, resolved) != NULL) {
        base = fe_strdup(resolved);
    } else if (path && path[0] == '/') {
        base = fe_strdup(path);
    } else {
        char cwd[PATH_MAX];
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            size_t c_len = strlen(cwd);
            size_t p_len = path ? strlen(path) : 0;
            base = (char *)malloc(c_len + 1 + p_len + 1);
            if (base) {
                memcpy(base, cwd, c_len);
                base[c_len] = '/';
                if (p_len > 0) {
                    memcpy(base + c_len + 1, path, p_len);
                }
                base[c_len + 1 + p_len] = '\0';
            }
        } else {
            base = fe_strdup(path);
        }
    }

    if (!base) {
        return fe_strdup("");
    }

    fe_replace_backslashes(base);

    /* Collapse duplicate slashes and resolve . / .. components */
    size_t len = strlen(base);
    char *cleaned = (char *)malloc(len + 2);
    if (!cleaned) {
        return base;
    }

    int is_abs = (base[0] == '/');
    size_t seg_count = 0;
    char **segs = (char **)malloc((len + 1) * sizeof(char *));
    if (!segs) {
        free(cleaned);
        return base;
    }

    const char *p = base;
    while (*p) {
        while (*p == '/') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        const char *q = p;
        while (*q && *q != '/') {
            ++q;
        }
        size_t slen = (size_t)(q - p);
        if (slen == 1 && p[0] == '.') {
            /* skip */
        } else if (slen == 2 && p[0] == '.' && p[1] == '.') {
            if (seg_count > 0 && strcmp(segs[seg_count - 1], "..") != 0) {
                free(segs[--seg_count]);
            } else if (!is_abs) {
                segs[seg_count++] = fe_strndup(p, slen);
            }
        } else {
            segs[seg_count++] = fe_strndup(p, slen);
        }
        p = q;
    }

    size_t pos = 0;
    if (is_abs) {
        cleaned[pos++] = '/';
    }
    for (size_t i = 0; i < seg_count; ++i) {
        if (i > 0) {
            cleaned[pos++] = '/';
        }
        size_t sl = strlen(segs[i]);
        memcpy(cleaned + pos, segs[i], sl);
        pos += sl;
        free(segs[i]);
    }
    free(segs);
    free(base);

    if (pos == 0) {
        cleaned[pos++] = '.';
    }
    cleaned[pos] = '\0';
    return cleaned;
}

static char *relativePathFromRoot(const char *root, const char *path) {
    if (!root || !path) {
        return fe_strdup(path ? path : "");
    }
    size_t rlen = strlen(root);
    if (rlen == 1 && root[0] == '/') {
        if (path[0] == '/') {
            return fe_strdup(path + 1);
        }
        return fe_strdup(path);
    }
    if (strncmp(path, root, rlen) == 0 && path[rlen] == '/') {
        return fe_strdup(path + rlen + 1);
    }
    if (strcmp(path, root) == 0) {
        return fe_strdup(".");
    }
    return fe_strdup(path);
}

static const char *baseNameOfPath(const char *path) {
    if (!path) {
        return "";
    }
    const char *slash = strrchr(path, '/');
    return slash ? (slash + 1) : path;
}

static void fe_strlist_init(FeStrList *list) {
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static void fe_strlist_free(FeStrList *list) {
    if (!list) {
        return;
    }
    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static int fe_strlist_push(FeStrList *list, const char *s) {
    if (!list || !s) {
        return 0;
    }
    if (list->count == list->cap) {
        size_t new_cap = list->cap ? list->cap * 2 : 8;
        char **p = (char **)realloc(list->items, new_cap * sizeof(char *));
        if (!p) {
            return 0;
        }
        list->items = p;
        list->cap = new_cap;
    }
    list->items[list->count] = fe_strdup(s);
    if (!list->items[list->count]) {
        return 0;
    }
    list->count++;
    return 1;
}

static int fe_strlist_contains_ci(const FeStrList *list, const char *s) {
    if (!list || !s) {
        return 0;
    }
    for (size_t i = 0; i < list->count; ++i) {
        if (fe_equals_ci(list->items[i], s)) {
            return 1;
        }
    }
    return 0;
}

static void splitPatterns(const char *value, FeStrList *out) {
    fe_strlist_init(out);
    if (fe_str_empty(value)) {
        return;
    }

    const char *p = value;
    while (*p) {
        while (*p == ';' || *p == ',') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        const char *q = p;
        while (*q && *q != ';' && *q != ',') {
            ++q;
        }
        char *raw = fe_strndup(p, (size_t)(q - p));
        if (raw) {
            char *trimmed = fe_trim_copy(raw);
            free(raw);
            if (trimmed) {
                fe_replace_backslashes(trimmed);
                if (trimmed[0] != '\0') {
                    fe_strlist_push(out, trimmed);
                }
                free(trimmed);
            }
        }
        p = q;
    }
}

static int globMatches(const char *pattern, const char *relativePath, const char *fileName) {
    if (fe_str_empty(pattern)) {
        return 0;
    }
    const char *target = fe_str_contains_char(pattern, '/') ? relativePath : fileName;
    if (!target) {
        return 0;
    }
    return fnmatch(pattern, target, FNM_CASEFOLD) == 0;
}

static int matchesAnyPattern(const FeStrList *patterns, const char *relativePath, const char *fileName) {
    if (!patterns) {
        return 0;
    }
    for (size_t i = 0; i < patterns->count; ++i) {
        if (globMatches(patterns->items[i], relativePath, fileName)) {
            return 1;
        }
    }
    return 0;
}

static int shouldIncludeFile(const char *relativePath, const SearchOptions *options) {
    const char *fileName = baseNameOfPath(relativePath);

    FeStrList includePatterns;
    splitPatterns(options->includePattern, &includePatterns);
    if (includePatterns.count > 0 && !matchesAnyPattern(&includePatterns, relativePath, fileName)) {
        fe_strlist_free(&includePatterns);
        return 0;
    }
    fe_strlist_free(&includePatterns);

    FeStrList excludePatterns;
    fe_strlist_init(&excludePatterns);
    for (size_t i = 0; i < options->excludedPatterns.count; ++i) {
        fe_strlist_push(&excludePatterns, options->excludedPatterns.items[i]);
    }
    FeStrList extraExcludes;
    splitPatterns(options->excludePattern, &extraExcludes);
    for (size_t i = 0; i < extraExcludes.count; ++i) {
        fe_strlist_push(&excludePatterns, extraExcludes.items[i]);
    }
    fe_strlist_free(&extraExcludes);

    int matched = matchesAnyPattern(&excludePatterns, relativePath, fileName);
    fe_strlist_free(&excludePatterns);
    return !matched;
}

static int shouldSkipDirectory(const char *relativePath, const char *directoryName, const SearchOptions *options) {
    static const char *const builtInExclusions[] = {
        ".git", ".svn", ".hg", "node_modules", ".idea", ".vs"
    };
    size_t builtInCount = sizeof(builtInExclusions) / sizeof(builtInExclusions[0]);
    for (size_t i = 0; i < builtInCount; ++i) {
        if (fe_equals_ci(builtInExclusions[i], directoryName)) {
            return 1;
        }
    }

    FeStrList patterns;
    fe_strlist_init(&patterns);
    for (size_t i = 0; i < options->excludedPatterns.count; ++i) {
        fe_strlist_push(&patterns, options->excludedPatterns.items[i]);
    }
    FeStrList extraExcludes;
    splitPatterns(options->excludePattern, &extraExcludes);
    for (size_t i = 0; i < extraExcludes.count; ++i) {
        fe_strlist_push(&patterns, extraExcludes.items[i]);
    }
    fe_strlist_free(&extraExcludes);

    int matched = matchesAnyPattern(&patterns, relativePath, directoryName);
    fe_strlist_free(&patterns);
    return matched;
}

static int isWordCharByte(unsigned char c) {
    return isalnum(c) || c == '_';
}

static const char *findSubstring(const char *haystack, size_t haystack_len,
                                 const char *needle, size_t needle_len,
                                 size_t from_pos, int case_sensitive) {
    if (!haystack || !needle || needle_len == 0 || from_pos + needle_len > haystack_len) {
        return NULL;
    }
    for (size_t i = from_pos; i + needle_len <= haystack_len; ++i) {
        int eq = case_sensitive
            ? (memcmp(haystack + i, needle, needle_len) == 0)
            : (strncasecmp(haystack + i, needle, needle_len) == 0);
        if (eq) {
            return haystack + i;
        }
    }
    return NULL;
}

static int compileExpression(const SearchOptions *options, FeExpression *expr, char **error) {
    memset(expr, 0, sizeof(*expr));
    if (!options || fe_str_empty(options->query)) {
        return 0;
    }

    if (options->regularExpression) {
        int cflags = REG_EXTENDED;
        if (!options->caseSensitive) {
            cflags |= REG_ICASE;
        }
        if (options->wholeWord) {
            size_t qlen = strlen(options->query);
            char *wrapped = (char *)malloc(qlen + 16);
            if (!wrapped) {
                return 0;
            }
            snprintf(wrapped, qlen + 16, "(^|[^[:alnum:]_])(%s)([^[:alnum:]_]|$)", options->query);
            int rc = regcomp(&expr->regex, wrapped, cflags);
            free(wrapped);
            if (rc != 0) {
                char errbuf[256];
                regerror(rc, &expr->regex, errbuf, sizeof(errbuf));
                if (error) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), searchTr("Invalid regular expression: %s"), errbuf);
                    fe_set_str(error, msg);
                }
                return 0;
            }
            expr->isRegex = 1;
            expr->wholeWordWrapped = 1;
            expr->valid = 1;
            return 1;
        } else {
            int rc = regcomp(&expr->regex, options->query, cflags);
            if (rc != 0) {
                char errbuf[256];
                regerror(rc, &expr->regex, errbuf, sizeof(errbuf));
                if (error) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), searchTr("Invalid regular expression: %s"), errbuf);
                    fe_set_str(error, msg);
                }
                return 0;
            }
            expr->isRegex = 1;
            expr->wholeWordWrapped = 0;
            expr->valid = 1;
            return 1;
        }
    }

    expr->literal = fe_strdup(options->query);
    if (!expr->literal) {
        return 0;
    }
    expr->literalLen = strlen(expr->literal);
    expr->isRegex = 0;
    expr->wholeWordWrapped = 0;
    expr->valid = 1;
    return 1;
}

static void freeExpression(FeExpression *expr) {
    if (!expr) {
        return;
    }
    if (expr->valid && expr->isRegex) {
        regfree(&expr->regex);
    }
    free(expr->literal);
    memset(expr, 0, sizeof(*expr));
}

static int matchAtPosition(const FeExpression *expr, const SearchOptions *options,
                           const char *text, size_t text_len, size_t start_pos,
                           size_t *out_start, size_t *out_len) {
    if (!expr || !expr->valid || !text || start_pos > text_len) {
        return 0;
    }

    if (expr->isRegex) {
        regmatch_t pmatch[2];
        int eflags = (start_pos > 0) ? REG_NOTBOL : 0;
        int rc = regexec(&expr->regex, text + start_pos, 2, pmatch, eflags);
        if (rc != 0 || pmatch[0].rm_so < 0) {
            return 0;
        }
        size_t match_abs_start = start_pos + (size_t)pmatch[0].rm_so;
        size_t match_abs_end = start_pos + (size_t)pmatch[0].rm_eo;

        if (expr->wholeWordWrapped && pmatch[1].rm_so >= 0 && pmatch[1].rm_eo >= 0) {
            match_abs_start = start_pos + (size_t)pmatch[1].rm_so;
            match_abs_end = start_pos + (size_t)pmatch[1].rm_eo;
        }

        if (match_abs_end < match_abs_start) {
            return 0;
        }
        *out_start = match_abs_start;
        *out_len = match_abs_end - match_abs_start;
        return 1;
    }

    size_t pos = start_pos;
    while (pos + expr->literalLen <= text_len) {
        const char *found = findSubstring(text, text_len, expr->literal, expr->literalLen,
                                          pos, options->caseSensitive);
        if (!found) {
            return 0;
        }
        size_t m_start = (size_t)(found - text);
        size_t m_len = expr->literalLen;

        if (options->wholeWord) {
            int left_ok = (m_start == 0) || !isWordCharByte((unsigned char)text[m_start - 1]);
            int right_ok = (m_start + m_len >= text_len) || !isWordCharByte((unsigned char)text[m_start + m_len]);
            if (!left_ok || !right_ok) {
                pos = m_start + 1;
                continue;
            }
        }

        *out_start = m_start;
        *out_len = m_len;
        return 1;
    }

    return 0;
}

static char *decodedUtf8(const char *contents, size_t size, int *ok) {
    if (ok) {
        *ok = 0;
    }
    if (!contents && size > 0) {
        return NULL;
    }

    size_t scan_len = size < 8192 ? size : 8192;
    for (size_t i = 0; i < scan_len; ++i) {
        if (contents[i] == '\0') {
            return NULL;
        }
    }

    const unsigned char *u = (const unsigned char *)contents;
    size_t i = 0;
    while (i < size) {
        unsigned char c = u[i];
        if (c < 0x80) {
            ++i;
        } else if ((c & 0xE0) == 0xC0) {
            if (i + 1 >= size || (u[i + 1] & 0xC0) != 0x80 || c < 0xC2) {
                return NULL;
            }
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            if (i + 2 >= size || (u[i + 1] & 0xC0) != 0x80 || (u[i + 2] & 0xC0) != 0x80) {
                return NULL;
            }
            if (c == 0xE0 && u[i + 1] < 0xA0) {
                return NULL;
            }
            if (c == 0xED && u[i + 1] >= 0xA0) {
                return NULL;
            }
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            if (i + 3 >= size || (u[i + 1] & 0xC0) != 0x80 ||
                (u[i + 2] & 0xC0) != 0x80 || (u[i + 3] & 0xC0) != 0x80) {
                return NULL;
            }
            if (c == 0xF0 && u[i + 1] < 0x90) {
                return NULL;
            }
            if (c == 0xF4 && u[i + 1] > 0x8F) {
                return NULL;
            }
            if (c > 0xF4) {
                return NULL;
            }
            i += 4;
        } else {
            return NULL;
        }
    }

    char *copy = fe_strndup(contents ? contents : "", size);
    if (!copy) {
        return NULL;
    }
    if (ok) {
        *ok = 1;
    }
    return copy;
}

static size_t *lineStarts(const char *text, size_t text_len, size_t *out_count) {
    size_t newlines = 0;
    for (size_t i = 0; i < text_len; ++i) {
        if (text[i] == '\n') {
            ++newlines;
        }
    }
    size_t count = newlines + 1;
    size_t *starts = (size_t *)malloc(count * sizeof(size_t));
    if (!starts) {
        *out_count = 0;
        return NULL;
    }

    size_t idx = 0;
    starts[idx++] = 0;
    for (size_t i = 0; i < text_len; ++i) {
        if (text[i] == '\n') {
            starts[idx++] = i + 1;
        }
    }
    *out_count = idx;
    return starts;
}

static char *replacementForMatch(const char *text, size_t match_start, size_t match_len,
                                 const char *replacement) {
    if (!replacement) {
        return fe_strdup("");
    }

    size_t rlen = strlen(replacement);
    size_t cap = rlen * 2 + 16;
    char *res = (char *)malloc(cap);
    if (!res) {
        return NULL;
    }
    size_t out_len = 0;

    for (size_t index = 0; index < rlen; ++index) {
        if (replacement[index] != '\\' || index + 1 >= rlen) {
            if (out_len + 2 > cap) {
                cap *= 2;
                char *p = (char *)realloc(res, cap);
                if (!p) {
                    free(res);
                    return NULL;
                }
                res = p;
            }
            res[out_len++] = replacement[index];
            continue;
        }

        char next = replacement[index + 1];
        if (next == '\\') {
            if (out_len + 2 > cap) {
                cap *= 2;
                char *p = (char *)realloc(res, cap);
                if (!p) {
                    free(res);
                    return NULL;
                }
                res = p;
            }
            res[out_len++] = '\\';
            ++index;
            continue;
        }
        if (next == 'n') {
            if (out_len + 2 > cap) {
                cap *= 2;
                char *p = (char *)realloc(res, cap);
                if (!p) {
                    free(res);
                    return NULL;
                }
                res = p;
            }
            res[out_len++] = '\n';
            ++index;
            continue;
        }
        if (next == 't') {
            if (out_len + 2 > cap) {
                cap *= 2;
                char *p = (char *)realloc(res, cap);
                if (!p) {
                    free(res);
                    return NULL;
                }
                res = p;
            }
            res[out_len++] = '\t';
            ++index;
            continue;
        }
        if (isdigit((unsigned char)next)) {
            size_t end = index + 1;
            while (end < rlen && isdigit((unsigned char)replacement[end]) && (end - index) <= 2) {
                ++end;
            }
            char numbuf[4];
            size_t nlen = end - (index + 1);
            memcpy(numbuf, replacement + index + 1, nlen);
            numbuf[nlen] = '\0';
            int capture = atoi(numbuf);
            if (capture == 0 && text && match_start + match_len <= strlen(text)) {
                if (out_len + match_len + 1 > cap) {
                    cap = out_len + match_len + 32;
                    char *p = (char *)realloc(res, cap);
                    if (!p) {
                        free(res);
                        return NULL;
                    }
                    res = p;
                }
                memcpy(res + out_len, text + match_start, match_len);
                out_len += match_len;
            }
            index = end - 1;
            continue;
        }

        if (out_len + 2 > cap) {
            cap *= 2;
            char *p = (char *)realloc(res, cap);
            if (!p) {
                free(res);
                return NULL;
            }
            res = p;
        }
        res[out_len++] = next;
        ++index;
    }

    res[out_len] = '\0';
    return res;
}

static void fe_report_add_match(SearchReport *report, SearchMatch m) {
    if (report->matchesCount == report->matchesCap) {
        size_t new_cap = report->matchesCap ? report->matchesCap * 2 : 32;
        SearchMatch *p = (SearchMatch *)realloc(report->matches, new_cap * sizeof(SearchMatch));
        if (!p) {
            return;
        }
        report->matches = p;
        report->matchesCap = new_cap;
    }
    report->matches[report->matchesCount++] = m;
}

static void appendMatches(const SearchDocument *document,
                          const SearchOptions *options,
                          const FeExpression *expression,
                          SearchReport *report) {
    int validUtf8 = 0;
    char *text = decodedUtf8(document->contents, document->contentsSize, &validUtf8);
    if (!validUtf8 || !text) {
        free(text);
        report->filesSkipped++;
        return;
    }

    report->filesSearched++;
    size_t text_len = strlen(text);
    size_t starts_count = 0;
    size_t *starts = lineStarts(text, text_len, &starts_count);
    if (!starts) {
        free(text);
        return;
    }

    size_t search_pos = 0;
    while (search_pos <= text_len) {
        size_t m_start = 0;
        size_t m_len = 0;
        if (!matchAtPosition(expression, options, text, text_len, search_pos, &m_start, &m_len)) {
            break;
        }

        if (m_len == 0) {
            fe_set_str(&report->error, searchTr("The expression must not match empty text."));
            break;
        }

        size_t lineIndex = 0;
        for (size_t i = 0; i < starts_count; ++i) {
            if (starts[i] <= m_start) {
                lineIndex = i;
            } else {
                break;
            }
        }

        size_t start = starts[lineIndex];
        size_t end = start;
        while (end < text_len && text[end] != '\n') {
            ++end;
        }

        char *raw_line = fe_strndup(text + start, end - start);
        if (raw_line) {
            size_t rlen = strlen(raw_line);
            if (rlen > 0 && raw_line[rlen - 1] == '\r') {
                raw_line[--rlen] = '\0';
            }
        }
        char *preview = fe_trim_copy(raw_line ? raw_line : "");
        free(raw_line);

        SearchMatch result;
        memset(&result, 0, sizeof(result));
        result.filePath = fe_strdup(document->filePath);
        result.line = (int)lineIndex + 1;
        result.column = (int)(m_start - start);
        result.length = (int)m_len;
        result.textOffset = (int)m_start;
        result.preview = preview;
        result.replacementText = options->regularExpression
            ? replacementForMatch(text, m_start, m_len, options->replacement)
            : fe_strdup(options->replacement);

        fe_report_add_match(report, result);

        if (options->maximumResults > 0 && (int)report->matchesCount >= options->maximumResults) {
            report->truncated = 1;
            break;
        }

        if (m_start + m_len <= search_pos) {
            search_pos = m_start + 1;
        } else {
            search_pos = m_start + m_len;
        }
    }

    free(starts);
    free(text);
}

static char *readFileBytes(const char *path, size_t *out_size) {
    if (out_size) {
        *out_size = 0;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)sz, f);
    buf[n] = '\0';
    fclose(f);

    if (out_size) {
        *out_size = n;
    }
    return buf;
}

typedef struct {
    char *path;
    int isDir;
} FeDirEntry;

static int fe_cmp_entry(const void *a, const void *b) {
    const FeDirEntry *ea = (const FeDirEntry *)a;
    const FeDirEntry *eb = (const FeDirEntry *)b;
    if (ea->isDir != eb->isDir) {
        return eb->isDir - ea->isDir; /* DirsFirst */
    }
    return strcmp(ea->path, eb->path);
}

SearchReport find_engine_search_documents(const SearchDocument *documents,
                                          size_t documentsCount,
                                          const SearchOptions *options) {
    SearchReport report;
    memset(&report, 0, sizeof(report));
    if (!options || fe_str_empty(options->query)) {
        return report;
    }

    FeExpression expression;
    if (!compileExpression(options, &expression, &report.error)) {
        return report;
    }

    for (size_t i = 0; i < documentsCount; ++i) {
        appendMatches(&documents[i], options, &expression, &report);
        if (!fe_str_empty(report.error) || report.truncated) {
            break;
        }
    }

    freeExpression(&expression);
    return report;
}

SearchReport find_engine_search_project(const char *projectPath,
                                        const SearchDocument *openDocuments,
                                        size_t openDocumentsCount,
                                        const SearchOptions *options) {
    SearchReport report;
    memset(&report, 0, sizeof(report));
    if (!options || fe_str_empty(options->query)) {
        return report;
    }

    FeExpression expression;
    if (!compileExpression(options, &expression, &report.error)) {
        return report;
    }

    char *root = normalizedPath(projectPath);
    size_t root_len = strlen(root);
    char *root_slash = (char *)malloc(root_len + 2);
    if (root_slash) {
        memcpy(root_slash, root, root_len);
        root_slash[root_len] = '/';
        root_slash[root_len + 1] = '\0';
    }

    FeStrList searchedPaths;
    fe_strlist_init(&searchedPaths);

    for (size_t i = 0; i < openDocumentsCount; ++i) {
        char *path = normalizedPath(openDocuments[i].filePath);
        int inside = fe_equals_ci(path, root) || (root_slash && fe_starts_with_ci(path, root_slash));
        if (!inside) {
            free(path);
            continue;
        }

        char *rel = relativePathFromRoot(root, path);
        fe_replace_backslashes(rel);
        if (!shouldIncludeFile(rel, options)) {
            free(rel);
            free(path);
            continue;
        }

        SearchDocument norm_doc = openDocuments[i];
        norm_doc.filePath = path;
        appendMatches(&norm_doc, options, &expression, &report);
        fe_strlist_push(&searchedPaths, path);

        free(rel);
        free(path);

        if (!fe_str_empty(report.error) || report.truncated) {
            fe_strlist_free(&searchedPaths);
            free(root_slash);
            free(root);
            freeExpression(&expression);
            return report;
        }
    }

    FeStrList dirs;
    fe_strlist_init(&dirs);
    fe_strlist_push(&dirs, root);

    while (dirs.count > 0) {
        char *directoryPath = dirs.items[dirs.count - 1];
        dirs.count--;

        DIR *dir = opendir(directoryPath);
        if (!dir) {
            free(directoryPath);
            continue;
        }

        FeDirEntry *entries = NULL;
        size_t e_count = 0;
        size_t e_cap = 0;

        struct dirent *de;
        while ((de = readdir(dir)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
                continue;
            }

            size_t dlen = strlen(directoryPath);
            size_t nlen = strlen(de->d_name);
            char *full = (char *)malloc(dlen + 1 + nlen + 1);
            if (!full) {
                continue;
            }
            memcpy(full, directoryPath, dlen);
            full[dlen] = '/';
            memcpy(full + dlen + 1, de->d_name, nlen + 1);

            struct stat l_st;
            int is_symlink = (lstat(full, &l_st) == 0 && S_ISLNK(l_st.st_mode)) ? 1 : 0;

            struct stat st;
            int stat_ok = (stat(full, &st) == 0);
            int is_dir = (stat_ok && S_ISDIR(st.st_mode)) ? 1 : 0;
            int is_file = (stat_ok && S_ISREG(st.st_mode)) ? 1 : 0;

            char *norm_full = normalizedPath(full);
            free(full);

            if (is_dir) {
                if (is_symlink) {
                    free(norm_full);
                    continue;
                }
                if (e_count == e_cap) {
                    size_t nc = e_cap ? e_cap * 2 : 16;
                    FeDirEntry *p = (FeDirEntry *)realloc(entries, nc * sizeof(FeDirEntry));
                    if (!p) {
                        free(norm_full);
                        continue;
                    }
                    entries = p;
                    e_cap = nc;
                }
                entries[e_count].path = norm_full;
                entries[e_count].isDir = 1;
                e_count++;
            } else if (is_file) {
                if (e_count == e_cap) {
                    size_t nc = e_cap ? e_cap * 2 : 16;
                    FeDirEntry *p = (FeDirEntry *)realloc(entries, nc * sizeof(FeDirEntry));
                    if (!p) {
                        free(norm_full);
                        continue;
                    }
                    entries = p;
                    e_cap = nc;
                }
                entries[e_count].path = norm_full;
                entries[e_count].isDir = 0;
                e_count++;
            } else {
                free(norm_full);
            }
        }
        closedir(dir);

        if (e_count > 1) {
            qsort(entries, e_count, sizeof(FeDirEntry), fe_cmp_entry);
        }

        for (size_t i = 0; i < e_count; ++i) {
            const char *path = entries[i].path;
            char *rel = relativePathFromRoot(root, path);
            fe_replace_backslashes(rel);
            const char *fname = baseNameOfPath(path);

            if (entries[i].isDir) {
                if (!shouldSkipDirectory(rel, fname, options)) {
                    fe_strlist_push(&dirs, path);
                }
                free(rel);
                free(entries[i].path);
                continue;
            }

            if (fe_strlist_contains_ci(&searchedPaths, path) || !shouldIncludeFile(rel, options)) {
                free(rel);
                free(entries[i].path);
                continue;
            }

            struct stat fst;
            if (stat(path, &fst) == 0 && options->maximumFileSize > 0 && fst.st_size > options->maximumFileSize) {
                report.filesSkipped++;
                free(rel);
                free(entries[i].path);
                continue;
            }

            size_t fsize = 0;
            char *fbuf = readFileBytes(path, &fsize);
            if (!fbuf) {
                report.filesSkipped++;
                free(rel);
                free(entries[i].path);
                continue;
            }

            SearchDocument disk_doc;
            disk_doc.filePath = (char *)path;
            disk_doc.contents = fbuf;
            disk_doc.contentsSize = fsize;
            appendMatches(&disk_doc, options, &expression, &report);

            free(fbuf);
            free(rel);
            free(entries[i].path);

            if (!fe_str_empty(report.error) || report.truncated) {
                for (size_t j = i + 1; j < e_count; ++j) {
                    free(entries[j].path);
                }
                free(entries);
                fe_strlist_free(&dirs);
                fe_strlist_free(&searchedPaths);
                free(root_slash);
                free(root);
                freeExpression(&expression);
                return report;
            }
        }

        free(entries);
        free(directoryPath);
    }

    fe_strlist_free(&dirs);
    fe_strlist_free(&searchedPaths);
    free(root_slash);
    free(root);
    freeExpression(&expression);
    return report;
}

ReplacementResult find_engine_replace_all(const char *contents, size_t contentsSize,
                                          const SearchOptions *options) {
    ReplacementResult result;
    memset(&result, 0, sizeof(result));

    int validUtf8 = 0;
    char *text = decodedUtf8(contents, contentsSize, &validUtf8);
    if (!validUtf8 || !text) {
        free(text);
        fe_set_str(&result.error, searchTr("The file is not valid UTF-8 text."));
        return result;
    }

    char *exprError = NULL;
    FeExpression expression;
    if (!compileExpression(options, &expression, &exprError)) {
        result.error = exprError;
        free(text);
        return result;
    }

    typedef struct {
        size_t start;
        size_t len;
    } MatchSpan;

    MatchSpan *spans = NULL;
    size_t span_count = 0;
    size_t span_cap = 0;

    size_t text_len = strlen(text);
    size_t pos = 0;
    while (pos <= text_len) {
        size_t m_start = 0;
        size_t m_len = 0;
        if (!matchAtPosition(&expression, options, text, text_len, pos, &m_start, &m_len)) {
            break;
        }
        if (m_len == 0) {
            fe_set_str(&result.error, searchTr("The expression must not match empty text."));
            free(spans);
            freeExpression(&expression);
            free(text);
            return result;
        }

        if (span_count == span_cap) {
            size_t nc = span_cap ? span_cap * 2 : 16;
            MatchSpan *p = (MatchSpan *)realloc(spans, nc * sizeof(MatchSpan));
            if (!p) {
                break;
            }
            spans = p;
            span_cap = nc;
        }
        spans[span_count].start = m_start;
        spans[span_count].len = m_len;
        span_count++;

        if (m_start + m_len <= pos) {
            pos = m_start + 1;
        } else {
            pos = m_start + m_len;
        }
    }

    char *cur = text;
    size_t cur_len = text_len;

    for (size_t i = span_count; i > 0; --i) {
        MatchSpan sp = spans[i - 1];
        char *rep = options->regularExpression
            ? replacementForMatch(cur, sp.start, sp.len, options->replacement)
            : fe_strdup(options->replacement);
        size_t rep_len = rep ? strlen(rep) : 0;

        size_t next_len = cur_len - sp.len + rep_len;
        char *next_buf = (char *)malloc(next_len + 1);
        if (!next_buf) {
            free(rep);
            break;
        }

        memcpy(next_buf, cur, sp.start);
        if (rep_len > 0 && rep) {
            memcpy(next_buf + sp.start, rep, rep_len);
        }
        memcpy(next_buf + sp.start + rep_len, cur + sp.start + sp.len, cur_len - (sp.start + sp.len));
        next_buf[next_len] = '\0';

        free(rep);
        free(cur);
        cur = next_buf;
        cur_len = next_len;
    }

    free(spans);
    freeExpression(&expression);

    result.replacements = (int)span_count;
    result.contents = cur;
    result.contentsSize = cur_len;
    return result;
}

ReplacementResult find_engine_replace_match(const char *contents, size_t contentsSize,
                                            const SearchMatch *match,
                                            const SearchOptions *options) {
    ReplacementResult result;
    memset(&result, 0, sizeof(result));

    int validUtf8 = 0;
    char *text = decodedUtf8(contents, contentsSize, &validUtf8);
    if (!validUtf8 || !text) {
        free(text);
        fe_set_str(&result.error, searchTr("The file is not valid UTF-8 text."));
        return result;
    }

    char *exprError = NULL;
    FeExpression expression;
    if (!compileExpression(options, &expression, &exprError)) {
        result.error = exprError;
        free(text);
        return result;
    }

    size_t text_len = strlen(text);
    size_t start_pos = (match && match->textOffset >= 0 && (size_t)match->textOffset <= text_len)
        ? (size_t)match->textOffset
        : 0;

    size_t m_start = 0;
    size_t m_len = 0;
    if (!match || !matchAtPosition(&expression, options, text, text_len, start_pos, &m_start, &m_len) ||
        (int)m_start != match->textOffset || (int)m_len != match->length) {
        fe_set_str(&result.error, searchTr("The result changed. Search again before replacing it."));
        freeExpression(&expression);
        free(text);
        return result;
    }

    char *rep = options->regularExpression
        ? replacementForMatch(text, m_start, m_len, options->replacement)
        : fe_strdup(options->replacement);
    size_t rep_len = rep ? strlen(rep) : 0;

    size_t next_len = text_len - m_len + rep_len;
    char *next_buf = (char *)malloc(next_len + 1);
    if (next_buf) {
        memcpy(next_buf, text, m_start);
        if (rep_len > 0 && rep) {
            memcpy(next_buf + m_start, rep, rep_len);
        }
        memcpy(next_buf + m_start + rep_len, text + m_start + m_len, text_len - (m_start + m_len));
        next_buf[next_len] = '\0';
    }

    free(rep);
    freeExpression(&expression);
    free(text);

    result.contents = next_buf;
    result.contentsSize = next_buf ? next_len : 0;
    result.replacements = next_buf ? 1 : 0;
    return result;
}

void find_engine_free_report(SearchReport *report) {
    if (!report) {
        return;
    }
    for (size_t i = 0; i < report->matchesCount; ++i) {
        free(report->matches[i].filePath);
        free(report->matches[i].preview);
        free(report->matches[i].replacementText);
    }
    free(report->matches);
    free(report->error);
    memset(report, 0, sizeof(*report));
}

void find_engine_free_replacement(ReplacementResult *result) {
    if (!result) {
        return;
    }
    free(result->contents);
    free(result->error);
    memset(result, 0, sizeof(*result));
}
