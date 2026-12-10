/*
 * Copyright (c) 2018-2026, Rauli Laine
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/*
 * WebKitGTK execs WebKitWebProcess and friends from a path compiled into
 * libwebkitgtk. Release builds ignore WEBKIT_EXEC_PATH, so this library is
 * preloaded into the AppImage and redirects that path into $APPDIR.
 */

#define _GNU_SOURCE

#include <dlfcn.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char*
map_path(const char* path, char* buf, size_t buflen)
{
  const char* appdir;
  const char* marker = "/webkitgtk-6.0";
  const char* hit;
  size_t appdir_len;
  size_t marker_len;

  if (path == NULL || path[0] != '/')
  {
    return path;
  }

  appdir = getenv("APPDIR");
  if (appdir == NULL || appdir[0] == '\0')
  {
    return path;
  }

  appdir_len = strlen(appdir);
  if (strncmp(path, appdir, appdir_len) == 0 && path[appdir_len] == '/')
  {
    return path;
  }

  hit = strstr(path, marker);
  if (hit == NULL)
  {
    return path;
  }

  /* marker begins with '/', so a match is already on a path boundary. */
  marker_len = strlen(marker);
  if (hit[marker_len] != '\0' && hit[marker_len] != '/')
  {
    return path;
  }

  if ((size_t)snprintf(buf, buflen, "%s/usr/lib/webkitgtk-6.0%s", appdir, hit + marker_len) >= buflen)
  {
    return path;
  }

  if (getenv("SELAIN_WEBKIT_REDIRECT_DEBUG") != NULL)
  {
    fprintf(stderr, "selain-webkit-redirect: %s -> %s\n", path, buf);
  }

  return buf;
}

static char**
map_argv(const char* mapped, char* const argv[], char** storage, size_t nstorage)
{
  size_t i;

  if (argv == NULL || mapped == NULL || argv[0] == NULL)
  {
    return (char**)argv;
  }
  if (strstr(argv[0], "/webkitgtk-6.0") == NULL)
  {
    return (char**)argv;
  }

  for (i = 0; argv[i] != NULL; ++i)
  {
    if (i + 1 >= nstorage)
    {
      return (char**)argv;
    }
    storage[i] = argv[i];
  }
  storage[i] = NULL;
  storage[0] = (char*)mapped;

  return storage;
}

int
execve(const char* pathname, char* const argv[], char* const envp[])
{
  static int (*real_execve)(const char*, char* const[], char* const[]) = NULL;
  char buf[4096];
  char* storage[64];
  const char* mapped;

  if (real_execve == NULL)
  {
    real_execve = dlsym(RTLD_NEXT, "execve");
  }

  mapped = map_path(pathname, buf, sizeof buf);
  return real_execve(mapped, map_argv(mapped, argv, storage, 64), envp);
}

int
execv(const char* pathname, char* const argv[])
{
  static int (*real_execv)(const char*, char* const[]) = NULL;
  char buf[4096];
  char* storage[64];
  const char* mapped;

  if (real_execv == NULL)
  {
    real_execv = dlsym(RTLD_NEXT, "execv");
  }

  mapped = map_path(pathname, buf, sizeof buf);
  return real_execv(mapped, map_argv(mapped, argv, storage, 64));
}

int
execvp(const char* file, char* const argv[])
{
  static int (*real_execvp)(const char*, char* const[]) = NULL;
  char buf[4096];
  char* storage[64];
  const char* mapped;

  if (real_execvp == NULL)
  {
    real_execvp = dlsym(RTLD_NEXT, "execvp");
  }

  mapped = map_path(file, buf, sizeof buf);
  return real_execvp(mapped, map_argv(mapped, argv, storage, 64));
}

int
execvpe(const char* file, char* const argv[], char* const envp[])
{
  static int (*real_execvpe)(const char*, char* const[], char* const[]) = NULL;
  char buf[4096];
  char* storage[64];
  const char* mapped;

  if (real_execvpe == NULL)
  {
    real_execvpe = dlsym(RTLD_NEXT, "execvpe");
  }

  mapped = map_path(file, buf, sizeof buf);
  return real_execvpe(mapped, map_argv(mapped, argv, storage, 64), envp);
}

int
posix_spawn(
  pid_t* pid,
  const char* path,
  const posix_spawn_file_actions_t* file_actions,
  const posix_spawnattr_t* attrp,
  char* const argv[],
  char* const envp[]
)
{
  static int (*real_posix_spawn)(
    pid_t*,
    const char*,
    const posix_spawn_file_actions_t*,
    const posix_spawnattr_t*,
    char* const[],
    char* const[]
  ) = NULL;
  char buf[4096];
  char* storage[64];
  const char* mapped;

  if (real_posix_spawn == NULL)
  {
    real_posix_spawn = dlsym(RTLD_NEXT, "posix_spawn");
  }

  mapped = map_path(path, buf, sizeof buf);
  return real_posix_spawn(
    pid,
    mapped,
    file_actions,
    attrp,
    map_argv(mapped, argv, storage, 64),
    envp
  );
}

int
posix_spawnp(
  pid_t* pid,
  const char* file,
  const posix_spawn_file_actions_t* file_actions,
  const posix_spawnattr_t* attrp,
  char* const argv[],
  char* const envp[]
)
{
  static int (*real_posix_spawnp)(
    pid_t*,
    const char*,
    const posix_spawn_file_actions_t*,
    const posix_spawnattr_t*,
    char* const[],
    char* const[]
  ) = NULL;
  char buf[4096];
  char* storage[64];
  const char* mapped;

  if (real_posix_spawnp == NULL)
  {
    real_posix_spawnp = dlsym(RTLD_NEXT, "posix_spawnp");
  }

  mapped = map_path(file, buf, sizeof buf);
  return real_posix_spawnp(
    pid,
    mapped,
    file_actions,
    attrp,
    map_argv(mapped, argv, storage, 64),
    envp
  );
}
