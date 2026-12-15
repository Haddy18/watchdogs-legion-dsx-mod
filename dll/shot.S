.intel_syntax noprefix
.text

/* slot: hooked at DuniaDemo dx12 + 0x247c3e0 (weapon slot read)
 *   original: 48 89 d0              mov rax, rdx
 *             41 83 f8 ff           cmp r8d, -1
 * Records the controller pointer (rcx) and the slot index (r8d).
 */
.globl shot_stub_slot
shot_stub_slot:
    pushfq
    push rax
    push rcx
    push rdx
    push r8
    push r9
    push r10
    push r11
    mov [rip + g_slot_ctrl], rcx
    mov [rip + g_slot_idx], r8d
    mov [rip + g_slot_out], rdx
    lock inc qword ptr [rip + g_slot_count]
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rcx
    pop rax
    popfq
    mov rax, rdx
    cmp r8d, -1
    jmp qword ptr [rip + g_slot_back]
