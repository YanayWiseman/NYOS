bits 64

section .text
extern exception_handler

; Fatal entries only. RDI receives the vector, RSI the saved RIP,
; RDX the address of the CPU error code (or NULL), RCX the value of CR2.
%macro VECTOR_STUB 1
vector_%1:
    mov edi, %1
%if %1 = 8 || (%1 >= 10 && %1 <= 14) || %1 = 17 || %1 = 21 || %1 = 29 || %1 = 30
    mov rdx, rsp
    mov rsi, [rsp + 8]
%else
    xor edx, edx
    mov rsi, [rsp]
%endif
    jmp fatal_entry
%endmacro

%assign vector 0
%rep 256
    VECTOR_STUB vector
    %assign vector vector + 1
%endrep

fatal_entry:
    mov rcx, cr2
    cld
    and rsp, -16
    call exception_handler

section .rodata align=8
global vector_stubs
vector_stubs:
%assign vector 0
%rep 256
    dq vector_%+vector
    %assign vector vector + 1
%endrep

section .note.GNU-stack noalloc noexec nowrite progbits
