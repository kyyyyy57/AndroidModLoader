// Pencatat simbol (symbol dump) untuk GTA SA Android - AML mod
//
// Tujuan: mencari nama fungsi sentuhan layar (touch) di libGTASA.so tanpa PC,
// supaya weapon wheel bisa dihubungkan ke game.
//
// Cara kerja:
//  - ~10 detik setelah game jalan, mod membaca tabel simbol libGTASA.so dari memori.
//  - Nama simbol yang cocok kata kunci (touch, FindPlayerPed, SetCurrentWeapon, TimeScale,
//    NvEvent, Java_, CHud, CRadar) ditulis ke file teks:
//      /sdcard/Android/data/com.rockstargames.gtasa/files/sa_symbols.txt
//  - Kirim file itu ke saya.
//
// Mod ini hanya MEMBACA dan menulis satu file teks. Tidak mengubah game.
// Belum diuji di perangkat sungguhan.

#include <mod/amlmod.h>
#include <link.h>
#include <elf.h>
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <android/log.h>

MYMOD(net.local.sasymdump, SA Symbol Dump, 1.0, Anda)

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "SASymDump", __VA_ARGS__)

static const char* kOutPath =
    "/storage/emulated/0/Android/data/com.rockstargames.gtasa/files/sa_symbols.txt";

// Kata kunci (tanpa membedakan huruf besar/kecil)
static const char* kKeywords[] = {
    "touch", "FindPlayerPed", "SetCurrentWeapon", "TimeScale",
    "NvEvent", "Java_", "CHud", "CRadar", NULL
};

// Nama yang dicek keberadaannya secara persis (dipakai mod weapon wheel)
static const char* kExact[] = {
    "_Z13FindPlayerPedi",
    "_ZN4CPed16SetCurrentWeaponEi",
    "_ZN6CTimer13ms_fTimeScaleE",
    NULL
};

static const int kMaxLines = 4000;

struct LibInfo {
    const ElfW(Phdr)* phdr;
    int               phnum;
    ElfW(Addr)        base;
    bool              found;
};

static int FindLib(struct dl_phdr_info* info, size_t, void* data)
{
    LibInfo* li = (LibInfo*)data;
    if (info->dlpi_name && strstr(info->dlpi_name, "libGTASA.so")) {
        li->phdr = info->dlpi_phdr;
        li->phnum = (int)info->dlpi_phnum;
        li->base = info->dlpi_addr;
        li->found = true;
        return 1;
    }
    return 0;
}

static bool ContainsNoCase(const char* hay, const char* needle)
{
    size_t n = strlen(needle);
    if (n == 0) return true;
    for (const char* p = hay; *p; ++p) {
        size_t i = 0;
        while (i < n && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) ++i;
        if (i == n) return true;
    }
    return false;
}

static bool Matches(const char* name)
{
    for (int i = 0; kKeywords[i]; i++)
        if (ContainsNoCase(name, kKeywords[i])) return true;
    return false;
}

// Beberapa linker sudah mengubah d_ptr menjadi alamat absolut, beberapa belum.
static ElfW(Addr) Abs(ElfW(Addr) base, ElfW(Addr) p)
{
    return (p < base) ? base + p : p;
}

static void* DumpThread(void*)
{
    sleep(10);   // tunggu libGTASA.so selesai dimuat

    LibInfo li = {0, 0, 0, false};
    dl_iterate_phdr(FindLib, &li);

    FILE* out = fopen(kOutPath, "w");
    if (!out) { LOG("Tidak bisa menulis %s", kOutPath); return NULL; }

    if (!li.found) {
        fprintf(out, "libGTASA.so tidak ditemukan di memori.\n");
        fclose(out);
        return NULL;
    }

    // Cari segmen PT_DYNAMIC
    const ElfW(Dyn)* dyn = NULL;
    for (int i = 0; i < li.phnum; i++)
        if (li.phdr[i].p_type == PT_DYNAMIC) { dyn = (const ElfW(Dyn)*)(li.base + li.phdr[i].p_vaddr); break; }

    if (!dyn) {
        fprintf(out, "Segmen dynamic tidak ditemukan.\n");
        fclose(out);
        return NULL;
    }

    const ElfW(Sym)* symtab = NULL;
    const char* strtab = NULL;
    const uint32_t* hash = NULL;
    for (const ElfW(Dyn)* d = dyn; d->d_tag != DT_NULL; ++d) {
        if (d->d_tag == DT_SYMTAB) symtab = (const ElfW(Sym)*)Abs(li.base, d->d_un.d_ptr);
        else if (d->d_tag == DT_STRTAB) strtab = (const char*)Abs(li.base, d->d_un.d_ptr);
        else if (d->d_tag == DT_HASH) hash = (const uint32_t*)Abs(li.base, d->d_un.d_ptr);
    }

    if (!symtab || !strtab) {
        fprintf(out, "Tabel simbol tidak ditemukan.\n");
        fclose(out);
        return NULL;
    }

    // Jumlah simbol: dari DT_HASH (nchain) bila ada, jika tidak tebak dari jarak symtab -> strtab
    size_t count = 0;
    if (hash) count = hash[1];
    else if ((const char*)symtab < strtab) count = ((size_t)(strtab - (const char*)symtab)) / sizeof(ElfW(Sym));
    if (count == 0 || count > 400000) {
        fprintf(out, "Jumlah simbol tidak masuk akal: %zu\n", count);
        fclose(out);
        return NULL;
    }

    fprintf(out, "SA Symbol Dump\njumlah simbol: %zu\n\n", count);

    // Cek nama persis
    fprintf(out, "== CEK NAMA YANG DIPAKAI MOD ==\n");
    for (int e = 0; kExact[e]; e++) {
        bool ok = false;
        for (size_t i = 0; i < count; i++) {
            if (symtab[i].st_shndx == SHN_UNDEF || symtab[i].st_name == 0) continue;
            if (strcmp(strtab + symtab[i].st_name, kExact[e]) == 0) { ok = true; break; }
        }
        fprintf(out, "%s : %s\n", kExact[e], ok ? "ADA" : "TIDAK ADA");
    }

    // Daftar simbol yang cocok kata kunci
    fprintf(out, "\n== SIMBOL COCOK KATA KUNCI ==\n");
    int lines = 0;
    for (size_t i = 0; i < count && lines < kMaxLines; i++) {
        if (symtab[i].st_shndx == SHN_UNDEF || symtab[i].st_name == 0) continue;
        const char* name = strtab + symtab[i].st_name;
        if (Matches(name)) { fprintf(out, "%s\n", name); lines++; }
    }
    fprintf(out, "\n(total %d baris)\n", lines);
    fclose(out);
    LOG("Selesai. %d simbol ditulis ke %s", lines, kOutPath);
    return NULL;
}

ON_MOD_PRELOAD()
{
    pthread_t t;
    if (pthread_create(&t, NULL, DumpThread, NULL) == 0) pthread_detach(t);
}
