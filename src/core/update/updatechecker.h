#ifndef CREMNIY_UPDATE_CHECKER_H
#define CREMNIY_UPDATE_CHECKER_H

#include <stdbool.h>
#include <stddef.h>

#ifndef CREMNIY_GITHUB_RELEASES_URL
#define CREMNIY_GITHUB_RELEASES_URL "https://api.github.com/repos/munirov/cremniy/releases/latest"
#endif

#ifndef CREMNIY_GITHUB_ACCEPT_HEADER
#define CREMNIY_GITHUB_ACCEPT_HEADER "application/vnd.github+json"
#endif

#ifndef CREMNIY_GITHUB_USER_AGENT
#define CREMNIY_GITHUB_USER_AGENT "Cremniy-IDE"
#endif

#ifndef CREMNIY_VERSION
#define CREMNIY_VERSION "0.0.0"
#endif

typedef struct CremUpdateChecker CremUpdateChecker;

typedef struct {
    void (*on_update_available)(CremUpdateChecker *checker,
                                const char *latest_version,
                                void *user_data);
    void (*on_check_failed)(CremUpdateChecker *checker,
                            const char *error_message,
                            void *user_data);
    bool (*http_get_json)(const char *url,
                          const char *accept_header,
                          const char *user_agent,
                          char **out_json,
                          char **out_error,
                          void *user_data);
} CremUpdateCheckerOps;

struct CremUpdateChecker {
    CremUpdateCheckerOps ops;
    void *user_data;
};

void CremUpdateChecker_init(CremUpdateChecker *checker,
                            const CremUpdateCheckerOps *ops,
                            void *user_data);

char *crem_normalize_version(const char *version);
bool crem_is_newer_version(const char *current, const char *latest);

void CremUpdateChecker_handleJsonResponse(CremUpdateChecker *checker,
                                        const char *json_text,
                                        bool transport_ok,
                                        const char *transport_error);

void CremUpdateChecker_checkForUpdate(CremUpdateChecker *checker);

#endif /* CREMNIY_UPDATE_CHECKER_H */
