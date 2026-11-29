#define _POSIX_C_SOURCE 200809L

#include "updatechecker.h"

#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static char *crem_strdup(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    char *out = malloc(len + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, s, len + 1);
    return out;
}

void CremUpdateChecker_init(CremUpdateChecker *checker,
                            const CremUpdateCheckerOps *ops,
                            void *user_data) {
    if (!checker) {
        return;
    }
    memset(checker, 0, sizeof(*checker));
    if (ops) {
        checker->ops = *ops;
    }
    checker->user_data = user_data;
}

char *crem_normalize_version(const char *version) {
    if (!version) {
        return crem_strdup("");
    }
    const char *start = version;
    while (*start && isspace((unsigned char)*start)) {
        start++;
    }
    const char *end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) {
        end--;
    }
    if (start < end && (*start == 'v' || *start == 'V')) {
        start++;
    }
    size_t len = (size_t)(end - start);
    char *out = malloc(len + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, start, len);
    out[len] = '\0';
    return out;
}

static int parse_dot_part(const char *s, size_t len) {
    if (!s || len == 0) {
        return 0;
    }
    long val = 0;
    size_t i = 0;
    while (i < len && isspace((unsigned char)s[i])) {
        i++;
    }
    while (i < len && isdigit((unsigned char)s[i])) {
        int d = s[i] - '0';
        if (val > (LONG_MAX - d) / 10) {
            return INT_MAX;
        }
        val = val * 10 + d;
        i++;
    }
    if (val > INT_MAX) {
        return INT_MAX;
    }
    return (int)val;
}

static int next_version_part(const char *ver, size_t *pos, bool *done) {
    if (*done || !ver || ver[*pos] == '\0') {
        *done = true;
        return 0;
    }
    size_t start = *pos;
    while (ver[*pos] != '\0' && ver[*pos] != '.') {
        (*pos)++;
    }
    int part = parse_dot_part(ver + start, *pos - start);
    if (ver[*pos] == '.') {
        (*pos)++;
    } else {
        *done = true;
    }
    return part;
}

bool crem_is_newer_version(const char *current, const char *latest) {
    if (!current || !latest) {
        return false;
    }
    size_t pos_c = 0;
    size_t pos_l = 0;
    bool done_c = (current[0] == '\0');
    bool done_l = (latest[0] == '\0');

    while (!done_c || !done_l) {
        int c_part = next_version_part(current, &pos_c, &done_c);
        int l_part = next_version_part(latest, &pos_l, &done_l);
        if (l_part > c_part) {
            return true;
        }
        if (l_part < c_part) {
            return false;
        }
    }
    return false;
}

