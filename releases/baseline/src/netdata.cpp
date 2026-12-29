// Embeds the network file into the executable. Compiled without LTO.
#if defined(QUILLON_EMBED_NET)

#if defined(_WIN32)
#define NET_SECTION ".section .rdata,\"dr\"\n"
#else
#define NET_SECTION ".section .rodata\n"
#endif

asm(NET_SECTION
    ".balign 64\n"
    ".global quillonNetData\n"
    "quillonNetData:\n"
    ".incbin \"" QUILLON_NET_PATH "\"\n"
    ".global quillonNetEnd\n"
    "quillonNetEnd:\n"
    ".byte 0\n"
    ".text\n");

#endif
