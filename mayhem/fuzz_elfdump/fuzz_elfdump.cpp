// Fuzzes tools/elfdump/main.cpp (the ELF loader the LA104 host tools use to read an .elf app image) through its
// own entry point, CWndUserManager_ElfExecute(path, flasher). The tool opens the image with fopen(); the harness
// serves the fuzz bytes through fmemopen() instead of a temp file, and closes the stream afterwards (the tool
// itself never does, which would leak a descriptor per input). The tool's stdout narration is discarded.
#include <stdio.h>
#include <stdlib.h>
#include <cstdint>
#include <cstring>

static FILE *g_stream;
static const uint8_t *g_data;
static size_t g_size;
static FILE *harness_fopen(const char *, const char *) {
  g_stream = fmemopen((void *)g_data, g_size, "rb");
  return g_stream;
}
#define fopen harness_fopen
#define main elfdump_main
#include "../../tools/elfdump/main.cpp"
#undef main
#undef fopen

// The tool's own flasher, CFlasherCode, can't be used: its destructor does `delete pMemory` on a `new[]` buffer
// (main.cpp:78), so ASan's alloc-dealloc-mismatch aborts after every image, valid or not. The parser under test is
// CWndUserManager_ElfExecute, which only talks to a CFlasherProto; this one streams section data out of the image the
// way CFlasherCode::FlashData does (same reads of the file) and has no memory of its own.
class CFlasherHarness : public CFlasherProto {
 public:
  void FlashData(CBufferedReader2 &f, Elf32_Shdr &elfSection) override {
    f.Seek(elfSection.offset);
    for (int i = 0; i < (int)elfSection.size; i++) {
      ui8 bData;
      f >> bData;
      sink += bData;
    }
  }
  void FlashBss(CBufferedReader2 &, Elf32_Shdr &) override {}
  void ExecuteInit(ui32) override {}
  int Execute(ui32) override { return 0; }
  void WriteDword(ui32, ui32) override {}
  ui32 ReadDword(ui32) override { return 0; }
  unsigned sink = 0;
};

// Rejects (-1) an image the tool cannot parse as an image, mirroring its walk over the section headers:
//  - where one of its _ASSERTs would abort: main.cpp:482 (section name not in its table), :535/:605 (string table
//    >= 128 bytes), :550/:551 (relocations without .dynsym/.dynstr), :562 (r_info type != 0x16), :619 (.symtab
//    without .strtab). The run then reaches the section, relocation and symbol code behind them.
//  - where the section header table, the section-name string table or a section name lies outside the file, so the
//    tool would build the section name from fgetc() EOF fill and uninitialised stack bytes (name buffer,
//    main.cpp:432). That is the tool's contract for a complete image, not a memory error ASan can report.
// Past that point (relocation/symbol reads) nothing is skipped: out-of-bounds reads there stay findings.
static bool image_read(const uint8_t *d, size_t n, int64_t off, void *out, size_t len) {
  if (off < 0 || (uint64_t)off > n || len > n - (uint64_t)off) return false;
  memcpy(out, d + off, len);
  return true;
}

static bool tool_asserts_on(const uint8_t *d, size_t n) {
  static const char *const names[] = {"none", ".text", ".data", ".bss", ".plt", ".got", ".dynamic", ".dynstr",
                                      ".dynsym", ".rel.plt", ".interp", ".shstrtab", ".init_array", ".strtab",
                                      ".symtab", ".rodata"};
  enum { DynStr = 7, DynSym = 8, RelPlt = 9, StrTab = 13, SymTab = 14, Count = 16 };
  Elf32_Ehdr eh;
  Elf32_Shdr sh;
  if (!image_read(d, n, 0, &eh, sizeof eh)) return true;
  if (!image_read(d, n, (int64_t)(int)eh.shoff + (int64_t)(int)eh.shtrndx * sizeof(Elf32_Shdr), &sh, sizeof sh)) return true;
  int strtabOfs = sh.offset, strtabLen = sh.size;
  int sectionIndex[Count], sectionOffset[Count];
  for (int j = 0; j < Count; j++) sectionIndex[j] = sectionOffset[j] = -1;
  for (int i = 0; i < eh.shnum; i++) {
    if (!image_read(d, n, (int64_t)(int)eh.shoff + (int64_t)i * sizeof(Elf32_Shdr), &sh, sizeof sh)) return true;
    int64_t maxLen64 = (int64_t)strtabLen - (int64_t)(int)sh.name;  // 64-bit: the fields are attacker-controlled
    if (maxLen64 > 14) maxLen64 = 14;
    if (maxLen64 <= 0) return true;  // the tool's name buffer stays uninitialised
    int maxLen = (int)maxLen64;
    char name[15];
    memset(name, 0, sizeof name);
    if (!image_read(d, n, (int64_t)strtabOfs + (int)sh.name, name, maxLen)) return true;
    if (maxLen < 14 && memchr(name, 0, maxLen) == nullptr) return true;  // name runs into uninitialised stack
    if (!strncmp(name, ".text", 5) || !strncmp(name, ".data", 5) || !strncmp(name, ".rodata", 7) ||
        !strncmp(name, ".bss", 4))
      continue;
    int type = 0;
    for (int j = 0; j < Count; j++)
      if (!strcmp(name, names[j])) { type = j; break; }
    if (type == 0) return true;  // _ASSERT( sectionType > 0 )
    sectionIndex[type] = i;
    sectionOffset[type] = sh.offset;
  }
  for (int t = 0; t < Count; t++) {
    if (sectionIndex[t] == -1) continue;
    if (!image_read(d, n, (int64_t)(int)eh.shoff + (int64_t)sectionIndex[t] * sizeof(Elf32_Shdr), &sh, sizeof sh)) return false;
    if (t == DynStr || t == StrTab) {
      if (sh.size >= 128) return true;  // _ASSERT( elfSection.size < sizeof(strSymbolNames) )
    } else if (t == RelPlt) {
      if (sectionOffset[DynSym] == -1 || sectionOffset[DynStr] == -1) return true;
      int count = sh.size / sizeof(Elf32_Rel);
      for (int k = 0; k < count; k++) {
        Elf32_Rel rel;
        if (!image_read(d, n, (int64_t)sh.offset + (int64_t)k * sizeof(Elf32_Rel), &rel, sizeof rel)) return false;
        if ((rel.r_info & 0xff) != 0x16) return true;  // _ASSERT( (r_info & 0xff) == 0x16 )
      }
    } else if (t == SymTab) {
      if (sectionOffset[StrTab] == -1) return true;
    }
  }
  return false;
}

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
  if (!freopen("/dev/null", "w", stdout)) abort();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  // The tool takes an ELF32 image (elf.h) and reads the header with no length or magic check, so anything shorter
  // than an Elf32_Ehdr or without the ELF magic is not an image: its fields would be fgetc() EOF fill, and fmemopen()
  // cannot map an empty buffer. Rejected (-1); seeds are real images, produced by tools/elfstrip as the firmware expects.
  if (size < sizeof(Elf32_Ehdr) || memcmp(data, "\x7f" "ELF", 4) != 0) return -1;
  if (tool_asserts_on(data, size)) return -1;
  g_data = data;
  g_size = size;
  g_stream = nullptr;
  CFlasherHarness flasher;
  CWndUserManager_ElfExecute((char *)"image.elf", flasher);
  if (g_stream) fclose(g_stream);
  return 0;
}
