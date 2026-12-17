/*
   +----------------------------------------------------------------------+
   | PHP Version 5                                                        |
   +----------------------------------------------------------------------+
   | Copyright (c) 1997-2016 The PHP Group                                |
   +----------------------------------------------------------------------+
   | This source file is subject to version 3.01 of the PHP license,      |
   | that is bundled with this package in the file LICENSE, and is        |
   | available through the world-wide-web at the following url:           |
   | http://www.php.net/license/3_01.txt                                  |
   | If you did not receive a copy of the PHP license and are unable to   |
   | obtain it through the world-wide-web, please send a note to          |
   | license@php.net so we can mail you a copy immediately.               |
   +----------------------------------------------------------------------+
   | Author: Zeev Suraski <zeev@zend.com>                                 |
   +----------------------------------------------------------------------+
 */

/* $Id$ */

#include "php.h"
#include "php_open_temporary_file.h"

#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

#ifdef PHP_WIN32
#define O_RDONLY _O_RDONLY
#include "win32/param.h"
#include "win32/winutil.h"
#elif defined(NETWARE)
#ifdef USE_WINSOCK
#include <novsock2.h>
#else
#include <sys/socket.h>
#endif
#include <sys/param.h>
#else
#include <sys/param.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#if HAVE_ARPA_INET_H
#include <arpa/inet.h>
#endif
#endif
#ifdef HAVE_SYS_TIME_H
#include <sys/time.h>
#endif

#ifdef HAVE_SYS_FILE_H
#include <sys/file.h>
#endif

#if !defined(P_tmpdir)
#define P_tmpdir ""
#endif

static void php_track_temporary_file(const char *path);

/* {{{ php_do_open_temporary_file */

/* Loosely based on a tempnam() implementation by UCLA */

/*
 * Copyright (c) 1988, 1993
 *      The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *      This product includes software developed by the University of
 *      California, Berkeley and its contributors.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

static int php_do_open_temporary_file(const char *path, const char *pfx, char **opened_path_p, int track TSRMLS_DC)
{
	char *trailing_slash;
	char *opened_path;
	char cwd[MAXPATHLEN];
	cwd_state new_state;
	int fd = -1;
#ifndef HAVE_MKSTEMP
	int open_flags = O_CREAT | O_TRUNC | O_RDWR
#ifdef PHP_WIN32
		| _O_BINARY
#endif
		;
#endif

	if (!path || !path[0]) {
		return -1;
	}

#ifdef PHP_WIN32
	if (!php_win32_check_trailing_space(pfx, (const int)strlen(pfx))) {
		SetLastError(ERROR_INVALID_NAME);
		return -1;
	}
#endif

	if (!VCWD_GETCWD(cwd, MAXPATHLEN)) {
		cwd[0] = '\0';
	}

	new_state.cwd = estrdup(cwd);
	new_state.cwd_length = strlen(cwd);

	if (virtual_file_ex(&new_state, path, NULL, CWD_REALPATH TSRMLS_CC)) {
		efree(new_state.cwd);
		return -1;
	}

	if (IS_SLASH(new_state.cwd[new_state.cwd_length - 1])) {
		trailing_slash = "";
	} else {
		trailing_slash = "/";
	}

	if (spprintf(&opened_path, 0, "%s%s%sXXXXXX", new_state.cwd, trailing_slash, pfx) >= MAXPATHLEN) {
		efree(opened_path);
		efree(new_state.cwd);
		return -1;
	}

#ifdef PHP_WIN32

	if (GetTempFileName(new_state.cwd, pfx, 0, opened_path)) {
		/* Some versions of windows set the temp file to be read-only,
		 * which means that opening it will fail... */
		if (VCWD_CHMOD(opened_path, 0600)) {
			efree(opened_path);
			efree(new_state.cwd);
			return -1;
		}
		fd = VCWD_OPEN_MODE(opened_path, open_flags, 0600);
	}

#elif defined(HAVE_MKSTEMP)
	fd = mkstemp(opened_path);
#else
	if (mktemp(opened_path)) {
		fd = VCWD_OPEN(opened_path, open_flags);
	}
#endif

	/* Track the file right after creating it: the caller allocates after this,
	 * and the hard memory limit can end the process there */
	if (fd != -1 && opened_path_p && track) {
		php_track_temporary_file(opened_path);
	}

	if (fd == -1 || !opened_path_p) {
		efree(opened_path);
	} else {
		*opened_path_p = opened_path;
	}
	efree(new_state.cwd);
	return fd;
}
/* }}} */

/* Cache the chosen temporary directory. */
static
#ifdef ZTS
#ifdef PHP_WIN32
__declspec(thread)
#elif defined(__GNUC__)
__thread
#endif
#endif
char* temporary_directory;

