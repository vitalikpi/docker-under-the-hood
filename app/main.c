#define _GNU_SOURCE

#include <errno.h>
#include <stdio.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sendfile.h>
#include <fcntl.h>
#include <sched.h>
#include <curl/curl.h>
#include  "../lib/cjson/cJSON.h"

// Poor man's error handling. Starting to miss exceptions already...
#define GUARD(cond) if(!(cond)) { goto cleanup; }

typedef struct CharBuf {
	char* str;
	size_t size;
} CharBuf;

size_t buf_append(char* contents, size_t size, size_t nmemb, void *clientp) {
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

char* get_body(char* url, char** headers, size_t n) {
	CharBuf small_buf = { 0 };
	CURL *curl;

	CURLcode result = curl_global_init(CURL_GLOBAL_ALL); GUARD(result == CURLE_OK);

	curl = curl_easy_init(); GUARD(curl != NULL);

	struct curl_slist *headers_list = NULL;
	for (int i=0; i<n; ++i) {
		headers_list = curl_slist_append(headers_list, headers[i]); GUARD(headers_list != NULL);
	}

	if (headers_list != NULL) {
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers_list);
	}

	curl_easy_setopt(curl, CURLOPT_URL, url);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, buf_append);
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

int download(char* url, char** headers, size_t n, char* path) {
	FILE* file = fopen(path, "w"); GUARD(file != NULL)

	CURL *curl;

	CURLcode result = curl_global_init(CURL_GLOBAL_ALL); GUARD(result == CURLE_OK);

	curl = curl_easy_init(); GUARD(curl != NULL);

	struct curl_slist *headers_list = NULL;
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

char* get_token(char* image) {
	char* body = get_body("https://auth.docker.io/token?service=registry.docker.io&scope=repository:library/busybox:pull", NULL, 0);

	cJSON* root = cJSON_Parse(body);
	if (root == NULL) {
		fprintf(stderr, "can't parse JSON: %s\n", body);
		goto finally_clean_body;
	}

	cJSON* token_element = cJSON_GetObjectItem(root, "token");
	if (token_element == NULL) {
		fprintf(stderr, "can't get token from JSON: %s\n", body);
		goto finally_clean_body;
	}

	char* token_val = cJSON_GetStringValue(token_element);
	if (token_element == NULL) {
		fprintf(stderr, "can't get token string from JSON: %s\n", body);
		goto finally_clean_body;
	}

	char* token_str = malloc(strlen(token_val));
	strcpy(token_str, token_val);

	/* always cleanup */
	cJSON_Delete(root);

	finally_clean_body:
	free(body);

	return token_str;
}

char* get_manifest_digest(char* token) {
	char* bearer_prefix = "Authorization: Bearer ";
	char* bearer_header = malloc(strlen(bearer_prefix) + strlen(token) + 1);
	strcpy(bearer_header, bearer_prefix);
	strcat(bearer_header, token);

	char* headers[2];
	headers[0] = "Accept: application/vnd.docker.distribution.manifest.v2+json";
	headers[1] = bearer_header;

	char* body = get_body("https://registry.hub.docker.com/v2/library/busybox/manifests/latest", headers, 2);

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

char** get_layer_digests(char* token, char* manifest_digest, size_t* layers_count) {
	int success = 0;
	char** result = NULL;
	*layers_count = 0;

	char* bearer_prefix = "Authorization: Bearer ";
	char* bearer_header = malloc(strlen(bearer_prefix) + strlen(token) + 1);
	strcpy(bearer_header, bearer_prefix);
	strcat(bearer_header, token);

	char* digest_url_prefix = "https://registry.hub.docker.com/v2/library/busybox/blobs/";
	char* digest_url = malloc(strlen(digest_url_prefix) + strlen(manifest_digest) + 1);
	strcpy(digest_url, digest_url_prefix);
	strcat(digest_url, manifest_digest);

	char* headers[1];
	headers[0] = bearer_header;

	char* body = get_body(digest_url, headers, 1); GUARD(body != NULL);

	cJSON* root = cJSON_Parse(body); GUARD(root != NULL);
	cJSON* layers_node = cJSON_GetObjectItem(root, "layers"); GUARD(layers_node != NULL);

	*layers_count = cJSON_GetArraySize(layers_node);

	if (*layers_count > 0) {
		size_t result_size = sizeof(char*) * *layers_count;
		result = malloc(result_size); GUARD(result != 0);
		memset(result, 0, result_size);

		for (size_t i=0; i<*layers_count; ++i) {
			cJSON* layer_node = cJSON_GetArrayItem(layers_node, i); GUARD(layers_node != NULL);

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

char* download_layer(char* token, char* path, char* digest) {
	char* file_path = NULL;

	char* bearer_prefix = "Authorization: Bearer ";
	char* bearer_header = malloc(strlen(bearer_prefix) + strlen(token) + 1);
	strcpy(bearer_header, bearer_prefix);
	strcat(bearer_header, token);

	char* digest_url_prefix = "https://registry.hub.docker.com/v2/library/busybox/blobs/";
	char* blob_url = malloc(strlen(digest_url_prefix) + strlen(digest) + 1);
	strcpy(blob_url, digest_url_prefix);
	strcat(blob_url, digest);

	file_path = malloc(strlen(path) + strlen(digest) + 2);
	strcpy(file_path, path);
	file_path[strlen(path)] = '/';
	file_path[strlen(path)+1] = '\0';
	strcat(file_path, digest);

	char* headers[1];
	headers[0] = bearer_header;

	int download_result = download(blob_url, headers, 1, file_path); GUARD(download_result);

cleanup:

	if (download_result != EXIT_SUCCESS) {
		free(file_path);
		file_path = NULL;
	}

	return file_path;
}

char** download_layers(char* image, char* path, size_t* files_count) {
	char* token = get_token(image); GUARD(token != NULL);

	char* manifest_digest = get_manifest_digest(token); GUARD(manifest_digest != NULL);

	char** layers = get_layer_digests(token, manifest_digest, files_count); GUARD(layers != NULL);

	char** result = NULL;

	if (*files_count > 0) {
		size_t result_size = sizeof(char*) * *files_count;
		result = malloc(result_size);
		memset(result, 0, result_size);
	}

	for (size_t i=0; i<*files_count; ++i) {
		result[i] = download_layer(token, path, layers[i]); GUARD(result[i] != NULL);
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

typedef struct ExecArgs {
	char* path;
	char** argv;
} ExecvArgs;

typedef int (*exec_t)(void*);

static int wait_fork(exec_t func, void* arg) {
	const int child_pid = fork();

	if (child_pid == -1) {
		perror("fork");
		return EXIT_FAILURE;
	}

	if (child_pid == 0) {
		return func(arg);
	}

	int wstatus;
	pid_t w;

	do {
		w = waitpid(child_pid, &wstatus, WUNTRACED | WCONTINUED);
		if (w == -1) {
			perror("waitpid");
			return EXIT_FAILURE;
		}

		if (WIFEXITED(wstatus)) {
			//fprintf(stderr, "child exited, status=%d\n", WEXITSTATUS(wstatus));
			return WEXITSTATUS(wstatus);
		} else if (WIFSIGNALED(wstatus)) {
			fprintf(stderr, "killed by signal %d\n", WTERMSIG(wstatus));
			return EXIT_FAILURE;
		} else if (WIFSTOPPED(wstatus)) {
			fprintf(stderr, "stopped by signal %d\n", WSTOPSIG(wstatus));
		} else if (WIFCONTINUED(wstatus)) {
			fprintf(stderr, "continued\n");
		}
	} while (!WIFEXITED(wstatus) && !WIFSIGNALED(wstatus));

	fprintf(stderr, "exited is an unexpected way\n");
	return EXIT_FAILURE;
}

typedef struct IsolateArgs {
	char* path;
	char** argv;
	char* container_root;
} IsolateArgs;

static int isolate(void* arg) {
	IsolateArgs* args = arg;

	// 2. create a chain of dirs in that tmp dir;
	char exe_path[strlen(args->path)]; // this string will be consumed by strtok
	strcpy(exe_path, exe_path);
	char* exe_path_ptr = &exe_path[0];

	char container_path[strlen(args->container_root) + strlen(exe_path)];
	strcpy(container_path, args->container_root);

	char *prev_tok = strsep(&exe_path_ptr, "/");
	char *tok;
	while ((tok = strsep(&exe_path_ptr, "/")) != NULL) {
		if (strlen(prev_tok) == 0) {
			prev_tok = tok;
			continue;
		}
 		size_t container_path_len = strlen(container_path);
		container_path[container_path_len] = '/';

		container_path_len++;
		strcpy(container_path+container_path_len, prev_tok);

		container_path_len += strlen(prev_tok);
		container_path[container_path_len] = '\0';

		prev_tok = tok;
		if (mkdir(container_path, 0700) != 0) {
			return EXIT_FAILURE;
		}
	}

	// 3. copy the file
	size_t container_path_len = strlen(container_path);
	container_path[container_path_len] = '/';

	container_path_len++;
	strcpy(container_path+container_path_len, prev_tok);

	container_path_len += strlen(prev_tok);
	container_path[container_path_len] = '\0';

	int source_file = open(exe_path, O_RDONLY);
	if (source_file == -1) {
		return EXIT_FAILURE;
	}

	int dest_file = open(container_path, O_WRONLY | O_TRUNC | O_CREAT, 0700);
	if (dest_file == -1) {
		return EXIT_FAILURE;
	}

	off_t offset = 0;
	while (1) {
		ssize_t copy_res = sendfile(dest_file, source_file, &offset, 10240) != 0;
		if (copy_res == -1) {
			return EXIT_FAILURE;
		} else if (copy_res == 0) {
			break;
		}
	}
	close(source_file);
	close(dest_file);

	// 5. chdir
	if (chdir(args->container_root) != 0) {
		perror("chdir");
		return EXIT_FAILURE;
	}


	// 6. chroot;
	if (chroot(args->container_root) != 0) {
		perror("chroot");
		return EXIT_FAILURE;
	}

	// 7. exec - Replace current program with calling program
	if (execv(args->path, args->argv) == -1) {
		perror("execv");
	}

	return EXIT_SUCCESS;
}

static int unpack(void* arg) {
	ExecvArgs* args = arg;

	if (execvp(args->path, args->argv) == -1) {
		perror("unpack.execv");
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}

// Usage: your_docker.sh run <image> <command> <arg1> <arg2> ...
int main(int argc, char *argv[]) {
	// Disable output buffering
	setbuf(stdout, NULL);
 	setbuf(stderr, NULL);

	// create a temp dir that will become a container root
	char* temp_dir_templ = "/tmp/mydocker.XXXXXX";
	char container_root[strlen(temp_dir_templ)+1];
	strcpy(container_root, temp_dir_templ);
	if (mkdtemp(container_root) == NULL) {
		return EXIT_FAILURE;
	}

	// download the userspace layers
	char* layers_dir = "/tmp/mydocker.cache";
	if (mkdir(layers_dir, 0700) != 0 && errno != EEXIST) {
		perror("mkdir(/tmp/mydocker.cache)");
		return EXIT_FAILURE;
	}

	size_t layers_count = 0;
	char** layers = download_layers(argv[2], layers_dir, &layers_count);
	if (!layers_count) {
		perror("download_layers");
		return EXIT_FAILURE;
	}

	// unpack layers one by one - order matters

	for (int i = 0; i < layers_count; ++i) {
		//printf("%s\n", layers[i]);
		char* tar_argv[6];
		tar_argv[0] = "tar";
		tar_argv[1] = "-xf";
		tar_argv[2] = layers[i];
		tar_argv[3] = "-C";
		tar_argv[4] = container_root;
		tar_argv[5] = NULL;

		ExecvArgs arg;
		arg.path = "tar";
		arg.argv = tar_argv;
		if (wait_fork(unpack, &arg) != EXIT_SUCCESS) {
			perror("wait_fork(tar)");
			return EXIT_FAILURE;
		}
	}

	// isolate, fork and execute

	if (unshare(CLONE_NEWUSER | CLONE_NEWPID) != 0) {
		perror("unshare");
		return EXIT_FAILURE;
	}

	ExecvArgs arg;
	arg.path = argv[3];
	arg.argv = &argv[4];

	return wait_fork(isolate, &arg);
}