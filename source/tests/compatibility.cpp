#include "../qt_compatibility.h"
#include <iostream>
int wmain(int argc, wchar_t** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    if (argc != 3 && (argc != 4 || wcscmp(argv[3], L"reject") != 0)) return 2;
    using CharacterCreatorQtCompatibility::supportedRuntime;
    if (!supportedRuntime("5.12.0", 5) || !supportedRuntime("5.15.2", 5) ||
        supportedRuntime("5.6.1", 5) || supportedRuntime("5.11.3", 5) ||
        supportedRuntime("6.15.2", 5) || supportedRuntime("5.15.bad", 5) ||
        supportedRuntime("5.15.2.extra", 5) || supportedRuntime("5", 5) ||
        supportedRuntime("", 5) || supportedRuntime(nullptr, 5)) return 3;
    const bool family = CharacterCreatorQtCompatibility::completeFamily(argv[2], 5);
    const auto error = family
        ? CharacterCreatorQtCompatibility::missingQtImport(argv[1], argv[2])
        : std::wstring(L"Unsupported Qt family");
    const bool supported = family && error.empty();
    const bool expected = argc == 3;
    std::cout << "family=" << family
              << " imports=" << (error.empty() ? "PASS" : "REJECTED") << "\n";
    return supported == expected ? 0 : 1;
}
