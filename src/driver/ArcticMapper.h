#pragma once

// Shared between the driver and the loader. Include <ntddk.h> before this in a
// kernel translation unit: _KERNEL_MODE is only set once it has been included.
#ifdef _KERNEL_MODE
#include <ntddk.h>
#else
#include <windows.h>
#include <winioctl.h>
#ifndef _NTSTATUS_DEFINED
typedef LONG NTSTATUS;
#endif
#endif

#define ARCTIC_DEVICE_NAME  L"\\Device\\ArcticMapper"
#define ARCTIC_SYMLINK_NAME L"\\DosDevices\\ArcticMapper"

#define ARCTIC_IOCTL(index) \
    CTL_CODE(FILE_DEVICE_UNKNOWN, index, METHOD_BUFFERED, FILE_ANY_ACCESS)

#define IOCTL_ARCTIC_MAP    ARCTIC_IOCTL(0x800)
#define IOCTL_ARCTIC_UNMAP  ARCTIC_IOCTL(0x801)

#define ARCTIC_MAX_PATH_CHARS 260
#define ARCTIC_MAX_BASES      128

// Map request. Laid out as: this header, then BaseCount ULONG64 bases, then Path.
// Path is a fully-qualified NT path ("\??\C:\...\ArcticCS2Internal.dll") and
// PathChars is its length in bytes, excluding the terminator.
//
// Bases holds the resolved module base for each import descriptor, in descriptor
// order, supplied by the loader. An api-ms-win-* name never enters the PEB module
// list, so the driver cannot look one up by name; the loader already holds those
// handles from its own LoadLibrary calls and passes them here. A zero entry means
// "resolve this one yourself".
typedef struct _ARCTIC_MAP_REQUEST
{
    ULONG ProcessId;
    ULONG PathChars;
    ULONG BaseCount;
    ULONG Reserved;
} ARCTIC_MAP_REQUEST, * PARCTIC_MAP_REQUEST;

// Output only. It shares the buffered IOCTL buffer with the request, so it is
// written only after the path and bases have been copied out.
typedef struct _ARCTIC_MAP_RESPONSE
{
    NTSTATUS Status;
    ULONG    MappedSize;
    ULONG64  Base;          // required for unmap; meaningless unless Status == 0
} ARCTIC_MAP_RESPONSE, * PARCTIC_MAP_RESPONSE;

typedef struct _ARCTIC_UNMAP_REQUEST
{
    ULONG   ProcessId;
    ULONG   Reserved;
    ULONG64 Base;
} ARCTIC_UNMAP_REQUEST, * PARCTIC_UNMAP_REQUEST;