PHPAPI void php_shutdown_temporary_directory(void)
{
	if (temporary_directory) {
		efree(temporary_directory);
		temporary_directory = NULL;
	}
}

/*
 *  Determine where to place temporary files.
 */
PHPAPI const char* php_get_temporary_directory(TSRMLS_D)
{
	/* Did we determine the temporary directory already? */
	if (temporary_directory) {
		return temporary_directory;
	}

	/* Is there a temporary directory "sys_temp_dir" in .ini defined? */
	{
		char *sys_temp_dir = PG(sys_temp_dir);
		if (sys_temp_dir) {
			int len = strlen(sys_temp_dir);
			if (len >= 2 && sys_temp_dir[len - 1] == DEFAULT_SLASH) {
				temporary_directory = estrndup(sys_temp_dir, len - 1);
				return temporary_directory;
			} else if (len >= 1 && sys_temp_dir[len - 1] != DEFAULT_SLASH) {
				temporary_directory = estrndup(sys_temp_dir, len);
				return temporary_directory;
			}
		}
	}

#ifdef PHP_WIN32
	/* We can't count on the environment variables TEMP or TMP,
	 * and so must make the Win32 API call to get the default
	 * directory for temporary files.  Note this call checks
	 * the environment values TMP and TEMP (in order) first.
	 */
	{
		char sTemp[MAX_PATH];
		DWORD len = GetTempPath(sizeof(sTemp),sTemp);
		assert(0 < len);  /* should *never* fail! */
		if (sTemp[len - 1] == DEFAULT_SLASH) {
			temporary_directory = estrndup(sTemp, len - 1);
		} else {
			temporary_directory = estrndup(sTemp, len);
		}
		return temporary_directory;
	}
#else
	/* On Unix use the (usual) TMPDIR environment variable. */
	{
		char* s = getenv("TMPDIR");
		if (s && *s) {
			int len = strlen(s);

			if (s[len - 1] == DEFAULT_SLASH) {
				temporary_directory = estrndup(s, len - 1);
			} else {
				temporary_directory = estrndup(s, len);
			}

			return temporary_directory;
		}
	}
#ifdef P_tmpdir
	/* Use the standard default temporary directory. */
	if (P_tmpdir) {
		temporary_directory = estrdup(P_tmpdir);
		return temporary_directory;
	}
#endif
	/* Shouldn't ever(!) end up here ... last ditch default. */
	temporary_directory = estrndup("/tmp", sizeof("/tmp"));
	return temporary_directory;
#endif
}

/* {{{ php_open_temporary_file
 *
 * Unlike tempnam(), the supplied dir argument takes precedence
 * over the TMPDIR environment variable
 * This function should do its best to return a file pointer to a newly created
 * unique file, on every platform.
 */
static int php_open_temporary_fd_int(const char *dir, const char *pfx, char **opened_path_p, zend_bool open_basedir_check, int track TSRMLS_DC)
{
	int fd;
	const char *temp_dir;

	if (!pfx) {
		pfx = "tmp.";
	}
	if (opened_path_p) {
		*opened_path_p = NULL;
	}

	if (!dir || *dir == '\0') {
def_tmp:
		temp_dir = php_get_temporary_directory(TSRMLS_C);

		if (temp_dir && *temp_dir != '\0' && (!open_basedir_check || !php_check_open_basedir(temp_dir TSRMLS_CC))) {
			return php_do_open_temporary_file(temp_dir, pfx, opened_path_p, track TSRMLS_CC);
		} else {
			return -1;
		}
	}

	/* Try the directory given as parameter. */
	fd = php_do_open_temporary_file(dir, pfx, opened_path_p, track TSRMLS_CC);
	if (fd == -1) {
		/* Use default temporary directory. */
		goto def_tmp;
	}
	return fd;
}

PHPAPI int php_open_temporary_fd_ex(const char *dir, const char *pfx, char **opened_path_p, zend_bool open_basedir_check TSRMLS_DC)
{
	return php_open_temporary_fd_int(dir, pfx, opened_path_p, open_basedir_check, 0 TSRMLS_CC);
}

/* Same as php_open_temporary_fd_ex(), and the file is removed on a hard exit
 * until php_untrack_temporary_file() is called with the returned path */
PHPAPI int php_open_temporary_fd_tracked(const char *dir, const char *pfx, char **opened_path_p, zend_bool open_basedir_check TSRMLS_DC)
{
	return php_open_temporary_fd_int(dir, pfx, opened_path_p, open_basedir_check, 1 TSRMLS_CC);
}

PHPAPI int php_open_temporary_fd(const char *dir, const char *pfx, char **opened_path_p TSRMLS_DC)
{
	return php_open_temporary_fd_ex(dir, pfx, opened_path_p, 0 TSRMLS_CC);
}

