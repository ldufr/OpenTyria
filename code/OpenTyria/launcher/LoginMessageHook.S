// Code that PatchGw.c adds to Gw.exe in a new section so the EULA screen shows
// the login message of the server the client connects to instead of the user
// agreement from Gw.dat.
//
// The client draws the EULA in the function at 0x864180 (Gw.exe of 2026-11).
// It reads the decoded text of the EULA file from `[esi+0x10]` and passes it to
// the text control as a null-terminated UTF-16 string:
//
//     8641f6: 8b 46 10              mov  eax, [esi+0x10]
//     8641f9: c7 45 e8 00 00 00 00  mov  dword ptr [ebp-0x18], 0
//
// PatchGw.c replaces these 10 bytes with `call login_message_hook` and 5 nops.
// `login_message_hook` does the `mov` it replaced and returns the login
// message in eax or `[esi+0x10]` when there's none. The message is asked for
// once and kept for the life of the process.
//
// The message comes from the server's webgate: `GET /api/login-message` on
// port 6601 of the host after `-authsrv` on the command line (see
// WebGate_HandleLoginMessage in WebGate.c). The webgate answers 404 when no
// message is set. The body is UTF-8 and at most LOGIN_MESSAGE_MAX bytes of it
// are used. The request runs on the client's UI thread so every step of it
// times out after HTTP_TIMEOUT_MS.
//
// The image can be relocated (ASLR) so the code is position independent. It
// finds the address of the image from the RVA of the section and calls the
// Windows functions through the import address table of Gw.exe. PatchGw.c
// writes the RVAs in the header at the start of the section.
//
// The bytes are copied into `login_message_hook_code` in PatchGw.c. After
// changing this file regenerate them with:
//
//     gcc -m32 -c LoginMessageHook.S -o LoginMessageHook.o
//     objcopy -O binary -j .text LoginMessageHook.o LoginMessageHook.bin
//     xxd -i LoginMessageHook.bin
//
// Use an ELF toolchain like the one above. MinGW pads the section with nops.

    .intel_syntax noprefix
    .code32
    .text

#define FIELD(name) [ebx + (name - blob)]
#define ADDR(name) [ebx + (name - blob)]
#define CALL_IMPORT(name) mov eax, FIELD(name); call [edi + eax]

#define WEBGATE_PORT      6601
#define HTTP_TIMEOUT_MS   3000
#define LOGIN_MESSAGE_MAX 0x10000
// The raw body then the UTF-16 text. VirtualAlloc zeroes the memory so both
// end with a null character.
#define UTF16_OFFSET      (LOGIN_MESSAGE_MAX + 8)
#define BUFFER_SIZE       (UTF16_OFFSET + (LOGIN_MESSAGE_MAX + 1) * 2)
#define HOST_MAX          255

blob:
// Header written by PatchGw.c. Keep the offsets in sync with
// LOGIN_MESSAGE_HOOK_* and the imports in PatchGw.c.
section_rva:               .long 0  // 0x00
iat_GetCommandLineW:       .long 0  // 0x04
iat_VirtualAlloc:          .long 0  // 0x08
iat_VirtualFree:           .long 0  // 0x0C
iat_MultiByteToWideChar:   .long 0  // 0x10
iat_WinHttpOpen:           .long 0  // 0x14
iat_WinHttpSetTimeouts:    .long 0  // 0x18
iat_WinHttpConnect:        .long 0  // 0x1C
iat_WinHttpOpenRequest:    .long 0  // 0x20
iat_WinHttpSendRequest:    .long 0  // 0x24
iat_WinHttpReceiveResponse:.long 0  // 0x28
iat_WinHttpQueryHeaders:   .long 0  // 0x2C
iat_WinHttpReadData:       .long 0  // 0x30
iat_WinHttpCloseHandle:    .long 0  // 0x34
// State of the hook, zero in the file.
cache:                     .long 0  // 0x38 the message once received
tried:                     .long 0  // 0x3C 1 once the message was asked for
    .balign 0x40, 0xCC

// Entry point at offset 0x40. Must preserve every register but eax and the
// value on top of the x87 stack (the caller loaded a float before the hook).
login_message_hook:
    mov     dword ptr [ebp-0x18], 0
    pushad
    sub     esp, 12
    fstp    tbyte ptr [esp]
    call    1f
1:  pop     ebx
    sub     ebx, offset (1b - blob)

    mov     eax, FIELD(cache)
    test    eax, eax
    jnz     .Lhave
    cmp     dword ptr FIELD(tried), 0
    jne     .Lfallback
    mov     dword ptr FIELD(tried), 1
    call    load_login_message
    mov     FIELD(cache), eax
    test    eax, eax
    jz      .Lfallback
.Lhave:
    mov     [esp + 12 + 28], eax        // eax saved by pushad
    jmp     .Ldone
