/* A UEFI application that stands in for another operating system's boot manager (the acceptance test names it bootmgfw.efi on a fake Windows ESP): it writes MSG to the console and the
 * firmware's serial LOOPS times (a very large LOOPS: it never gives the machine back), then fails so that the firmware tries its next boot entry. */
typedef unsigned long long UINTN;
typedef unsigned short CHAR16;
typedef void *HANDLE;
typedef struct SIMPLE_TEXT_OUTPUT { void *Reset; UINTN (*OutputString)(struct SIMPLE_TEXT_OUTPUT *, CHAR16 *); } SIMPLE_TEXT_OUTPUT;
typedef struct { char hdr[24]; CHAR16 *vendor; unsigned rev; HANDLE ConInHandle; void *ConIn; HANDLE ConOutHandle; SIMPLE_TEXT_OUTPUT *ConOut; } SYSTEM_TABLE;
#ifndef MSG
#define MSG u"FAKE-WINDOWS-BOOT-MANAGER"
#endif
UINTN efi_main(HANDLE image, SYSTEM_TABLE *st) {
  static CHAR16 m[] = MSG u"\r\n";
  for (int n = 0; n < LOOPS; n++) { st->ConOut->OutputString(st->ConOut, m); for (volatile long i = 0; i < 300000000; i++); }
  return 0x8000000000000001ULL;  /* EFI_LOAD_ERROR: the firmware goes on to the next boot entry */
}