PHPAPI FILE *php_open_temporary_file(const char *dir, const char *pfx, char **opened_path_p TSRMLS_DC)
{
	FILE *fp;
	int fd = php_open_temporary_fd(dir, pfx, opened_path_p TSRMLS_CC);

	if (fd == -1) {
		return NULL;
	}

	fp = fdopen(fd, "r+b");
	if (fp == NULL) {
		close(fd);
	}

	return fp;
}
/* }}} */

/* {{{ Temporary files that a hard exit would otherwise leave behind
 *
 * zend_mm_safe_error_ex() ends the process with _exit() on the hard memory
 * limit, which skips php_request_shutdown(): uploaded files and the spill
 * files of temporary streams would stay on disk. They are tracked here and
 * removed from the zend_on_hard_exit hook. */
typedef struct _php_tracked_temporary_file {
	struct _php_tracked_temporary_file *next;
	char path[1];
} php_tracked_temporary_file;

/* Each change is a single pointer store, so the list is consistent at any
 * point where the hard exit can interrupt it */
static php_tracked_temporary_file *tracked_temporary_files;

#ifdef ZTS
/* _exit() ends every thread, so ZTS keeps one process-wide list under a mutex.
 * The hard exit never runs from a signal handler in 5.6, and nothing under
 * the mutex allocates through ZendMM. */
static MUTEX_T tracked_temporary_files_mutex;
# define TRACKED_TEMPORARY_FILES_LOCK() tsrm_mutex_lock(tracked_temporary_files_mutex)
# define TRACKED_TEMPORARY_FILES_UNLOCK() tsrm_mutex_unlock(tracked_temporary_files_mutex)
#else
# define TRACKED_TEMPORARY_FILES_LOCK()
# define TRACKED_TEMPORARY_FILES_UNLOCK()
#endif

/* The compiler must not link a file before filling it, nor free it before unlinking it */
#if defined(__GNUC__)
# define TRACKED_TEMPORARY_FILES_BARRIER() __asm__ __volatile__("" ::: "memory")
#else
# define TRACKED_TEMPORARY_FILES_BARRIER()
#endif

/* Uses malloc(), not emalloc(), which can hit the hard memory limit before the
 * file is tracked, nor pemalloc(), which bails out when malloc() fails. Tracking
 * is best effort: request shutdown still removes the file as before. */
static void php_track_temporary_file(const char *path)
{
	size_t len = strlen(path);
	php_tracked_temporary_file *file = malloc(XtOffsetOf(php_tracked_temporary_file, path) + len + 1);

	if (!file) {
		return;
	}
	memcpy(file->path, path, len + 1);
	TRACKED_TEMPORARY_FILES_LOCK();
	file->next = tracked_temporary_files;
	TRACKED_TEMPORARY_FILES_BARRIER();
	tracked_temporary_files = file;
	TRACKED_TEMPORARY_FILES_UNLOCK();
}

PHPAPI void php_untrack_temporary_file(const char *path)
{
	php_tracked_temporary_file **link, *file;

	if (!path) {
		return;
	}
	TRACKED_TEMPORARY_FILES_LOCK();
	for (link = &tracked_temporary_files; (file = *link); link = &file->next) {
		if (strcmp(file->path, path) == 0) {
			*link = file->next;
			TRACKED_TEMPORARY_FILES_BARRIER();
			free(file);
			break;
		}
	}
	TRACKED_TEMPORARY_FILES_UNLOCK();
}

/* Runs right before _exit(), must not allocate */
static void php_unlink_tracked_temporary_files(void)
{
	php_tracked_temporary_file *file;

	/* Under ZTS the mutex is not released before _exit(), so another thread
	 * leaves at most the one file it creates meanwhile */
	TRACKED_TEMPORARY_FILES_LOCK();
	for (file = tracked_temporary_files; file; file = file->next) {
		unlink(file->path);
	}
}

void php_startup_tracked_temporary_files(void)
{
#ifdef ZTS
	tracked_temporary_files_mutex = tsrm_mutex_alloc();
#endif
	zend_on_hard_exit = php_unlink_tracked_temporary_files;
}

void php_shutdown_tracked_temporary_files(void)
{
	zend_on_hard_exit = NULL;
	while (tracked_temporary_files) {
		php_tracked_temporary_file *file = tracked_temporary_files;

		tracked_temporary_files = file->next;
		free(file);
	}
#ifdef ZTS
	tsrm_mutex_free(tracked_temporary_files_mutex);
#endif
}
/* }}} */

/*
 * Local variables:
 * tab-width: 4
 * c-basic-offset: 4
 * End:
 * vim600: sw=4 ts=4 fdm=marker
 * vim<600: sw=4 ts=4
 */
