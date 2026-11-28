#pragma once

// The version of OpenTyria. Change it here only: the launcher shows it and
// everything else that needs it reads it from here.
#define OPENTYRIA_VERSION_MAJOR 0
#define OPENTYRIA_VERSION_MINOR 1
#define OPENTYRIA_VERSION_PATCH 0

#define OPENTYRIA_VERSION_STR_(x) #x
#define OPENTYRIA_VERSION_STR(x)  OPENTYRIA_VERSION_STR_(x)
// For example "0.1.0".
#define OPENTYRIA_VERSION                          \
    OPENTYRIA_VERSION_STR(OPENTYRIA_VERSION_MAJOR) "." \
    OPENTYRIA_VERSION_STR(OPENTYRIA_VERSION_MINOR) "." \
    OPENTYRIA_VERSION_STR(OPENTYRIA_VERSION_PATCH)
