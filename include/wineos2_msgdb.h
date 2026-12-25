/*
 *  wineos2_msgdb.h - Open-Source Built-in OS/2 System Message Database
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#ifndef WINEOS2_MSGDB_H
#define WINEOS2_MSGDB_H

#include <stdint.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    const char *prefix;
    uint32_t    id;
    const char *short_msg;
    const char *explanation;
    const char *action;
} OS2_BUILTIN_MSG;

static const OS2_BUILTIN_MSG g_os2_builtin_msgs[] = {
    { "SYS", 1,
      "Incorrect function.\r\n",
      "The operating system or subsystem does not recognize the requested function code.",
      "Verify that the application is compatible with the supported OS/2 API set." },
    { "SYS", 2,
      "The system cannot find the file specified.\r\n",
      "The file named in the command or API call does not exist in the current directory or search path.",
      "Check the spelling of the file name, drive letter, and directory path, then retry." },
    { "SYS", 3,
      "The system cannot find the path specified.\r\n",
      "One or more directories in the specified path do not exist.",
      "Verify that all parent directories exist and use valid OS/2 path separators (\\)." },
    { "SYS", 4,
      "The system cannot open the file.\r\n",
      "The maximum number of open file handles for the current session or process has been reached.",
      "Close unused files or increase the file handle limit." },
    { "SYS", 5,
      "Access is denied.\r\n",
      "An attempt was made to access a protected, read-only, or locked file or resource.",
      "Check file permissions and ensure the target file is not opened exclusively by another process." },
    { "SYS", 6,
      "Incorrect handle.\r\n",
      "The internal file, pipe, or semaphore handle passed to the system call is invalid or closed.",
      "Restart the application. If the problem persists, report the issue to the developer." },
    { "SYS", 8,
      "Not enough memory is available to process this command.\r\n",
      "Available virtual memory or address space is insufficient to satisfy the allocation request.",
      "Close unnecessary applications and retry the operation." },
    { "SYS", 15,
      "The system cannot find the drive specified.\r\n",
      "The drive letter referenced does not exist or is not mapped in the current environment.",
      "Specify a valid drive letter (such as C:) and try again." },
    { "SYS", 18,
      "There are no more files.\r\n",
      "No additional files matching the search mask were found in the directory.",
      "This is a normal end-of-directory status returned to file search loops." },
    { "SYS", 32,
      "The process cannot access the file because it is being used by another process.\r\n",
      "Another process holds an active sharing lock on the requested file.",
      "Wait until the other process finishes using the file and retry." },
    { "SYS", 87,
      "The parameter is incorrect.\r\n",
      "One or more arguments passed to a system function contain an invalid value or NULL pointer.",
      "Verify command-line arguments or application configuration parameters." },
    { "SYS", 110,
      "The system cannot open the device or file specified.\r\n",
      "The requested file or device could not be opened or created with the specified flags.",
      "Ensure the target directory exists and the device name is valid." },
    { "SYS", 182,
      "The operating system cannot run %1.\r\n",
      "The executable or dynamic link library has an invalid format or unresolved import.",
      "Check LIBPATH and verify that all required OS/2 DLLs are present." },
    { "SYS", 234,
      "More data is available.\r\n",
      "The output buffer supplied to the API was smaller than the available data.",
      "Internal status indicating the caller should retry with a larger buffer." },
    { "SYS", 317,
      "The system cannot find message %1 in message file %2.\r\n",
      "The requested message number is not present in the specified .MSG file.",
      "Verify that the message file exists in DPATH (C:\\OS2\\SYSTEM)." },
    { "SYS", 3175,
      "A program in this session encountered a problem and cannot continue.\r\nException %1 at address %2 (%3).\r\n",
      "An unhandled processor exception (such as a page fault or illegal instruction) occurred in user code.",
      "Inspect the register dump and faulting instruction address (EIP / CS:IP) to diagnose the fault." },
    { "REX", 41,
      "Bad arithmetic conversion.\r\n",
      "A non-numeric value was used in a REXX arithmetic operation.",
      "Check variable values before performing arithmetic operations." }
};

static inline const OS2_BUILTIN_MSG* os2_lookup_builtin_msg(const char *prefix, uint32_t id) {
    char norm_prefix[8] = "SYS";
    if (prefix && prefix[0]) {
        size_t i = 0;
        for (; i < 3 && prefix[i]; i++) {
            norm_prefix[i] = (char)toupper((unsigned char)prefix[i]);
        }
        norm_prefix[i] = '\0';
        if (strcmp(norm_prefix, "MSG") == 0 || strcmp(norm_prefix, "DOS") == 0) {
            strcpy(norm_prefix, "SYS");
        }
    }

    size_t count = sizeof(g_os2_builtin_msgs) / sizeof(g_os2_builtin_msgs[0]);
    for (size_t i = 0; i < count; i++) {
        if (g_os2_builtin_msgs[i].id == id &&
            strcmp(g_os2_builtin_msgs[i].prefix, norm_prefix) == 0) {
            return &g_os2_builtin_msgs[i];
        }
    }
    return NULL;
}

#endif /* WINEOS2_MSGDB_H */
