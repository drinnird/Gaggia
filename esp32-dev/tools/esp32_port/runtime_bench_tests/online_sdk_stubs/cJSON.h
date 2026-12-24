#pragma once
// Compile declarations only; parser is not simulated in the transport test.
struct cJSON {cJSON *next,*child; char *string,*valuestring; double valuedouble;};
cJSON* cJSON_ParseWithOpts(const char*,const char**,int);
int cJSON_IsObject(const cJSON*);int cJSON_IsString(const cJSON*);int cJSON_IsNumber(const cJSON*);
void cJSON_Delete(cJSON*);
