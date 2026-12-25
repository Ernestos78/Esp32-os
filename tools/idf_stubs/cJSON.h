#pragma once
#include <stddef.h>
typedef struct cJSON_Hooks { void *(*malloc_fn)(size_t sz); void (*free_fn)(void *ptr); } cJSON_Hooks;
void cJSON_InitHooks(cJSON_Hooks *hooks);
typedef struct cJSON { struct cJSON *next, *prev, *child; int type; char *valuestring; int valueint; double valuedouble; char *string; } cJSON;
cJSON *cJSON_Parse(const char *); void cJSON_Delete(cJSON *); cJSON *cJSON_CreateObject(); cJSON *cJSON_CreateArray(); cJSON *cJSON_CreateString(const char *);
void cJSON_ReplaceItemInObject(cJSON *, const char *, cJSON *); cJSON *cJSON_CreateBool(int);
cJSON *cJSON_GetObjectItem(const cJSON *, const char *); cJSON *cJSON_GetArrayItem(const cJSON *, int); int cJSON_GetArraySize(const cJSON *);
int cJSON_IsArray(const cJSON *); int cJSON_IsString(const cJSON *); int cJSON_IsTrue(const cJSON *); int cJSON_IsObject(const cJSON *); int cJSON_IsNumber(const cJSON *); int cJSON_IsBool(const cJSON *);
cJSON *cJSON_AddArrayToObject(cJSON *, const char *); cJSON *cJSON_AddBoolToObject(cJSON *, const char *, int); cJSON *cJSON_AddNumberToObject(cJSON *, const char *, double);
cJSON *cJSON_AddObjectToObject(cJSON *, const char *); cJSON *cJSON_AddStringToObject(cJSON *, const char *, const char *);
int cJSON_AddItemToArray(cJSON *, cJSON *); int cJSON_AddItemToObject(cJSON *, const char *, cJSON *); cJSON *cJSON_Duplicate(const cJSON *, int);
char *cJSON_PrintUnformatted(const cJSON *); void cJSON_free(void *);
