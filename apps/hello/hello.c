/* hello.c - first C program for ELKS on the Unisys ICON */
#include <stdio.h>
#include <time.h>
#include <sys/utsname.h>

int main(int argc, char **argv)
{
    struct utsname u;
    time_t now = time(NULL);

    uname(&u);
    printf("Hello from %s %s on the Unisys ICON!\n", u.sysname, u.release);
    printf("The ICON's clock says %s", ctime(&now));
    for (int i = 1; i < argc; i++)
        printf("arg %d: %s\n", i, argv[i]);
    return 0;
}
