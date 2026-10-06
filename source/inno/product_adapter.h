// CharacterCreator-specific adapter for the installer directory checks.
#include "product_config.h"

std::wstring hostName(const std::wstring&) { return kHostPattern; }
bool productQt(const std::wstring& root) {
    return CharacterCreatorQtCompatibility::completeFamily(root, 5);
}
