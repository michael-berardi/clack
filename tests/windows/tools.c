/* What the trust suite's programs start on Unix, as far as it needs them: echo, cat, sleep, env, pwd, true and false, by the name it is called. */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
int main(int argc, char **argv, char **envp) {
    char *name = strrchr(argv[0], '\\'), *slash = strrchr(name ? name : argv[0], '/'); name = slash ? slash + 1 : name ? name + 1 : argv[0];
    _setmode(0, _O_BINARY); _setmode(1, _O_BINARY);
    if (!strncmp(name, "echo", 4)) { for (int i = 1; i < argc; ++i) printf(i > 1 ? " %s" : "%s", argv[i]); putchar('\n'); }
    else if (!strncmp(name, "cat", 3)) {
        char b[4096]; int n;
        for (int i = argc > 1; i < argc; ++i) {
            int fd = i ? _open(argv[i], _O_RDONLY | _O_BINARY) : 0;
            if (fd < 0) { fprintf(stderr, "cat: %s: No such file or directory\n", argv[i]); return 1; }
            while ((n = _read(fd, b, sizeof b)) > 0) if (_write(1, b, (unsigned)n) != n) return 1;
        }
    } else if (!strncmp(name, "sleep", 5)) Sleep((DWORD)(atof(argc > 1 ? argv[1] : "0") * 1000));
    else if (!strncmp(name, "env", 3)) { for (; *envp; ++envp) puts(*envp); }
    else if (!strncmp(name, "pwd", 3)) { char at[1024]; GetCurrentDirectoryA(sizeof at, at); puts(at); }
    else return strncmp(name, "true", 4) != 0;
    return 0;
}
