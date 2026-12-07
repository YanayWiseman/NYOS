bits 64

section .text
extern exception_handler

; Fatal entries only. RDI receives the vector, RSI the saved RIP,
; RDX the address of the CPU error code (or NULL), RCX the value of CR2.
; The CPU saves a return frame but does not push the vector number.
; Generate a separate entry point that supplies the number for each gate.
; On the exceptions listed below the CPU pushes an extra 8-byte error code
; above RIP. A software INT does not push that code, so our INT probes use
; vectors outside this list.
%macro VECTOR_STUB 1
vector_%1:
    mov edi, %1
%if %1 = 8 || (%1 >= 10 && %1 <= 14) || %1 = 17 || %1 = 21 || %1 = 29 || %1 = 30
    ; CPU already pushed error_code
    push qword 1          ; has_error_code = 1
%else
    push qword 0          ; dummy error_code = 0
    push qword 0          ; has_error_code = 0
%endif
    push qword %1         ; vector number
    jmp common_stub
%endmacro

%assign vector 0
%rep 256
    VECTOR_STUB vector
    %assign vector vector + 1
%endrep

common_stub:
    ; Save all general purpose registers without modifying them first
    push rax
    push rbx
    push rcx
    push rdx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    mov rdi, rsp          ; Pass pointer to struct exception_frame as 1st arg
    mov rbx, rsp          ; Save unaligned RSP in callee saved RBX
    cld
    and rsp, -16          ; Align stack to 16 bytes for System V ABI
    call exception_handler
    mov rsp, rbx          ; Restore original RSP

    ; Restore all general purpose registers
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rdx
    pop rcx
    pop rbx
    pop rax

    ; Remove vector, has_error_code, and error_code (3 * 8 = 24 bytes)
    add rsp, 24
    iretq

section .rodata align=8
global vector_stubs
; Emit the 256 addresses in the order idt_init uses to fill the gates.
vector_stubs:
%assign vector 0
%rep 256
    dq vector_%+vector
    %assign vector vector + 1
%endrep

section .note.GNU-stack noalloc noexec nowrite progbits
