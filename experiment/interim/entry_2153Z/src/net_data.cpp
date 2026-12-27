// Embeds the trained network so the executable needs no other file.
#if defined(_WIN32)
#define LARK_RODATA ".section .rdata,\"dr\"\n"
#else
#define LARK_RODATA ".section .rodata\n"
#endif

asm(LARK_RODATA
    ".globl lark_net_data\n"
    ".balign 64\n"
    "lark_net_data:\n"
    ".incbin \"" LARK_NET_FILE "\"\n"
    ".byte 0\n"
    ".text\n");
