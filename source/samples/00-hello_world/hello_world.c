#include <Windows.h>
#include "shared_lib.h"

void entry(void)
{
    print("Hello World!\n");

    ExitProcess(0);
}
