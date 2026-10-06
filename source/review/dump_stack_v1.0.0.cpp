#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

struct Span { ULONG64 address, size; const BYTE* data; };
struct Image { ULONG64 base; DWORD size; std::wstring path; std::vector<BYTE> data; };
static std::vector<Span> spans;
static std::vector<Image> images;
static HANDLE symbolProcess = GetCurrentProcess();

static const BYTE* imageRva(const Image& img, ULONG64 rva) {
    if (img.data.size() < sizeof(IMAGE_DOS_HEADER)) return nullptr;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img.data.data());
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(img.data.data() + dos->e_lfanew);
    const auto section = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (rva < section[i].VirtualAddress || rva - section[i].VirtualAddress >= section[i].SizeOfRawData) continue;
        const auto offset = section[i].PointerToRawData + rva - section[i].VirtualAddress;
        return offset < img.data.size() ? img.data.data() + offset : nullptr;
    }
    return nullptr;
}

static DWORD64 CALLBACK moduleBase(HANDLE, DWORD64 address) {
    for (const auto& img : images)
        if (address >= img.base && address - img.base < img.size) return img.base;
    return 0;
}

static PVOID CALLBACK functionTable(HANDLE, DWORD64 address) {
    for (const auto& img : images) {
        if (address < img.base || address - img.base >= img.size || img.data.empty()) continue;
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img.data.data());
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(img.data.data() + dos->e_lfanew);
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        const auto entries = reinterpret_cast<const RUNTIME_FUNCTION*>(imageRva(img, dir.VirtualAddress));
        if (!entries) return nullptr;
        for (DWORD i = 0; i < dir.Size / sizeof(RUNTIME_FUNCTION); ++i)
            if (address - img.base >= entries[i].BeginAddress && address - img.base < entries[i].EndAddress)
                return const_cast<RUNTIME_FUNCTION*>(entries + i);
    }
    return nullptr;
}

static BOOL CALLBACK readMemory(HANDLE, DWORD64 address, PVOID buffer, DWORD size, LPDWORD read) {
    for (const auto& span : spans) {
        if (address >= span.address && address - span.address < span.size) {
            const auto amount = static_cast<DWORD>(std::min<ULONG64>(size, span.size - (address - span.address)));
            memcpy(buffer, span.data + (address - span.address), amount);
            *read = amount;
            return TRUE;
        }
    }
    for (const auto& img : images) {
        if (address < img.base || address - img.base >= img.size || img.data.empty()) continue;
        const auto rva = address - img.base;
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img.data.data());
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(img.data.data() + dos->e_lfanew);
        const auto section = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            if (rva < section[i].VirtualAddress || rva - section[i].VirtualAddress >= section[i].SizeOfRawData) continue;
            const auto offset = section[i].PointerToRawData + rva - section[i].VirtualAddress;
            const auto amount = static_cast<DWORD>(std::min<ULONG64>(size, section[i].SizeOfRawData - (rva - section[i].VirtualAddress)));
            if (offset + amount > img.data.size()) return FALSE;
            memcpy(buffer, img.data.data() + offset, amount);
            *read = amount;
            return TRUE;
        }
    }
    *read = 0;
    return FALSE;
}