.Lfallback:
    mov     ecx, [esp + 12 + 4]         // esi saved by pushad
    mov     eax, [ecx + 0x10]
    mov     [esp + 12 + 28], eax
.Ldone:
    fld     tbyte ptr [esp]
    add     esp, 12
    popad
    ret

// Asks the server after `-authsrv` for its login message and returns it as a
// null-terminated UTF-16 string in memory that's never freed or 0 when there's
// none or it can't be received. Expects ebx = start of the section. Preserves
// ebx.
//
// Locals:
//   [ebp-0x04] WinHTTP session
//   [ebp-0x08] WinHTTP connection
//   [ebp-0x0C] WinHTTP request
//   [ebp-0x10] buffer
//   [ebp-0x14] bytes received
//   [ebp-0x18] bytes read by one WinHttpReadData or the status code
//   [ebp-0x1C] size of the status code
//   [ebp-0x20] result
//   [ebp-0x220] host (256 wchar)
load_login_message:
    push    ebp
    mov     ebp, esp
    sub     esp, 0x220
    push    edi
    push    esi

    xor     eax, eax
    mov     [ebp-0x04], eax
    mov     [ebp-0x08], eax
    mov     [ebp-0x0C], eax
    mov     [ebp-0x10], eax
    mov     [ebp-0x14], eax
    mov     [ebp-0x20], eax

    mov     edi, ebx
    sub     edi, FIELD(section_rva)     // edi = image base

    // Find "-authsrv" followed by a space or a tab. Each dword is only read
    // when the characters before it aren't null so the reads stay in the
    // string.
    CALL_IMPORT(iat_GetCommandLineW)
    test    eax, eax
    jz      .Lcleanup
    mov     esi, eax
.Lsearch:
    cmp     word ptr [esi], 0
    je      .Lcleanup
    cmp     dword ptr [esi], 0x0061002D     // "-a"
    jne     .Lnext
    cmp     dword ptr [esi+4], 0x00740075   // "ut"
    jne     .Lnext
    cmp     dword ptr [esi+8], 0x00730068   // "hs"
    jne     .Lnext
    cmp     dword ptr [esi+12], 0x00760072  // "rv"
    jne     .Lnext
    mov     ax, [esi+16]
    cmp     ax, 0x20
    je      .Lmatched
    cmp     ax, 0x09
    je      .Lmatched
.Lnext:
    add     esi, 2
    jmp     .Lsearch

.Lmatched:
    add     esi, 16
.Lskip:
    mov     ax, [esi]
    cmp     ax, 0x20
    je      .Lskip_next
    cmp     ax, 0x09
    je      .Lskip_next
    cmp     ax, 0x22                    // '"'
    jne     .Lcopy_start
.Lskip_next:
    add     esi, 2
    jmp     .Lskip

    // The host ends at the end of the argument or at a port.
.Lcopy_start:
    lea     edx, [ebp-0x220]
    xor     ecx, ecx
.Lcopy:
    mov     ax, [esi]
    test    ax, ax
    jz      .Lcopied
    cmp     ax, 0x20
    je      .Lcopied
    cmp     ax, 0x09
    je      .Lcopied
    cmp     ax, 0x22                    // '"'
    je      .Lcopied
    cmp     ax, 0x3A                    // ':'
    je      .Lcopied
    cmp     ecx, HOST_MAX
    jae     .Lcleanup
    mov     [edx + ecx*2], ax
    inc     ecx
    add     esi, 2
    jmp     .Lcopy
