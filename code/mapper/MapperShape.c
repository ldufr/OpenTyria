#pragma once

// The walkable area of the maps for the window's map. It's the path data of
// the map file in Gw.dat (or Gw.snapshot) that the server reads too
// (GmImportMap). The Guild Wars folder is the one picked in the launcher or
// the first usual install folder.

typedef struct MapperShapes {
    bool           opened;
    bool           open_failed;
    char           open_error[256];
    FileArchiveSet archives;
} MapperShapes;

static MapperShapes g_MapperShapes;

// Opens the game's archives the first time.
static bool MapperShape_OpenArchives(void)
{
    MapperShapes *shapes = &g_MapperShapes;
    if (shapes->opened || shapes->open_failed) {
        return shapes->opened;
    }

    char dir[LAUNCHER_PATH_MAX] = {0};
    bool found = false;
    if (Db_GetSetting(Db_DefaultPath(), DB_SETTING_DATA_DIR, dir, sizeof(dir), &found) != 0 || !found) {
        dir[0] = 0;
    }
    if (dir[0] == 0) {
        Launcher_FindDataFolder(dir, sizeof(dir));
    }
    if (dir[0] == 0) {
        shapes->open_failed = true;
        stbsp_snprintf(shapes->open_error, sizeof(shapes->open_error),
            "The Guild Wars folder isn't known. Pick it in the OpenTyria launcher.");
        return false;
    }

    char dat[LAUNCHER_PATH_MAX], snapshot[LAUNCHER_PATH_MAX];
    Launcher_JoinPath(dat, sizeof(dat), dir, "Gw.dat");
    Launcher_JoinPath(snapshot, sizeof(snapshot), dir, "Gw.snapshot");
    // Gw.dat first so its files override the snapshot like in GameSrv.c.
    const char *paths[] = { dat, snapshot };
    if (FaSetOpen(&shapes->archives, paths, ARRAY_SIZE(paths)) != 0) {
        shapes->open_failed = true;
        stbsp_snprintf(shapes->open_error, sizeof(shapes->open_error), "Couldn't read Gw.dat or Gw.snapshot in '%s'", dir);
        return false;
    }
    shapes->opened = true;
    return true;
}

// Reads the walkable area of `map_file_id` into a new shape. Never NULL unless
// out of memory. The shape has an error when it couldn't be read.
static MapperShape* MapperShape_Load(uint32_t map_file_id)
{
    MapperShape *shape = calloc(1, sizeof(*shape));
    if (shape == NULL) {
        return NULL;
    }
    shape->map_file_id = map_file_id;
    if (!MapperShape_OpenArchives()) {
        stbsp_snprintf(shape->error, sizeof(shape->error), "%s", g_MapperShapes.open_error);
        return shape;
    }

    array_uint8_t content = {0};
    if (FaSetGetFile(&g_MapperShapes.archives, map_file_id, &content) != 0) {
        stbsp_snprintf(shape->error, sizeof(shape->error), "Map file %u isn't in the game's files", (unsigned)map_file_id);
        array_free(&content);
        return shape;
    }
    GmMapContext context = {0};
    int err = GmImportMap(&context, (slice_uint8_t) { .ptr = content.ptr, .len = content.len });
    array_free(&content);
    if (err != 0) {
        stbsp_snprintf(shape->error, sizeof(shape->error), "Couldn't read the paths of map file %u", (unsigned)map_file_id);
        GmMapContext_Free(&context);
        return shape;
    }

    MapperTrap *traps = NULL;
    PathStaticData *data = &context.path.static_data;
    shape->min_x = shape->min_y = FLT_MAX;
    shape->max_x = shape->max_y = -FLT_MAX;
    for (size_t idx = 0; idx < data->planes.len; ++idx) {
        const PathPlane *plane = &data->planes.ptr[idx];
        for (size_t jdx = 0; jdx < plane->trapezoids.len; ++jdx) {
            const PathTrapezoid *src = &plane->trapezoids.ptr[jdx];
            MapperTrap trap = { src->yt, src->yb, src->xtl, src->xtr, src->xbl, src->xbr, (uint32_t)idx };
            stbds_arrput(traps, trap);
            shape->min_x = fminf(shape->min_x, fminf(trap.xtl, trap.xbl));
            shape->max_x = fmaxf(shape->max_x, fmaxf(trap.xtr, trap.xbr));
            shape->min_y = fminf(shape->min_y, fminf(trap.yt, trap.yb));
            shape->max_y = fmaxf(shape->max_y, fmaxf(trap.yt, trap.yb));
        }
    }
    shape->n_planes = (uint32_t)data->planes.len;
    GmMapContext_Free(&context);

    shape->n_traps = (uint32_t)stbds_arrlenu(traps);
    shape->traps = traps;
    if (shape->n_traps == 0) {
        stbsp_snprintf(shape->error, sizeof(shape->error), "Map file %u has no walkable area", (unsigned)map_file_id);
    }
    return shape;
}
