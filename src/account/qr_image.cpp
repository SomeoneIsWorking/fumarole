#include "account/qr_image.h"

#include "fs/atomic_file.h"

#include <png.h>
#include <qrencode.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::account {

namespace {

constexpr int kScale = 8;
constexpr int kQuietModules = 4;

struct QrDeleter {
    void operator()(QRcode* code) const {
        QRcode_free(code);
    }
};

void append_png_bytes(png_structp png, png_bytep data, png_size_t length) {
    static_cast<std::string*>(png_get_io_ptr(png))
        ->append(reinterpret_cast<const char*>(data), length);
}

void flush_nothing(png_structp /*png*/) {
}

} // namespace

void write_qr_png(const std::string& text, const std::filesystem::path& path) {
    std::unique_ptr<QRcode, QrDeleter> code(
        QRcode_encodeString(text.c_str(), 0, QR_ECLEVEL_M, QR_MODE_8, 1));
    if (!code) {
        throw std::runtime_error("QR encoding failed");
    }
    const int modules = code->width + 2 * kQuietModules;
    const int size = modules * kScale;
    std::vector<png_byte> pixels(static_cast<size_t>(size) * size, 0xFF);
    for (int y = 0; y < code->width; ++y) {
        for (int x = 0; x < code->width; ++x) {
            if ((code->data[y * code->width + x] & 1U) == 0) {
                continue;
            }
            for (int dy = 0; dy < kScale; ++dy) {
                for (int dx = 0; dx < kScale; ++dx) {
                    int px = (x + kQuietModules) * kScale + dx;
                    int py = (y + kQuietModules) * kScale + dy;
                    pixels[static_cast<size_t>(py) * size + px] = 0;
                }
            }
        }
    }

    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    png_infop info = png != nullptr ? png_create_info_struct(png) : nullptr;
    if (info == nullptr) {
        png_destroy_write_struct(&png, nullptr);
        throw std::runtime_error("libpng init failed");
    }
    std::vector<png_bytep> rows(static_cast<size_t>(size));
    for (int y = 0; y < size; ++y) {
        rows[y] = pixels.data() + static_cast<size_t>(y) * size;
    }
    std::string encoded;
    png_set_write_fn(png, &encoded, append_png_bytes, flush_nothing);
    png_set_IHDR(png, info, size, size, 8, PNG_COLOR_TYPE_GRAY, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_rows(png, info, rows.data());
    png_write_png(png, info, PNG_TRANSFORM_IDENTITY, nullptr);
    png_destroy_write_struct(&png, &info);
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, encoded, fs::kPrivateFile);
}

} // namespace fumarole::account
