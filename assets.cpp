#include "preferences.h"
#include "assets.h"
#include "menu_layout.h"
#include <algorithm>
#include <cstring>
#include <format>
#include <fstream>
#include <stdexcept>

namespace {
constexpr size_t asset_limit = 64 * 1024 * 1024;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

uint32_t word(const Bytes& b, size_t off) {
    require(off <= b.size() && b.size() - off >= 4, "Truncated data field");
    uint32_t value;
    std::memcpy(&value, b.data() + off, 4); // Windows x64 is little-endian.
    return value;
}

Bytes read_at(std::ifstream& file, uint64_t off, size_t size) {
    require(size <= asset_limit, "Asset exceeds native reader limit");
    Bytes data(size);
    file.seekg(off);
    require(bool(file.read(reinterpret_cast<char*>(data.data()), size)), "Incomplete asset read");
    return data;
}

// Bounds-checked Windows port of PS_DecSlide (decomp/src/game.c).
Bytes decode_slide(const Bytes& src) {
    require(src.size() >= 12 && std::memcmp(src.data(), "SD0", 4) == 0, "Expected an SD0 asset");
    size_t end = word(src, 4), total = word(src, 8), pos = 12;
    require(end >= pos && end <= src.size() && total <= asset_limit, "Invalid SD0 sizes");
    auto next = [&]() {
        require(pos < end, "Truncated SD0 token");
        return src[pos++];
    };
    Bytes out;
    out.reserve(total);
    while (out.size() < total) {
        unsigned flags = next();
        for (int bit = 0; bit < 8 && out.size() < total; ++bit, flags >>= 1) {
            if (!(flags & 1)) {
                out.push_back(next());
                continue;
            }
            unsigned low = next(), high = next();
            unsigned kind = low & 15, dist = high * 16 + (low >> 4);
            unsigned count = kind;
            if (kind == 0) count = next() + 16;
            if (kind == 1) count = (low >> 4) + 3;
            if (kind == 2) count = dist + 18;
            require(count <= total - out.size(), "Invalid SD0 run length");
            if (kind == 1) out.insert(out.end(), count, static_cast<uint8_t>(high));
            else if (kind == 2) {
                while (count--) out.push_back(next());
            } else {
                require(dist && dist <= out.size(), "Invalid SD0 back reference");
                while (count--) out.push_back(out[out.size() - dist]);
            }
        }
    }
    return out;
}
}

ArchiveEntry archive_entry(const std::filesystem::path& archive, unsigned index) {
    std::ifstream file(archive, std::ios::binary);
    require(bool(file), "Cannot open AFSLIST0.AFS in the selected data folder");
    auto header = read_at(file, 0, 8);
    auto length = std::filesystem::file_size(archive);
    auto entries = word(header, 4);
    require(std::memcmp(header.data(), "AFS", 4) == 0 && index < entries &&
            8 + uint64_t(entries) * 8 <= length, "Invalid AFS directory");
    auto record = read_at(file, 8 + uint64_t(index) * 8, 8);
    auto offset = word(record, 0), size = word(record, 4);
    require(uint64_t(offset) + size <= length, "AFS entry extends past archive");
    return {offset, size};
}

Asset load_asset(const std::filesystem::path& archive, const std::filesystem::path& mods, unsigned index) {
    auto override_path = prefs::asset(mods,index);
    if (std::filesystem::exists(override_path)) {
        std::ifstream file(override_path, std::ios::binary);
        return {read_at(file, 0, std::filesystem::file_size(override_path)), true};
    }
    auto entry = archive_entry(archive, index);
    std::ifstream file(archive, std::ios::binary);
    return {decode_slide(read_at(file, entry.offset, entry.size)), false};
}

static Atlas read_indexed_image(const Bytes& data, size_t at, size_t& decoded_size) {
    require(word(data, at) == 0x18 && word(data, at + 12) == 1 && word(data, at + 16) == 16,
            "Expected a RenderWare image in indexed page");
    unsigned w = word(data, at + 24), h = word(data, at + 28), stride = word(data, at + 36);
    unsigned depth = word(data, at + 32);
    require(w && h && w <= stride && (depth == 4 || depth == 8), "Unsupported indexed page layout");
    uint64_t palette = at + 40 + uint64_t(stride) * h;
    require(palette <= data.size() && data.size() - palette >= (4u << depth), "Truncated indexed bitmap");
    size_t pixels = size_t(w) * h;
    require(pixels <= (asset_limit - decoded_size) / 4, "Font exceeds native texture limit");
    decoded_size += pixels * 4;
    Atlas page{w, h, Bytes(pixels * 4)};
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            unsigned color = data[at + 40 + size_t(y) * stride + x];
            require(color < (1u << depth), "Invalid indexed palette index");
            std::memcpy(&page.rgba[(size_t(y) * w + x) * 4], &data[palette + color * 4], 4);
        }
    }
    return page;
}

