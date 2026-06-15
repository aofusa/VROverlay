section .text
global FormatTimeHHMM_AVX512
global FormatUIntPercent_AVX512

FormatTimeHHMM_AVX512:
    ; rcx = hour, rdx = minute, r8 = output WCHAR*
    push    rbx
    mov     r9d, ecx        ; save hour
    mov     ebx, edx        ; minute

    ; hour tens
    mov     eax, r9d
    xor     edx, edx
    mov     ecx, 10
    div     ecx
    add     al, '0'
    movzx   eax, al
    mov     [r8], ax

    ; hour ones
    mov     eax, r9d
    xor     edx, edx
    mov     ecx, 10
    div     ecx
    add     dl, '0'
    movzx   eax, dl
    mov     [r8+2], ax

    mov     word [r8+4], ':'

    ; minute tens
    mov     eax, ebx
    xor     edx, edx
    mov     ecx, 10
    div     ecx
    add     al, '0'
    movzx   eax, al
    mov     [r8+6], ax

    ; minute ones
    mov     eax, ebx
    xor     edx, edx
    mov     ecx, 10
    div     ecx
    add     dl, '0'
    movzx   eax, dl
    mov     [r8+8], ax

    pop     rbx
    ret

FormatUIntPercent_AVX512:
    ; rcx = value, rdx = output WCHAR*
    push    rbx
    mov     eax, ecx
    mov     rbx, rdx

    cmp     eax, 100
    jb      .lt100
    mov     word [rbx], '1'
    mov     word [rbx+2], '0'
    mov     word [rbx+4], '0'
    mov     word [rbx+6], '%'
    pop     rbx
    ret

.lt100:
    xor     edx, edx
    mov     ecx, 10
    div     ecx
    test    eax, eax
    jz      .ones_only
    add     al, '0'
    movzx   eax, al
    mov     [rbx], ax
    add     dl, '0'
    movzx   eax, dl
    mov     [rbx+2], ax
    mov     word [rbx+4], '%'
    pop     rbx
    ret

.ones_only:
    add     al, '0'
    movzx   eax, al
    mov     [rbx], ax
    mov     word [rbx+2], '%'
    pop     rbx
    ret