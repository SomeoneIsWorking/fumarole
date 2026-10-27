#pragma once

#include <filesystem>
#include <string>

namespace fumarole::account {

// Writes `text` as a QR code PNG (black on white, quiet zone included).
void write_qr_png(const std::string& text, const std::filesystem::path& path);

} // namespace fumarole::account
