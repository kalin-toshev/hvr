add_library(a64_dasm_lib STATIC a64_dasm.c a64_inst.c a64_decoders.c)

target_include_directories(a64_dasm_lib PUBLIC inc)
