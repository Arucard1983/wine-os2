# wineos2.spec - Executive Unified Loader Specification Descriptor

# Standard Win32 PE executable entry point configuration
@ cdecl main(long ptr) main

# 16-bit NE Virtual LDT / IDT & Environment Exports
@ cdecl wineos2_get_ldt_ptr() wineos2_get_ldt_ptr
@ cdecl wineos2_get_idt_ptr() wineos2_get_idt_ptr
@ cdecl wineos2_register_callgate(ptr long ptr long ptr) wineos2_register_callgate
@ cdecl wineos2_get_ne_env_info(ptr ptr) wineos2_get_ne_env_info

# 32-bit LX Dynamic Syscall Table & Module Exports
@ cdecl wineos2_get_syscall32_ptr() wineos2_get_syscall32_ptr
@ cdecl wineos2_register_syscall32(ptr long ptr ptr) wineos2_register_syscall32
@ cdecl wineos2_dyn_load_module(ptr ptr) wineos2_dyn_load_module
@ cdecl wineos2_dyn_query_proc_addr(long long ptr ptr) wineos2_dyn_query_proc_addr
@ cdecl wineos2_find_lx_resource(long long ptr) wineos2_find_lx_resource
@ cdecl wineos2_query_module_name(long long ptr) wineos2_query_module_name

# 32-bit Hybrid CPU386 TLS & Vectored Exception Handler Exports
@ cdecl wineos2_get_current_cpu386() wineos2_get_current_cpu386
@ cdecl wineos2_set_current_cpu386(ptr) wineos2_set_current_cpu386
@ cdecl wineos2_ensure_veh() wineos2_ensure_veh