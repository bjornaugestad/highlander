#include "isam.h"
#include <errno.h>
#ifndef NDEBUG
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>

#ifdef CHECK_ISAM
static void check_env(void)
{
    struct isam_env *env = NULL;
    if (!isam_env_open(".", &env)) {
        perror("isam_env_open");
        exit(EXIT_FAILURE);
    }
    if (env == NULL) {
        fprintf(stderr, "isam_env_open: NULL environment\n");
        exit(EXIT_FAILURE);
    }
    if (!isam_env_close(env)) {
        perror("isam_env_close");
        exit(EXIT_FAILURE);
    }
    puts("ISAM environment lifecycle: OK");
}

#ifndef NDEBUG
static void check_env_assertions(void)
{
    for (unsigned int i = 0; i < 4; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            exit(EXIT_FAILURE);
        }
        if (pid == 0) {
            const struct rlimit limit = {0, 0};
            struct isam_env *env = NULL;
            if (setrlimit(RLIMIT_CORE, &limit) != 0)
                _exit(EXIT_FAILURE);
            status_t result;
            switch (i) {
            case 0: result = isam_env_open(NULL, &env); break;
            case 1: result = isam_env_open("", &env); break;
            case 2: result = isam_env_open(".", NULL); break;
            default: result = isam_env_close(NULL); break;
            }
            _exit(result == success ? EXIT_SUCCESS : EXIT_FAILURE);
        }
        int status;
        pid_t waited;
        do {
            waited = waitpid(pid, &status, 0);
        } while (waited < 0 && errno == EINTR);
        if (waited != pid || !WIFSIGNALED(status) ||
            WTERMSIG(status) != SIGABRT) {
            fprintf(stderr, "environment assertion %u: expected SIGABRT\n", i);
            exit(EXIT_FAILURE);
        }
    }
    puts("ISAM environment assertions: OK");
}
#endif

int main(void)
{
    check_env();
#ifndef NDEBUG
    check_env_assertions();
#endif
    return EXIT_SUCCESS;
}
#endif
