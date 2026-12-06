#ifndef MYDOCKER_HUB_H
#define MYDOCKER_HUB_H

#include <stdio.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <string.h>
#include "guard.h"
#include "http.h"
#include  "../lib/cjson/cJSON.h"

char* get_token(const char* image) {
	const char* base_address_template = "https://auth.docker.io/token?service=registry.docker.io&scope=repository:library/%s:pull";
	char base_address[snprintf(NULL, 0, base_address_template, image)];
	sprintf(base_address, base_address_template, image);

	char* token_str = NULL;
	char* body = http_get_body(base_address, NULL, 0);
	GUARD(body != NULL);

	cJSON* json_root = cJSON_Parse(body); GUARD(json_root != NULL);
	const cJSON* token_element = cJSON_GetObjectItem(json_root, "token"); GUARD(token_element != NULL);
	const char* token_val = cJSON_GetStringValue(token_element); GUARD(token_val != NULL);
	token_str = malloc(strlen(token_val));
	strcpy(token_str, token_val);

	cleanup:
	cJSON_Delete(json_root);
	free(body);

	return token_str;
}

char* get_manifest_digest(const char* token, const char* image) {
	const char* base_address_template = "https://registry.hub.docker.com/v2/library/%s/manifests/latest";
	char base_address[snprintf(NULL, 0, base_address_template, image)];
	sprintf(base_address, base_address_template, image);

	char* bearer_prefix = "Authorization: Bearer ";
	char* bearer_header = malloc(strlen(bearer_prefix) + strlen(token) + 1);
	strcpy(bearer_header, bearer_prefix);
	strcat(bearer_header, token);

	char* headers[2];
	headers[0] = "Accept: application/vnd.docker.distribution.manifest.v2+json";
	headers[1] = bearer_header;

	char* body = http_get_body(base_address, headers, 2);

	cJSON* root = cJSON_Parse(body);
	if (root == NULL) {
		fprintf(stderr, "can't parse JSON: %s\n", body);
		goto finally_clean_body;
	}

	cJSON* manifests_node = cJSON_GetObjectItem(root, "manifests");
	if (manifests_node == NULL) {
		fprintf(stderr, "can't parse JSON: %s\n", body);
		goto finally_clean_root;
	}

	char* result = NULL;

	for (int i=0; i < cJSON_GetArraySize(manifests_node); ++i) {
		cJSON* manifest_node = cJSON_GetArrayItem(manifests_node, i); // am i aware of error handling? - I think i am
		cJSON* digest_node = cJSON_GetObjectItem(manifest_node, "digest");
		cJSON* platform_node = cJSON_GetObjectItem(manifest_node, "platform");
		cJSON* architecture_node = cJSON_GetObjectItem(platform_node, "architecture");
		cJSON* os_node = cJSON_GetObjectItem(platform_node, "os");

		char* architecture_val = cJSON_GetStringValue(architecture_node);
		char* os_val = cJSON_GetStringValue(os_node);


		if (strcmp(architecture_val, "amd64") == 0 && strcmp(os_val, "linux") == 0) {
			char* digest_val = cJSON_GetStringValue(digest_node);
			result = malloc(strlen(digest_val));
			strcpy(result, digest_val);
			break;
		}
	}

	finally_clean_root:
	cJSON_Delete(root);

	finally_clean_body:
	free(body);

	return result;
}

char** get_layer_digests(const char* token, const char* image, const char* manifest_digest, size_t* layers_count) {
	int success = 0;
	char** result = NULL;
	*layers_count = 0;

	const char* base_address_template = "https://registry.hub.docker.com/v2/library/%s/blobs/%s";
	char base_address[snprintf(NULL, 0, base_address_template, image, manifest_digest)];
	sprintf(base_address, base_address_template, image, manifest_digest);

	char* bearer_prefix = "Authorization: Bearer ";
	char* bearer_header = malloc(strlen(bearer_prefix) + strlen(token) + 1);
	strcpy(bearer_header, bearer_prefix);
	strcat(bearer_header, token);

	char* headers[1];
	headers[0] = bearer_header;

	char* body = http_get_body(base_address, headers, 1); GUARD(body != NULL);

	cJSON* root = cJSON_Parse(body); GUARD(root != NULL);
	cJSON* layers_node = cJSON_GetObjectItem(root, "layers"); GUARD(layers_node != NULL);

	*layers_count = cJSON_GetArraySize(layers_node);

	if (*layers_count > 0) {
		size_t result_size = sizeof(char*) * *layers_count;
		result = malloc(result_size); GUARD(result != 0);
		memset(result, 0, result_size);

		for (int i=0; i<*layers_count; ++i) {
			const cJSON* layer_node = cJSON_GetArrayItem(layers_node, i); GUARD(layers_node != NULL);

			cJSON* digest_node = cJSON_GetObjectItem(layer_node, "digest");
			char* digest_val = cJSON_GetStringValue(digest_node); GUARD(digest_val != NULL);

			result[i] = malloc(strlen(digest_val)+1);
			strcpy(result[i], digest_val);
		}

		success = 1;
	}

cleanup:
	free(body);

	if (!success && result != NULL) {
		for (size_t i = 0; i < *layers_count; ++i) {
			free(result[i]);
		}
		free(result);
		result = NULL;
	}

	return result;
}

char* download_layer(const char* token, const char* image, const char* path, const char* digest) {
	char* bearer_prefix = "Authorization: Bearer ";
	char* bearer_header = malloc(strlen(bearer_prefix) + strlen(token) + 1);
	strcpy(bearer_header, bearer_prefix);
	strcat(bearer_header, token);

	const char* base_address_template = "https://registry.hub.docker.com/v2/library/%s/blobs/%s";
	char base_address[snprintf(NULL, 0, base_address_template, image, digest)];
	sprintf(base_address, base_address_template, image, digest);

	char *file_path = malloc(strlen(path) + strlen(digest) + 2);
	strcpy(file_path, path);
	file_path[strlen(path)] = '/';
	file_path[strlen(path)+1] = '\0';
	strcat(file_path, digest);

	char* headers[1];
	headers[0] = bearer_header;

	const int download_result = download(base_address, headers, 1, file_path); GUARD(download_result);

cleanup:

	if (download_result != EXIT_SUCCESS) {
		free(file_path);
		file_path = NULL;
	}

	return file_path;
}

char** download_layers(char* image, const char* path, size_t* files_count) {
	char* manifest_digest = NULL;

	char* token = get_token(image); GUARD(token != NULL);

	manifest_digest = get_manifest_digest(token, image);
	GUARD(manifest_digest != NULL);

	char** layers = get_layer_digests(token, image, manifest_digest, files_count); GUARD(layers != NULL);

	char** result = NULL;

	if (*files_count > 0) {
		size_t result_size = sizeof(char*) * *files_count;
		result = malloc(result_size);
		memset(result, 0, result_size);
	}

	for (size_t i=0; i<*files_count; ++i) {
		result[i] = download_layer(token, image, path, layers[i]); GUARD(result[i] != NULL);
	}

cleanup:
	if (token != NULL) free(token);
	if (manifest_digest != NULL) free(manifest_digest);
	for (size_t i=0; i<*files_count; ++i) {
		if (layers[i] != NULL) free(layers[i]);
	}
	free(layers);
	return result;
}

#endif //MYDOCKER_HUB_H
