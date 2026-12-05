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
#include "hub.h"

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

static int unpack(void* arg) {
	ExecvArgs* args = arg;

	if (execvp(args->path, args->argv) == -1) {
		perror("unpack.execv");
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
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