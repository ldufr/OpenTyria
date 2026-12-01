// Linux front end of the mapper used when building without GTK
// (`make NO_GUI=1 mapper-linux`).

#include <stdio.h>

#include "Mapper.h"

int Gui_MapperRun(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    fprintf(stderr,
        "This mapper was built without the GUI (NO_GUI=1).\n"
        "Use `Mapper replay` instead, see `Mapper help`.\n");
    return 1;
}
