#pragma once

#include <regex.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SEARCH_SCOPE_CURRENT_FILE = 0,
    SEARCH_SCOPE_OPEN_FILES,
    SEARCH_SCOPE_PROJECT
} SearchScope;

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} FeStrList;

typedef struct {
    char *query;
    char *replacement;
    SearchScope scope;
    int caseSensitive;
    int wholeWord;
    int regularExpression;
    char *includePattern;
    char *excludePattern;
    FeStrList excludedPatterns;
    int maximumResults;
    int64_t maximumFileSize;
} SearchOptions;

typedef struct {
    char *filePath;
    const char *contents;
    size_t contentsSize;
} SearchDocument;

typedef struct {
    char *filePath;
    int line;
    int column;
    int length;
    int textOffset;
    char *preview;
    char *replacementText;
} SearchMatch;

typedef struct {
    SearchMatch *matches;
    size_t matchesCount;
    size_t matchesCap;
    int filesSearched;
    int filesSkipped;
    int truncated;
    char *error;
} SearchReport;

typedef struct {
    char *contents;
    size_t contentsSize;
    int replacements;
    char *error;
} ReplacementResult;

typedef struct {
    int valid;
    int isRegex;
    int wholeWordWrapped;
    regex_t regex;
    char *literal;
    size_t literalLen;
} FeExpression;
