// Linux front end used when building without GTK (`make NO_GUI=1`).

#include <stdio.h>

#include "../launcher/Launcher.h"

int Gui_Run(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    fprintf(stderr,
        "This OpenTyria was built without the GUI (NO_GUI=1).\n"
        "Use the subcommands instead, see `OpenTyria help`.\n");
    return 1;
}
