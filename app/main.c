#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdlib.h>

// Usage: your_docker.sh run <image> <command> <arg1> <arg2> ...
int main(int argc, char *argv[]) {
	// Disable output buffering
	setbuf(stdout, NULL);
 	setbuf(stderr, NULL);

	// You can use print statements as follows for debugging, they'll be visible when running tests.
	//printf("Logs from your program will appear here!\n");

	// Uncomment this block to pass the first stage
	//
	char *command = argv[3];
	int child_pid = fork();
	if (child_pid == -1) {
	    //printf("Error forking!");
	    return 1;
	}

	if (child_pid == 0) {
		   // Replace current program with calling program
	    execv(command, &argv[3]);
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
