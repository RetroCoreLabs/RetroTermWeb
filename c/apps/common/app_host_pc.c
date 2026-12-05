/*
 * app_host_pc.c - app_host.h for the PC programs ndterm and ndtermx: the settings file on disk
 * (settings_file.c), --feed from a file and the MCP server over TCP (mcp.c).
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 RetroTerm Contributors
 */
#include "app_host.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "mcp.h"
#include "settings_file.h"

void app_host_settings_load(App *app, AppSettings *settings, char *error, size_t cap)
{
    if (settings_path(app->program, app->settings_file, sizeof app->settings_file) != 0)
    {
        app->settings_file[0] = '\0'; /* no home folder: the settings are not kept */
        return;
    }
    (void)settings_load(settings, app->settings_file, error, cap); /* bad lines left out */
}

int app_host_settings_save(App *app, const AppSettings *settings)
{
    if (app->settings_file[0] == '\0')
    {
        return 0; /* not kept in this run, as app_host_settings_load found */
    }
    return settings_save(settings, app->settings_file);
}

int app_host_feed(App *app, const char *path, char *error, size_t cap)
{
    uint8_t buf[4096];
    size_t got = 0u;
    FILE *file = fopen(path, "rb");

    if (file == NULL)
    {
        (void)snprintf(error, cap, "--feed: %s can not be read", path);
        return -1;
    }
    do
    {
        got = fread(buf, 1u, sizeof buf, file);
        rt_term_feed(app->session.term, buf, got);
    } while (got == sizeof buf);
    const bool failed = (ferror(file) != 0);

    (void)fclose(file); /* read only: nothing is lost if this fails */
    if (failed)
    {
        (void)snprintf(error, cap, "--feed: reading %s failed", path);
        return -1;
    }
    return 0;
}

int app_host_start(App *app, const AppOptions *options, char *error, size_t cap)
{
    if (options->mcp_port == 0)
    {
        return 0;
    }
    app->mcp = malloc(sizeof *app->mcp);
    if (app->mcp == NULL)
    {
        (void)snprintf(error, cap, "out of memory");
        return -1;
    }
    if (mcp_open(app->mcp, options->mcp_port, error, cap) != 0)
    {
        free(app->mcp);
        app->mcp = NULL;
        return -1;
    }
    return 0;
}

void app_host_poll(App *app, uint64_t now_ms)
{
    mcp_poll(app->mcp, app, now_ms); /* NULL: no server, nothing to do */
}

int app_host_mcp_port(const App *app)
{
    return (app->mcp != NULL) ? app->mcp->port : 0;
}

void app_host_stop(App *app)
{
    mcp_close(app->mcp);
    free(app->mcp);
    app->mcp = NULL;
}