static void printAddress(ULONG64 address) {
    for (const auto& img : images) {
        if (address < img.base || address - img.base >= img.size) continue;
        const auto name = img.path.substr(img.path.find_last_of(L"\\/") + 1);
        std::printf("%ls+0x%llx", name.c_str(), address - img.base);
        if (!img.data.empty()) {
            const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img.data.data());
            const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(img.data.data() + dos->e_lfanew);
            const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
            const auto exp = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(imageRva(img, dir.VirtualAddress));
            if (exp) {
                const auto functions = reinterpret_cast<const DWORD*>(imageRva(img, exp->AddressOfFunctions));
                const auto names = reinterpret_cast<const DWORD*>(imageRva(img, exp->AddressOfNames));
                const auto ordinals = reinterpret_cast<const WORD*>(imageRva(img, exp->AddressOfNameOrdinals));
                DWORD closest = 0;
                const char* closestName = nullptr;
                if (functions && names && ordinals) for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
                    const auto rva = functions[ordinals[i]];
                    if (rva <= address - img.base && rva > closest) {
                        closest = rva;
                        closestName = reinterpret_cast<const char*>(imageRva(img, names[i]));
                    }
                }
                if (closestName) std::printf(" {nearest export %s+0x%llx}", closestName, address - img.base - closest);
            }
        }
        break;
    }
    BYTE storage[sizeof(SYMBOL_INFO) + 1024] = {};
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 1023;
    ULONG64 delta = 0;
    if (SymFromAddr(symbolProcess, address, &delta, symbol))
        std::printf(" (%s+0x%llx)", symbol->Name, delta);
    std::printf(" [0x%llx]\n", address);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    if (argc == 4 && std::wstring(argv[1]) == L"--capture-test") {
        const DWORD pid = wcstoul(argv[2], nullptr, 10);
        const HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        wchar_t processPath[32768] = {};
        DWORD length = 32768;
        if (!process || !QueryFullProcessImageNameW(process, 0, processPath, &length)) return 10;
        const std::wstring path(processPath);
        const std::wstring suffix = L"\\CharacterCreator\\build\\tests\\worker_threads.exe";
        if (path.size() < suffix.size() || path.substr(path.size() - suffix.size()) != suffix) return 11;
        const HANDLE output = CreateFileW(argv[3], GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        if (output == INVALID_HANDLE_VALUE) return 12;
        const BOOL written = MiniDumpWriteDump(process, pid, output, MiniDumpNormal, nullptr, nullptr, nullptr);
        std::printf("Captured owned test PID %lu: %d (error %lu)\n", pid, written, GetLastError());
        CloseHandle(output);
        CloseHandle(process);
        return written ? 0 : 13;
    }
    const HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return 3;
    const HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    auto* dump = static_cast<BYTE*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    if (!dump) return 4;
    MINIDUMP_DIRECTORY* dir = nullptr;
    void* stream = nullptr;
    ULONG streamSize = 0;
    if (MiniDumpReadDumpStream(dump, Memory64ListStream, &dir, &stream, &streamSize)) {
        const auto list = static_cast<MINIDUMP_MEMORY64_LIST*>(stream);
        ULONG64 offset = list->BaseRva;
        for (ULONG64 i = 0; i < list->NumberOfMemoryRanges; ++i) {
            const auto& entry = list->MemoryRanges[i];
            spans.push_back({entry.StartOfMemoryRange, entry.DataSize, dump + offset});
            offset += entry.DataSize;
        }
    }
    if (MiniDumpReadDumpStream(dump, MemoryListStream, &dir, &stream, &streamSize)) {
        const auto list = static_cast<MINIDUMP_MEMORY_LIST*>(stream);
        for (ULONG i = 0; i < list->NumberOfMemoryRanges; ++i) {
            const auto& entry = list->MemoryRanges[i];
            spans.push_back({entry.StartOfMemoryRange, entry.Memory.DataSize, dump + entry.Memory.Rva});
        }
    }
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_EXACT_SYMBOLS);
    if (!SymInitialize(symbolProcess, "", FALSE)) return 5;
    if (!MiniDumpReadDumpStream(dump, ModuleListStream, &dir, &stream, &streamSize)) return 6;
    const auto modules = static_cast<MINIDUMP_MODULE_LIST*>(stream);
    for (ULONG i = 0; i < modules->NumberOfModules; ++i) {
        const auto& mod = modules->Modules[i];
        const auto name = reinterpret_cast<MINIDUMP_STRING*>(dump + mod.ModuleNameRva);
        Image img{mod.BaseOfImage, mod.SizeOfImage, std::wstring(name->Buffer, name->Length / sizeof(wchar_t)), {}};
        const HANDLE imageFile = CreateFileW(img.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (imageFile != INVALID_HANDLE_VALUE) {
            const DWORD bytes = GetFileSize(imageFile, nullptr);
            if (bytes != INVALID_FILE_SIZE && bytes < 256 * 1024 * 1024) {
                img.data.resize(bytes);
                DWORD got = 0;
                if (!ReadFile(imageFile, img.data.data(), bytes, &got, nullptr) || got != bytes) img.data.clear();
            }
            CloseHandle(imageFile);
        }
        const auto loaded = SymLoadModuleExW(symbolProcess, nullptr, img.path.c_str(), nullptr, mod.BaseOfImage, mod.SizeOfImage, nullptr, 0);
        if (img.path.find(L"Qt5Core") != std::wstring::npos || img.path.find(L"ChineseHook") != std::wstring::npos)
            std::printf("module %ls image bytes %zu symbols %llx error %lu\n", img.path.c_str(), img.data.size(), loaded, GetLastError());
        images.push_back(std::move(img));
    }
    if (MiniDumpReadDumpStream(dump, ExceptionStream, &dir, &stream, &streamSize)) {
    const auto exception = static_cast<MINIDUMP_EXCEPTION_STREAM*>(stream);
    CONTEXT context = *reinterpret_cast<CONTEXT*>(dump + exception->ThreadContext.Rva);
    std::printf("thread %lu exception 0x%lx param0 0x%llx\n", exception->ThreadId, exception->ExceptionRecord.ExceptionCode, exception->ExceptionRecord.ExceptionInformation[0]);
    printAddress(context.Rip);
    STACKFRAME64 frame = {};
    frame.AddrPC = {context.Rip, 0, AddrModeFlat};
    frame.AddrStack = {context.Rsp, 0, AddrModeFlat};
    frame.AddrFrame = {context.Rbp, 0, AddrModeFlat};
    for (int i = 0; i < 90; ++i) {
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, symbolProcess, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(exception->ThreadId)), &frame, &context, readMemory, functionTable, moduleBase, nullptr)) break;
        if (!frame.AddrPC.Offset) break;
        std::printf("%02d sp=0x%llx ", i, frame.AddrStack.Offset);
        printAddress(frame.AddrPC.Offset);
    }
    }
    if (argc > 2 && MiniDumpReadDumpStream(dump, ThreadListStream, &dir, &stream, &streamSize)) {
        const auto threads = static_cast<MINIDUMP_THREAD_LIST*>(stream);
        std::printf("all threads: %lu\n", threads->NumberOfThreads);
        for (ULONG i = 0; i < threads->NumberOfThreads; ++i) {
            const auto& thread = threads->Threads[i];
            CONTEXT ctx = *reinterpret_cast<CONTEXT*>(dump + thread.ThreadContext.Rva);
            STACKFRAME64 stack = {};
            stack.AddrPC = {ctx.Rip, 0, AddrModeFlat};
            stack.AddrStack = {ctx.Rsp, 0, AddrModeFlat};
            stack.AddrFrame = {ctx.Rbp, 0, AddrModeFlat};
            std::vector<ULONG64> addresses;
            bool qt = false, hook = false;
            for (int n = 0; n < 55; ++n) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, symbolProcess, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(thread.ThreadId)), &stack, &ctx, readMemory, functionTable, moduleBase, nullptr) || !stack.AddrPC.Offset) break;
                addresses.push_back(stack.AddrPC.Offset);
                for (const auto& img : images) {
                    if (stack.AddrPC.Offset < img.base || stack.AddrPC.Offset - img.base >= img.size) continue;
                    if (img.path.find(L"Qt5") != std::wstring::npos) qt = true;
                    if (img.path.find(L"ChineseHook") != std::wstring::npos) hook = true;
                }
            }
            if (!qt && !hook) continue;
            std::printf("THREAD %lu QT=%d HOOK=%d\n", thread.ThreadId, qt, hook);
            for (size_t n = 0; n < std::min<size_t>(addresses.size(), hook ? 55 : 18); ++n) {
                std::printf("%02zu ", n);
                printAddress(addresses[n]);
            }
        }
    }
    SymCleanup(symbolProcess);
    UnmapViewOfFile(dump);
    CloseHandle(mapping);
    CloseHandle(file);
    return 0;
}