static const char *skip_ws(const char *p) {
    while (p && *p && isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static bool extract_json_string_field(const char *json, const char *key, char **out_val) {
    *out_val = NULL;
    if (!json || !key) {
        return false;
    }
    const char *p = skip_ws(json);
    if (*p != '{') {
        return false;
    }
    p++;

    size_t key_len = strlen(key);
    while (*p) {
        p = skip_ws(p);
        if (*p == '}') {
            break;
        }
        if (*p != '"') {
            p++;
            continue;
        }
        p++;
        const char *k_start = p;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) {
                p += 2;
            } else {
                p++;
            }
        }
        if (*p != '"') {
            return false;
        }
        size_t cur_len = (size_t)(p - k_start);
        bool matched = (cur_len == key_len && memcmp(k_start, key, key_len) == 0);
        p++;

        p = skip_ws(p);
        if (*p != ':') {
            return false;
        }
        p++;
        p = skip_ws(p);

        if (matched) {
            if (*p != '"') {
                return false;
            }
            p++;
            size_t cap = 64;
            size_t len = 0;
            char *buf = malloc(cap);
            if (!buf) {
                return false;
            }
            while (*p && *p != '"') {
                char ch = *p++;
                if (ch == '\\') {
                    if (!*p) {
                        free(buf);
                        return false;
                    }
                    char esc = *p++;
                    switch (esc) {
                        case '"':  ch = '"';  break;
                        case '\\': ch = '\\'; break;
                        case '/':  ch = '/';  break;
                        case 'b':  ch = '\b'; break;
                        case 'f':  ch = '\f'; break;
                        case 'n':  ch = '\n'; break;
                        case 'r':  ch = '\r'; break;
                        case 't':  ch = '\t'; break;
                        default:   ch = esc;  break;
                    }
                }
                if (len + 1 >= cap) {
                    size_t new_cap = cap * 2;
                    char *tmp = realloc(buf, new_cap);
                    if (!tmp) {
                        free(buf);
                        return false;
                    }
                    buf = tmp;
                    cap = new_cap;
                }
                buf[len++] = ch;
            }
            if (*p != '"') {
                free(buf);
                return false;
            }
            buf[len] = '\0';
            *out_val = buf;
            return true;
        } else {
            if (*p == '"') {
                p++;
                while (*p && *p != '"') {
                    if (*p == '\\' && p[1]) {
                        p += 2;
                    } else {
                        p++;
                    }
                }
                if (*p == '"') {
                    p++;
                }
            } else if (*p == '{' || *p == '[') {
                char open_ch = *p;
                char close_ch = (open_ch == '{') ? '}' : ']';
                int depth = 1;
                bool in_str = false;
                p++;
                while (*p && depth > 0) {
                    if (in_str) {
                        if (*p == '\\' && p[1]) {
                            p += 2;
                            continue;
                        }
                        if (*p == '"') {
                            in_str = false;
                        }
                    } else {
                        if (*p == '"') {
                            in_str = true;
                        } else if (*p == open_ch) {
                            depth++;
                        } else if (*p == close_ch) {
                            depth--;
                        }
                    }
                    p++;
                }
            } else {
                while (*p && *p != ',' && *p != '}') {
                    p++;
                }
            }
        }

        p = skip_ws(p);
        if (*p == ',') {
            p++;
        } else if (*p == '}') {
            break;
        }
    }
    return false;
}

static void emit_failed(CremUpdateChecker *checker, const char *msg) {
    if (checker && checker->ops.on_check_failed) {
        checker->ops.on_check_failed(checker, msg ? msg : "Unknown error", checker->user_data);
    }
}

void CremUpdateChecker_handleJsonResponse(CremUpdateChecker *checker,
                                        const char *json_text,
                                        bool transport_ok,
                                        const char *transport_error) {
    if (!checker) {
        return;
    }
    if (!transport_ok) {
        emit_failed(checker, transport_error ? transport_error : "Network error");
        return;
    }
    if (!json_text) {
        emit_failed(checker, "Invalid JSON response from GitHub API.");
        return;
    }

    char *raw_name = NULL;
    if (!extract_json_string_field(json_text, "name", &raw_name)) {
        emit_failed(checker, "Release name is missing or invalid in the response.");
        return;
    }

    char *latest_version = crem_normalize_version(raw_name);
    free(raw_name);
    if (!latest_version || latest_version[0] == '\0') {
        free(latest_version);
        emit_failed(checker, "Release name is empty in the response.");
        return;
    }

    char *current_version = crem_normalize_version(CREMNIY_VERSION);
    if (!current_version) {
        free(latest_version);
        emit_failed(checker, "Out of memory.");
        return;
    }

    if (crem_is_newer_version(current_version, latest_version)) {
        if (checker->ops.on_update_available) {
            checker->ops.on_update_available(checker, latest_version, checker->user_data);
        }
    }

    free(current_version);
    free(latest_version);
}

void CremUpdateChecker_checkForUpdate(CremUpdateChecker *checker) {
    if (!checker) {
        return;
    }
    if (!checker->ops.http_get_json) {
        emit_failed(checker, "HTTP transport is not configured.");
        return;
    }
    char *json_body = NULL;
    char *err_msg = NULL;
    bool ok = checker->ops.http_get_json(CREMNIY_GITHUB_RELEASES_URL,
                                         CREMNIY_GITHUB_ACCEPT_HEADER,
                                         CREMNIY_GITHUB_USER_AGENT,
                                         &json_body,
                                         &err_msg,
                                         checker->user_data);
    CremUpdateChecker_handleJsonResponse(checker, json_body, ok, err_msg);
    free(json_body);
    free(err_msg);
}
