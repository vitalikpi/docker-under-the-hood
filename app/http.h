#ifndef MYDOCKER_HTTP_H
#define MYDOCKER_HTTP_H

#include <stdio.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>
#include "guard.h"

typedef struct CharBuf {
	char* str;
	size_t size;
} CharBuf;

size_t mem_buf_append(const char* contents, size_t size, size_t nmemb, void *clientp) {
	size_t real_size = nmemb;
	CharBuf* buf = clientp;

	char* ptr = realloc(buf->str, buf->size + real_size + 1);
	if (ptr == NULL) {
		return 0; // out of memory
	}

	buf->str = ptr;
	memcpy(buf->str + buf->size, contents, real_size);
	buf->size += real_size;
	buf->str[buf->size] = 0;

	return real_size;
}

char* http_get_body(char* url, char** headers, size_t n) {
	CURL *curl = NULL;
	struct curl_slist *headers_list = NULL;
	CharBuf small_buf = { 0 };

	CURLcode result;
	curl = curl_easy_init(); GUARD(curl != NULL);

	for (int i=0; i<n; ++i) {
		headers_list = curl_slist_append(headers_list, headers[i]); GUARD(headers_list != NULL);
	}

	if (headers_list != NULL) {
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers_list);
	}

	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, mem_buf_append);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&small_buf);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

	result = curl_easy_perform(curl);

	if(result != CURLE_OK) {
		fprintf(stderr, "curl_easy_perform() failed: %s\n",
				curl_easy_strerror(result));
		goto cleanup;
	}

	long response_code;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
	if(result != CURLE_OK) {
		fprintf(stderr, "curl_easy_getinfo() failed: %s\n",
				curl_easy_strerror(result));
		goto cleanup;
	}

	if (response_code != 200) {
		fprintf(stderr, "response code is: %ld\n", response_code);
		goto cleanup;
	}

cleanup:
	curl_slist_free_all(headers_list);
	curl_easy_cleanup(curl);
	curl_global_cleanup();

	return small_buf.str;
}

int download(char* url, char** headers, size_t n, const char* path) {
	CURL *curl = NULL;
	struct curl_slist *headers_list = NULL;
	FILE* file = fopen(path, "w"); GUARD(file != NULL)

	CURLcode result = curl_global_init(CURL_GLOBAL_ALL); GUARD(result == CURLE_OK);

	curl = curl_easy_init(); GUARD(curl != NULL);


	for (int i=0; i<n; ++i) {
		headers_list = curl_slist_append(headers_list, headers[i]); GUARD(headers_list != NULL);
	}

	if (headers_list != NULL) {
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers_list);
	}

	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)file);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

	result = curl_easy_perform(curl);

	if(result != CURLE_OK) {
		fprintf(stderr, "curl_easy_perform() failed: %s\n",
				curl_easy_strerror(result));
		goto cleanup;
	}

	long response_code;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
	if(result != CURLE_OK) {
		fprintf(stderr, "curl_easy_getinfo() failed: %s\n",
				curl_easy_strerror(result));
		goto cleanup;
	}

	if (response_code != 200) {
		fprintf(stderr, "response code is: %ld\n", response_code);
		goto cleanup;
	}

	cleanup:
	curl_slist_free_all(headers_list);
	curl_easy_cleanup(curl);
	curl_global_cleanup();
	if (file != NULL) fclose(file);

	return EXIT_SUCCESS;
}

#endif //MYDOCKER_HTTP_H
