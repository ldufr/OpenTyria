// Unity build of the mapper (see Mapper.h). It's OpenTyria without its main
// plus the files of this folder. The Linux window (gui_gtk.c) is its own
// translation unit like the launcher's, see the Makefile.

#define OPENTYRIA_NO_MAIN
#define OPENTYRIA_NO_SQLITE_SHELL
#include "../OpenTyria/build_open_tyria.c"

#include <float.h>
#include <setjmp.h>

#include "Mapper.h"
#include "GenMapPopulation.c"
#include "MapperText.c"
#include "MapperArchive.c"
#include "MapperCinematics.c"
#include "MapperEvents.c"
#include "MapperQuests.c"
#include "MapperSkills.c"
#include "MapperMobs.c"
#include "MapperWorld.c"
#include "MapperCore.c"
#include "MapperShape.c"
#include "MapperTracer.c"
#include "Mapper.c"
#include "MapperExtract.c"
#include "MapperTrace.c"

#if PLATFORM_WINDOWS
#include "gui_win32.c"
#endif

#include "main.c"
