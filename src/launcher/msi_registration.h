#pragma once

#include <string>

namespace fumarole::launcher {

// Whether the product's cached package (`LocalPackage`) is on disk; without it, and without its
// install source, Windows Installer can neither repair nor remove the product.
bool has_cached_package(const std::wstring& product_code);

// Removes a product's Windows Installer registration as msizap does: its product, feature and
// install-property keys, its claim on each component, its upgrade code entry and its uninstall
// entry. What it installed stays, for the products that share those components to remove.
bool forget_product(const std::wstring& product_code);

} // namespace fumarole::launcher