std::vector<Atlas> read_font(const Bytes& fig) {
    require(fig.size() >= 36 && std::memcmp(fig.data(), "FI", 2) == 0, "Expected a retail FI font");
    auto counts = word(fig, 4); // FsfFontInfo.numAS and numSJ in decomp/include/game_decls.h
    unsigned pages = (counts & 0xffff) + (counts >> 16);
    require(pages > 0 && pages <= (fig.size() - 32) / 4, "Truncated FIG page directory");
    std::vector<Atlas> result;
    size_t decoded_size = 0;
    for (unsigned i = 0; i < pages; ++i) {
        size_t at = word(fig, 32 + i * 4);
        result.push_back(read_indexed_image(fig, at, decoded_size));
    }
    return result;
}

std::vector<Atlas> read_title_pack(const Bytes& pack) {
    require(pack.size() >= 52 && std::memcmp(pack.data(), "MRG", 4) == 0 &&
            word(pack, 4) == pack.size() && word(pack, 8) == 10, "Expected the ten-image title MRG");
    std::vector<Atlas> images;
    size_t decoded_size = 0;
    for (unsigned i = 0; i < 10; ++i) {
        size_t offset = word(pack, 12 + i * 4) & ~3u;
        images.push_back(read_indexed_image(pack, offset, decoded_size));
    }
    return images;
}

Atlas read_merged_picture(const Bytes& data, unsigned member) {
    require(word(data,0)==0x47524d && member < word(data,8), "Missing merged image");
    size_t decoded = 0;
    return read_indexed_image(data,word(data,12+4ull*member) & ~3u,decoded);
}

Atlas read_picture(const Bytes& data, bool merged) {
    size_t decoded = 0;
    size_t offset = 0;
    if (merged) {
        require(data.size() >= 16 && std::memcmp(data.data(), "MRG", 4) == 0 && word(data, 8) > 0,
                "Expected portrait MRG");
        offset = word(data, 12) & ~3u;
    }
    return read_indexed_image(data, offset, decoded);
}

// Continue the plate with overlapping, unflipped samples of the disc artwork.
// Only use bare metal, avoiding the logo, copyright and portrait. Match each
// strip to the adjoining edge, then taper the light toward the outside.
Atlas menu::extend(const Atlas& image, bool title) {
    if (image.width != 512 || image.height < 448) return image;
    Atlas out{512 + 2 * margin, image.height, {}};
    out.rgba.resize(out.width * out.height * 4);
    auto pixel = [&](int x, int y, int c) { return image.rgba[(y * 512 + x) * 4 + c]; };
    auto smooth = [](float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3 - 2 * t);
    };
    for (int y = 0; y < int(image.height); ++y) {
        auto* row = out.rgba.data() + y * out.width * 4;
        std::copy_n(image.rgba.data() + y * 512 * 4, 512 * 4, row + margin * 4);
        for (int side : {0, 1}) {
            int edge = side ? 511 : 0, direction = side ? 1 : -1;
            auto sample = [&](int i, int c) {
                int stride = title ? 144 : 96;
                int band = y / stride, v = y % stride;
                auto patch = [&](int k, int dy) {
                    constexpr int circuit[2][4]{{8, 185, 105, 16}, {152, 39, 207, 110}};
                    int x = title ? circuit[side][k % 4] : (side ? 426 : 0);
                    return pixel(x + (side ? i : margin - 1 - i), (title ? 210 : 0) + dy, c);
                };
                float value = patch(band, v);
                if (band && v < 36) value += (patch(band-1, v+stride) - value) * (1 - smooth(v/36.f));
                return value;
            };
            for (int c = 0; c < 3; ++c) {
                float base = 0, donor = 0;
                for (int j = -24; j <= 24; ++j) {
                    int sy = std::clamp(y+j, 0, int(image.height)-1);
                    for (int x = 0; x < 5; ++x) base += pixel(edge-direction*x, sy, c);
                }
                base /= 245;
                for (int j = 0; j < margin; ++j) donor += sample(j, c);
                donor /= margin;
                for (int i = 0; i < margin; ++i) {
                    float t = (i+1.f) / margin;
                    float shade = 1.f - .38f * smooth(t);
                    float grain = (sample(i,c) - donor) * (title ? .52f : .95f);
                    float value = base + (pixel(edge,y,c) - base) * (1 - smooth(i/3.f));
                    value += grain * smooth(i/4.f);
                    auto* dst = row + 4 * (side ? margin + 512 + i : margin - 1 - i);
                    dst[c] = static_cast<uint8_t>(std::clamp(value * shade + .5f, 0.f, 255.f));
                    dst[3] = 255;
                }
            }
        }
    }
    return out;
}
