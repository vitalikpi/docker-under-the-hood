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

char* get_token(char* image) {
	CharBuf small_buf = { 0 };
	CURL *curl;

	CURLcode result = curl_global_init(CURL_GLOBAL_ALL);
	if(result != CURLE_OK) {
		return NULL;
	}



	curl = curl_easy_init();

	if (curl == NULL) {
		goto finally_global;
	}

	curl_easy_setopt(curl, CURLOPT_URL, "https://auth.docker.io/token?service=registry.docker.io&scope=repository:library/busybox:pull");
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, buf_append);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&small_buf);
	result = curl_easy_perform(curl);

	if(result != CURLE_OK) {
		fprintf(stderr, "curl_easy_perform() failed: %s\n",
				curl_easy_strerror(result));
		goto finally_easy;
	}

	long response_code;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
	if(result != CURLE_OK) {
		fprintf(stderr, "curl_easy_getinfo() failed: %s\n",
				curl_easy_strerror(result));
		goto finally_easy;
	}

	if (response_code != 200) {
		fprintf(stderr, "response code is: %d\n", response_code);
		goto finally_easy;
	}

	cJSON* root = cJSON_Parse(small_buf.str);
	if (root == NULL) {
		fprintf(stderr, "can't parse JSON: %s\n", small_buf.str);
		goto finally_clean_body;
	}

	cJSON* token_element = cJSON_GetObjectItem(root, "token");
	if (token_element == NULL) {
		fprintf(stderr, "can't get token from JSON: %s\n", small_buf.str);
		goto finally_clean_body;
	}

	char* token_str = cJSON_GetStringValue(token_element);
	if (token_element == NULL) {
		fprintf(stderr, "can't get token string from JSON: %s\n", small_buf.str);
		goto finally_clean_body;
	}




	/* always cleanup */
	cJSON_Delete(root);
finally_clean_body:
	free(small_buf.str);
finally_easy:
	curl_easy_cleanup(curl);
finally_global:
	curl_global_cleanup();
	return token_str;
}

int download_layers(char* image) {

}

// Usage: your_docker.sh run <image> <command> <arg1> <arg2> ...
int main(int argc, char *argv[]) {
	// Disable output buffering
	setbuf(stdout, NULL);
 	setbuf(stderr, NULL);

	download_layers(argv[2]);

	if (unshare(CLONE_NEWUSER | CLONE_NEWPID) != 0) {
		perror("unshare");
		return EXIT_FAILURE;
	}

	char *command = argv[3];
	int child_pid = fork();

	if (child_pid == -1) {
	    //printf("Error forking!");
	    return 1;
	}

	if (child_pid == 0) {
		// 1. create a temp dir
		char* temp_dir_templ = "/tmp/mydocker.XXXXXX";
		char container_root[strlen(temp_dir_templ)];
		strcpy(container_root, temp_dir_templ);
		if (mkdtemp(container_root) == NULL) {
			return EXIT_FAILURE;
		}

		// 2. create a chain of dirs in that tmp dir;
		char exe_path[strlen(argv[3])]; // this string will be consumed by strtok
		strcpy(exe_path, argv[3]);
		char* exe_path_ptr = &exe_path[0];

		char container_path[sizeof(container_root) + strlen(exe_path)];
		strcpy(container_path, container_root);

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

		int source_file = open(argv[3], O_RDONLY);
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
		if (chdir(container_root) != 0) {
			perror("chdir");
			return EXIT_FAILURE;
		}


		// 6. chroot;
		if (chroot(container_root) != 0) {
			perror("chroot");
			return EXIT_FAILURE;
		}

		// 7. exec - Replace current program with calling program
		if (execv(command, &argv[3]) == -1) {
			perror("execv");
		}
	} else {
		int wstatus;
		pid_t w;

		do {
			w = waitpid(child_pid, &wstatus, WUNTRACED | WCONTINUED);
			if (w == -1) {
				perror("waitpid");
				exit(EXIT_FAILURE);
			}

			if (WIFEXITED(wstatus)) {
				exit(WEXITSTATUS(wstatus));
				printf("exited, status=%d\n", WEXITSTATUS(wstatus));
			} else if (WIFSIGNALED(wstatus)) {
				printf("killed by signal %d\n", WTERMSIG(wstatus));
			} else if (WIFSTOPPED(wstatus)) {
				printf("stopped by signal %d\n", WSTOPSIG(wstatus));
			} else if (WIFCONTINUED(wstatus)) {
				printf("continued\n");
			}
		} while (!WIFEXITED(wstatus) && !WIFSIGNALED(wstatus));
		exit(EXIT_SUCCESS);
	}

	return 0;
}