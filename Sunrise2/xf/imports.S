/*
 * Import thunks for the kernel and XAM exports that the Xenon Forge SDK does
 * not declare yet. The ordinals are from xkelib's xboxkrnl/xam .def files
 * (xkelib/kernel/kernelext21256.0.def, xkelib/xam/xamext21256.0.def).
 *
 * Same layout as the SDK's thunk library (xenon-forge
 * src/crates/xbox360-sys/thunks/macros.inc, MIT/Apache-2.0): the 16-byte
 * thunk holds the import record (type 1 << 24 | library << 16 | ordinal), and
 * the loader rewrites it to branch to the export. Library 0 is xboxkrnl.exe,
 * library 1 is xam.xex.
 *
 * These are direct thunks for the powerpc64 ILP32 code generation (the build
 * uses -m ppc64-ilp32): callers already use the console calling convention.
 */

.macro sunrise_thunk name, record
	.pushsection .xthunks.\name, "ax", @progbits
	.balign 4
	.weak \name
	.type \name, @function
\name:
	.long \record
	.long 0x60000000
	.long 0x60000000
	.long 0x4e800020
	.size \name, 16
	.popsection
.endm

/* xboxkrnl.exe */
sunrise_thunk NtResumeThread,               0x010000F5 /* 245 */
sunrise_thunk RtlInitAnsiString,            0x0100012C /* 300 */
sunrise_thunk XexCheckExecutablePrivilege,  0x01000194 /* 404 */
sunrise_thunk XexLoadExecutable,            0x01000198 /* 408 */

/* xam.xex */
sunrise_thunk NetDll_XNetServerToInAddr,    0x0101003A /* 58 */
sunrise_thunk NetDll_XNetUnregisterInAddr,  0x0101003F /* 63 */
sunrise_thunk NetDll_XNetDnsLookup,         0x01010043 /* 67 */
sunrise_thunk NetDll_XNetDnsRelease,        0x01010044 /* 68 */
sunrise_thunk XamUserWriteProfileSettings,  0x0101021A /* 538 */
sunrise_thunk XamContentCreateEnumerator,   0x0101025C /* 604 */
sunrise_thunk XNotifyQueueUI,               0x01010290 /* 656 */
sunrise_thunk XGetOverlappedResult,         0x0101043B /* 1083 */
