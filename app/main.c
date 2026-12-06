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
	const ExecvArgs* args = arg;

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
	char* image = strtok(argv[2], ":"); // intentionally ignore version for now
	char** layers = download_layers(image, layers_dir, &layers_count);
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

	IsolateArgs arg;
	arg.path = argv[3];
	arg.argv = &argv[3];
	arg.container_root = container_root;

	return wait_fork(isolate, &arg);
}