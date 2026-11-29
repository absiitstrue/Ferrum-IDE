#pragma once

#include <stddef.h>
#include "findtypes.h"

SearchReport find_engine_search_documents(const SearchDocument *documents,
                                          size_t documentsCount,
                                          const SearchOptions *options);
SearchReport find_engine_search_project(const char *projectPath,
                                        const SearchDocument *openDocuments,
                                        size_t openDocumentsCount,
                                        const SearchOptions *options);
ReplacementResult find_engine_replace_all(const char *contents,
                                          size_t contentsSize,
                                          const SearchOptions *options);
ReplacementResult find_engine_replace_match(const char *contents,
                                            size_t contentsSize,
                                            const SearchMatch *match,
                                            const SearchOptions *options);

void find_engine_free_report(SearchReport *report);
void find_engine_free_replacement(ReplacementResult *result);
