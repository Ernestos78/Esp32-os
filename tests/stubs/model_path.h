#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct srmodel_list_s { int num; char **model_name; char **model_path; } srmodel_list_t;
srmodel_list_t *esp_srmodel_init(const char *partition_label);
void esp_srmodel_deinit(srmodel_list_t *models);
char *esp_srmodel_filter(srmodel_list_t *models, const char *prefix, const char *suffix);
#ifdef __cplusplus
}
#endif
