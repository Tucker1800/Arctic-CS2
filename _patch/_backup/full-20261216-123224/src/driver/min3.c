#include <ntddk.h>
static VOID Anchor(VOID) { }
PVOID g_Anchor[1] = { (PVOID)Anchor };
NTSTATUS DriverEntry(PDRIVER_OBJECT d, PUNICODE_STRING r){UNREFERENCED_PARAMETER(d);UNREFERENCED_PARAMETER(r);g_Anchor[0]=(PVOID)Anchor;DbgPrint("Arctic: entered\n");return STATUS_SUCCESS;}
