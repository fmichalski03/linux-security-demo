#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <seccomp.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <unistd.h>

enum profile { DEFAULT, NO_SOCKETS, LOCAL_ONLY };
enum result { OK, BLOCKED, ERROR };

struct operation {
    const char *name;
    int error;
};

static int install_filter(enum profile profile)
{
    if (profile == DEFAULT)
        return 0;

    scmp_filter_ctx ctx = seccomp_init(SCMP_ACT_ALLOW); // inicjalizacja filtra z denylist 
    if (ctx == NULL)
        return -ENOMEM;

    int rc;
    if (profile == NO_SOCKETS) {
        // zablokuj kazde wywołanie socket()
        rc = seccomp_rule_add(ctx, SCMP_ACT_ERRNO(EPERM),
                              SCMP_SYS(socket), 0);
    } else {
        // zablokuj wszystkie wywołania socket() poza socket(AF_UNIX, ...)
        rc = seccomp_rule_add(ctx, SCMP_ACT_ERRNO(EPERM),
                              SCMP_SYS(socket), 1,
                              SCMP_A0(SCMP_CMP_NE, AF_UNIX, 0)); // sprawdzamy piewrszy argument sycalla, jesli nie jest AF_UNIX to blokujemy
    }
    
    // no new privileges - pozwala na instalacje bez roota
    if (rc == 0 && prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) == -1)
        rc = -errno;
    if (rc == 0)
        rc = seccomp_load(ctx);  // zainstalowanie filtra w kernelu

    seccomp_release(ctx);  // zwolnienie zasobów filtra ale zainstalowany filtr pozostaje aktywny w kernelu
    return rc;
}

// Testowanie odczytu pliku /etc/os-release, który powinien być dostępny w każdym systemie Linux
static int test_file_read(void)
{
    int fd = openat(AT_FDCWD, "/etc/os-release", O_RDONLY | O_CLOEXEC);
    if (fd == -1)
        return errno;

    char buffer[128];
    ssize_t n;
    do {
        n = read(fd, buffer, sizeof buffer);
    } while (n == -1 && errno == EINTR);
    int error = n < 0 ? errno : (n == 0 ? EIO : 0);
    close(fd);
    return error;
}

static int test_terminal_write(void)
{
    const char msg[] = "  write(): test message reached stdout\n";
    size_t written = 0;
    while (written < sizeof msg - 1) {
        ssize_t n = write(STDOUT_FILENO, msg + written,
                          sizeof msg - 1 - written);
        if (n == -1 && errno == EINTR)
            continue;
        if (n <= 0)
            return n == -1 ? errno : EIO;
        written += (size_t)n;
    }
    return 0;
}

static int test_socket(int domain)
{
    int fd = socket(domain, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd == -1)
        return errno;
    close(fd);
    return 0;
}

static enum result classify(int error)
{
    if (error == 0)
        return OK;
    if (error == EPERM)
        return BLOCKED;
    return ERROR;
}

static const char *result_name(enum result r)
{
    return r == OK ? "OK" : (r == BLOCKED ? "BLOCKED" : "ERROR");
}

static void show_result(struct operation op, enum result r, bool color)
{
    const char *start = !color ? "" : (r == OK ? "\033[32m" : "\033[31m");
    const char *end = color ? "\033[0m" : "";
    printf("%-20s %s%-8s%s", op.name, start, result_name(r), end);
    if (op.error == EPERM)
        printf(" (EPERM: %s)", strerror(op.error));
    else if (op.error != 0)
        printf(" (errno=%d: %s)", op.error, strerror(op.error));
    putchar('\n');
}

static void usage(const char *program)
{
    printf("Usage: %s --profile {default|no-sockets|local-only}\n", program);
}

int main(int argc, char **argv)
{
    enum profile profile;
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        usage(argv[0]);
        return EXIT_SUCCESS;
    }
    if (argc != 3 || strcmp(argv[1], "--profile") != 0) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (strcmp(argv[2], "default") == 0)
        profile = DEFAULT;
    else if (strcmp(argv[2], "no-sockets") == 0)
        profile = NO_SOCKETS;
    else if (strcmp(argv[2], "local-only") == 0)
        profile = LOCAL_ONLY;
    else {
        fprintf(stderr, "Unknown profile: %s\n", argv[2]);
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    const bool color = isatty(STDOUT_FILENO) && getenv("NO_COLOR") == NULL;
    int before = prctl(PR_GET_SECCOMP, 0L, 0L, 0L, 0L);
    int rc = install_filter(profile);
    if (rc < 0) {
        fprintf(stderr, "Cannot install seccomp filter: %s (%d)\n",
                strerror(-rc), -rc);
        return EXIT_FAILURE;
    }
    int after = prctl(PR_GET_SECCOMP, 0L, 0L, 0L, 0L);

    printf("\n=============================================\n");
    printf("LINUX SECCOMP DEMO | profile: %s\n", argv[2]);
    printf("Seccomp mode: %d -> %d (0=off, 2=filter)\n", before, after);
    printf("---------------------------------------------\n");
    if (profile != DEFAULT && after != 2) {
        fprintf(stderr, "Expected seccomp filter mode, got %d\n", after);
        return EXIT_FAILURE;
    }

    struct operation ops[] = {
        {"FILE_READ", test_file_read()},
        {"TERMINAL_WRITE", test_terminal_write()},
        {"IPV4_SOCKET", test_socket(AF_INET)},
        {"UNIX_SOCKET", test_socket(AF_UNIX)}
    };
    const enum result expected[] = {
        OK, OK, profile == DEFAULT ? OK : BLOCKED,
        profile == NO_SOCKETS ? BLOCKED : OK
    };
    const size_t count = sizeof ops / sizeof ops[0];
    size_t ok = 0, blocked = 0, errors = 0;
    bool matches = true;
    for (size_t i = 0; i < count; ++i) {
        enum result r = classify(ops[i].error);
        show_result(ops[i], r, color);
        if (r == OK) ++ok;
        else if (r == BLOCKED) ++blocked;
        else ++errors;
        if (r != expected[i]) matches = false;
    }
    printf("---------------------------------------------\n");
    printf("Successful: %zu/%zu | Blocked: %zu/%zu | Errors: %zu\n",
           ok, count, blocked, count, errors);
    printf("Expected behavior: %s\n", matches ? "PASS" : "FAIL");
    printf("=============================================\n");
    return matches ? EXIT_SUCCESS : EXIT_FAILURE;
}
