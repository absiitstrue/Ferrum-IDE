#define _POSIX_C_SOURCE 200809L

#include "updatechecker.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int available_calls;
    int failed_calls;
    char last_version[128];
    char last_error[256];
} TestCtx;

static void on_avail(CremUpdateChecker *checker, const char *latest_version, void *user_data) {
    (void)checker;
    TestCtx *ctx = (TestCtx *)user_data;
    ctx->available_calls++;
    snprintf(ctx->last_version, sizeof(ctx->last_version), "%s", latest_version);
}

static void on_fail(CremUpdateChecker *checker, const char *error_message, void *user_data) {
    (void)checker;
    TestCtx *ctx = (TestCtx *)user_data;
    ctx->failed_calls++;
    snprintf(ctx->last_error, sizeof(ctx->last_error), "%s", error_message);
}

static bool fake_http_ok(const char *url,
                         const char *accept,
                         const char *ua,
                         char **out_json,
                         char **out_error,
                         void *user_data) {
    (void)user_data;
    (void)out_error;
    assert(strcmp(url, CREMNIY_GITHUB_RELEASES_URL) == 0);
    assert(strcmp(accept, CREMNIY_GITHUB_ACCEPT_HEADER) == 0);
    assert(strcmp(ua, CREMNIY_GITHUB_USER_AGENT) == 0);

    const char *sample = "{\"tag_name\":\"v1.2.0\",\"name\":\"  v1.2.0  \",\"draft\":false}";
    size_t len = strlen(sample);
    *out_json = malloc(len + 1);
    assert(*out_json != NULL);
    memcpy(*out_json, sample, len + 1);
    return true;
}

int main(void) {
    char *n1 = crem_normalize_version("  v1.2.3 \n");
    assert(n1 != NULL && strcmp(n1, "1.2.3") == 0);
    free(n1);

    assert(crem_is_newer_version("1.0.0", "1.0.1"));
    assert(crem_is_newer_version("1.0", "1.0.1"));
    assert(!crem_is_newer_version("1.2.0", "1.2.0"));
    assert(!crem_is_newer_version("2.0.0", "1.9.9"));

    TestCtx ctx = {0};
    CremUpdateCheckerOps ops = {
        .on_update_available = on_avail,
        .on_check_failed = on_fail,
        .http_get_json = fake_http_ok,
    };

    CremUpdateChecker checker;
    CremUpdateChecker_init(&checker, &ops, &ctx);

    CremUpdateChecker_handleJsonResponse(&checker, NULL, false, "Connection refused");
    assert(ctx.failed_calls == 1);
    assert(strcmp(ctx.last_error, "Connection refused") == 0);

    CremUpdateChecker_handleJsonResponse(&checker, "not json", true, NULL);
    assert(ctx.failed_calls == 2);

    CremUpdateChecker_handleJsonResponse(&checker, "{\"tag_name\":\"v1.0.0\"}", true, NULL);
    assert(ctx.failed_calls == 3);

    CremUpdateChecker_handleJsonResponse(&checker, "{\"name\":\"   \"}", true, NULL);
    assert(ctx.failed_calls == 4);

    CremUpdateChecker_checkForUpdate(&checker);
    assert(ctx.failed_calls == 4);
    assert(ctx.available_calls == 1);
    assert(strcmp(ctx.last_version, "1.2.0") == 0);

    printf("ALL UPDATE CHECKER TESTS PASSED\n");
    return 0;
}
