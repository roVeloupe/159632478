// su.c - setuid-root wrapper for uid 10033 (com.dshwatch); no caps needed
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char** argv) {
    uid_t uid = getuid();
    if (uid != 0 && uid != 10033) {
        fprintf(stderr, "su: permission denied (uid=%u)\n", (unsigned)uid);
        return 1;
    }
    if (geteuid() != 0) {
        fprintf(stderr, "su: not setuid (euid=%u)\n", (unsigned)geteuid());
        return 1;
    }
    setresgid(0, 0, 0);  // best effort (egid not setuid-elevated)
    setresuid(0, 0, 0);  // allowed: all three targets == current euid(0)
    if (argc >= 3 && strcmp(argv[1], "-c") == 0) {
        execl("/system/bin/sh", "sh", "-c", argv[2], (char*)NULL);
    } else if (argc >= 2) {
        execv(argv[1], argv + 1);
    } else {
        execl("/system/bin/sh", "sh", (char*)NULL);
    }
    perror("su: exec");
    return 127;
}