.Lcopied:
    test    ecx, ecx
    jz      .Lcleanup
    mov     word ptr [edx + ecx*2], 0

    push    0                           // dwFlags (synchronous)
    push    0                           // pszProxyBypassW
    push    0                           // pszProxyW
    push    1                           // WINHTTP_ACCESS_TYPE_NO_PROXY
    lea     eax, ADDR(str_agent)
    push    eax
    CALL_IMPORT(iat_WinHttpOpen)
    test    eax, eax
    jz      .Lcleanup
    mov     [ebp-0x04], eax

    push    HTTP_TIMEOUT_MS             // nReceiveTimeout
    push    HTTP_TIMEOUT_MS             // nSendTimeout
    push    HTTP_TIMEOUT_MS             // nConnectTimeout
    push    HTTP_TIMEOUT_MS             // nResolveTimeout
    push    eax
    CALL_IMPORT(iat_WinHttpSetTimeouts)

    lea     ecx, [ebp-0x220]
    push    0                           // dwReserved
    push    WEBGATE_PORT
    push    ecx
    push    dword ptr [ebp-0x04]
    CALL_IMPORT(iat_WinHttpConnect)
    test    eax, eax
    jz      .Lcleanup
    mov     [ebp-0x08], eax

    push    0                           // dwFlags
    push    0                           // ppwszAcceptTypes
    push    0                           // pwszReferrer
    push    0                           // pwszVersion
    lea     ecx, ADDR(str_path)
    push    ecx
    lea     ecx, ADDR(str_get)
    push    ecx
    push    eax
    CALL_IMPORT(iat_WinHttpOpenRequest)
    test    eax, eax
    jz      .Lcleanup
    mov     [ebp-0x0C], eax

    push    0                           // dwContext
    push    0                           // dwTotalLength
    push    0                           // dwOptionalLength
    push    0                           // lpOptional
    push    0                           // dwHeadersLength
    push    0                           // lpszHeaders
    push    eax
    CALL_IMPORT(iat_WinHttpSendRequest)
    test    eax, eax
    jz      .Lcleanup

    push    0                           // lpReserved
    push    dword ptr [ebp-0x0C]
    CALL_IMPORT(iat_WinHttpReceiveResponse)
    test    eax, eax
    jz      .Lcleanup

    mov     dword ptr [ebp-0x18], 0
    mov     dword ptr [ebp-0x1C], 4
    lea     ecx, [ebp-0x1C]
    lea     edx, [ebp-0x18]
    push    0                           // lpdwIndex
    push    ecx                         // lpdwBufferLength
    push    edx                         // lpBuffer
    push    0                           // pwszName
    push    0x20000013                  // WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER
    push    dword ptr [ebp-0x0C]
    CALL_IMPORT(iat_WinHttpQueryHeaders)
    test    eax, eax
    jz      .Lcleanup
    cmp     dword ptr [ebp-0x18], 200
    jne     .Lcleanup

    push    4                           // PAGE_READWRITE
    push    0x3000                      // MEM_COMMIT | MEM_RESERVE
    push    BUFFER_SIZE
    push    0
    CALL_IMPORT(iat_VirtualAlloc)
    test    eax, eax
    jz      .Lcleanup
    mov     [ebp-0x10], eax

    // A longer message is cut at LOGIN_MESSAGE_MAX bytes.
.Lread:
    mov     eax, LOGIN_MESSAGE_MAX
    sub     eax, [ebp-0x14]
    jz      .Lread_done
    mov     edx, [ebp-0x10]
    add     edx, [ebp-0x14]
    lea     ecx, [ebp-0x18]
    push    ecx                         // lpdwNumberOfBytesRead
    push    eax                         // dwNumberOfBytesToRead
    push    edx                         // lpBuffer
    push    dword ptr [ebp-0x0C]
    CALL_IMPORT(iat_WinHttpReadData)
    test    eax, eax
    jz      .Lcleanup
    mov     eax, [ebp-0x18]
    test    eax, eax
    jz      .Lread_done
    add     [ebp-0x14], eax
    jmp     .Lread

.Lread_done:
    mov     ecx, [ebp-0x14]
    test    ecx, ecx
    jz      .Lcleanup                   // An empty message shows the user agreement.

    mov     edx, [ebp-0x10]
    lea     eax, [edx + UTF16_OFFSET]
    push    LOGIN_MESSAGE_MAX + 1       // cchWideChar
    push    eax                         // lpWideCharStr
    push    ecx                         // cbMultiByte
    push    edx                         // lpMultiByteStr
    push    0                           // dwFlags
    push    65001                       // CP_UTF8
    CALL_IMPORT(iat_MultiByteToWideChar)
    test    eax, eax
    jz      .Lcleanup
    mov     eax, [ebp-0x10]
    add     eax, UTF16_OFFSET
    mov     [ebp-0x20], eax

.Lcleanup:
    mov     eax, [ebp-0x0C]
    test    eax, eax
    jz      1f
    push    eax
    CALL_IMPORT(iat_WinHttpCloseHandle)
1:  mov     eax, [ebp-0x08]
    test    eax, eax
    jz      1f
    push    eax
    CALL_IMPORT(iat_WinHttpCloseHandle)
1:  mov     eax, [ebp-0x04]
    test    eax, eax
    jz      1f
    push    eax
    CALL_IMPORT(iat_WinHttpCloseHandle)
1:  cmp     dword ptr [ebp-0x20], 0
    jne     1f
    mov     eax, [ebp-0x10]
    test    eax, eax
    jz      1f
    push    0x8000                      // MEM_RELEASE
    push    0
    push    eax
    CALL_IMPORT(iat_VirtualFree)
1:  mov     eax, [ebp-0x20]
    pop     esi
    pop     edi
    mov     esp, ebp
    pop     ebp
    ret

    .balign 2
str_agent:
    .short 'O', 'p', 'e', 'n', 'T', 'y', 'r', 'i', 'a', 0
str_get:
    .short 'G', 'E', 'T', 0
str_path:
    .short '/', 'a', 'p', 'i', '/', 'l', 'o', 'g', 'i', 'n', '-', 'm', 'e', 's', 's', 'a', 'g', 'e', 0
