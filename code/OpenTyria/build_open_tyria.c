#ifndef STRICT
# define STRICT
#endif

#ifndef NOMINMAX
# define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
# define WIN32_LEAN_AND_MEAN
#endif

#define _CRT_SECURE_NO_WARNINGS


#define PLATFORM_WINDOWS 0
#define PLATFORM_LINUX   0

#ifdef _WIN32
# pragma warning(disable: 4201) // nonstandard extension used: nameless struct/union
# pragma warning(disable: 4214) // nonstandard extension used: bit field types other than int
# pragma warning(disable: 4204) // nonstandard extension used: non-constant aggregate initializer
# pragma comment(lib, "Ws2_32.lib")
# include <windows.h>
# include <winsock2.h>
# include <ws2tcpip.h>
# include <bcrypt.h>
# include <winternl.h>
# include <shlobj.h>
# undef PLATFORM_WINDOWS
# define PLATFORM_WINDOWS 1
#else // _WIN32
# include <unistd.h>
# include <fcntl.h>
# include <sys/wait.h>
# include <pthread.h>
# include <sys/socket.h>
# include <sys/epoll.h>
# include <netinet/in.h>
# include <arpa/inet.h>
# include <netdb.h>
# include <poll.h>
# include <errno.h>
# include <dirent.h>
# include <sys/stat.h>
# undef PLATFORM_LINUX
# define PLATFORM_LINUX 1
#endif

#include <assert.h>
#include <inttypes.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <mbedtls/bignum.h>
#include <mbedtls/chacha20.h>

#define STB_DS_IMPLEMENTATION
#include "stb_ds.h"

#include "sqlite3.h"

// Compiled on its own (see the Makefile). Gzip for the database backups.
#define MINIZ_NO_ARCHIVE_APIS
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include "../../deps/miniz-3.0.2/miniz.h"

// arc4 was ported from mbedtls when they removed the implementation.
#include "arc4.h"
#include "arc4.c"

#include "version.h"
#include "macros.h"
#include "helper.c"
#include "int.h"

#include "endian.h"
#include "GmUuid.h"
#include "array.h"
#include "slice.h"
#include "bitmap.h"

#define STB_SPRINTF_IMPLEMENTATION
#include "stb_sprintf.h"

#include "errors.h"
#include "json.h"

#include "stream.h"
#include "iocp.h"
#include "sys.h"
#include "logs.h"
#include "random.h"
#include "network.h"

#include "DbSchema.h"

#include "GmDefs.h"
#include "GmErrors.h"
#include "GmIdTable.h"
#include "GmColors.h"
#include "GmMath.h"

#include "GmMaps.h"
#include "GmCinematics.h"
#include "GmMapsConfig.h"
#include "GmStory.h"
#include "GmTitles.h"
#include "GmAgentProperties.h"
#include "GmAttributes.h"

#include "opcodes.h"
#include "msgdefs.h"
#include "msgnames.h"
#include "GameMsg.h"

#include "GmChar.h"
#include "GmChat.h"
#include "GmFriend.h"
#include "GmMap.h"
#include "GmPathHeap.h"
#include "GmPaths.h"
#include "GmInventory.h"
#include "GmPlayer.h"
#include "GmAgent.h"
#include "GmItem.h"
#include "GmParty.h"
#include "GmText.h"
#include "GmTitleConstData.h"
#include "GmDefaultArmors.h"
#include "GmMapDataImport.h"

#include "FaArchive.h"
#include "FaCompress.h"

#include "Db.h"

#include "msgpack.h"
#include "msgdump.h"
#include "msgtrace.h"
#include "proto.h"

#include "CtrlConn.h"
#include "GameSrv.h"
#include "GmMapPopulation.h"
#include "GmStorySrv.h"
#include "GmLoot.h"
#include "GmCombat.h"
#include "GmSkills.h"
#include "GmLevel.h"
#include "GmMapManifests.h"
#include "GmMapManifest.h"

#include "AuthMsg.h"
#include "AuthSrv.h"

#include "array.c"
#include "json.c"
#include "AuthSrvCtrl.c"
#include "AuthSrv.c"
#include "Db.c"
#include "CtrlConn.c"
#include "FaArchive.c"
#include "FaCompress.c"
#include "GameSrv.c"
#include "GmAgent.c"
#include "GmChar.c"
#include "GmChat.c"
#include "GmDefaultArmors.c"
#include "GmInventory.c"
#include "GmItem.c"
#include "GmMapDataImport.c"
#include "GmMapPopulation.c"
#include "GmMapManifest.c"
#include "GmStory.c"
#include "GmLoot.c"
#include "GmCombat.c"
#include "GmSkills.c"
#include "GmLevel.c"
#include "GmParty.c"
#include "GmPathHeap.c"
#include "GmPaths.c"
#include "GmPlayer.c"
#include "GmTitleConstData.c"
#include "GmText.c"
#include "iocp.c"
#include "int.c"
#include "logs.c"
#include "msgdefs.c"
#include "msgpack.c"
#include "msgdump.c"
#include "msgtrace.c"
#include "network.c"
#include "random.c"
#include "stream.c"

#if PLATFORM_WINDOWS
#include "win32/iocp_win32.c"
#include "win32/sys_win32.c"
#elif PLATFORM_LINUX
#include "linux/iocp_linux.c"
#include "linux/sys_linux.c"
#else
#error "Unknown platform"
#endif

// Launcher: the setup GUI and the tools that replaced the Python scripts.
#include "launcher/Launcher.h"
#include "launcher/DhmKeys.c"
// Before WebGate.c which reads the login message.
#include "launcher/DbSettings.c"
#include "launcher/HttpGet.c"
#include "launcher/PatchGw.c"
#include "launcher/WebGate.c"
#include "launcher/DbMigrate.c"
#include "launcher/DbServers.c"
#include "launcher/DbBackup.c"
#include "launcher/DbLogs.c"
#include "launcher/Server.c"
#include "launcher/Launcher.c"
#include "launcher/Servers.c"
#include "launcher/GenMsgNames.c"

#if PLATFORM_WINDOWS
// The Linux GUI (gui/gui_gtk.c) is its own translation unit, see the Makefile.
#include "gui/gui_win32.c"
#include "retools/retools.c"
#endif

// The mapper (code/mapper) includes this file for everything but main.
#if !defined(COMPILE_TESTS) && !defined(OPENTYRIA_NO_MAIN)
#include "main.c"
#endif

#if defined(COMPILE_TESTS)
#include "tests.c"

#endif
