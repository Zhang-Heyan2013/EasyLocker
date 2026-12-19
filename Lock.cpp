#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include <cctype>
#include <cstdint>
#include <charconv>
#include <limits>
#include <iomanip>

static const char *VERSION = "1.0.1";
static constexpr size_t MAX_BLOCK_KB = 64 * 1024;

bool hex_to_bytes(const std::string &hex, std::vector<uint8_t> &out) {
    if ((hex.size() & 1) != 0) return false;
    out.clear();
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        auto to_nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        int hi = to_nibble(hex[i]);
        int lo = to_nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return true;
}

void print_usage(const char *prog) {
    std::cout << "Usage: " << prog << " (-k key_path | -x hex_key) -i input_file [-o output_file] [-v] [-f] [-p] [-m block_kb]\n";
    std::cout << "  -v            Show version and exit\n";
    std::cout << "  -k <path>     Key file path\n";
    std::cout << "  -x <hex>      Key as a hex string (even length, case-insensitive)\n";
    std::cout << "  -i <path>     Input file to encrypt/decrypt\n";
    std::cout << "  -o <path>     Output file path (default: same directory, prefix out_)\n";
    std::cout << "  -f            Force overwrite output file if it exists\n";
    std::cout << "  -p            Show progress while processing\n";
    std::cout << "  -m <KB>       Block size in KB for processing (default 1024 KB, max 65536 KB)\n";
}

int main(int argc, char **argv) {
    std::string key_path;
    std::string hex_key;
    std::string in_path;
    std::string out_path;
    size_t block_kb = 1024;
    bool show_help = false;
    bool show_version = false;
    bool has_other_option = false;
    bool force_overwrite = false;
    bool show_progress = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-v") {
            if (show_help) { std::cerr << "Error: -h and -v cannot be combined\n"; return 2; }
            if (has_other_option) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            show_version = true;
        } else if (a == "-f") {
            if (show_help) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            if (show_version) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            has_other_option = true;
            force_overwrite = true;
        } else if (a == "-p") {
            if (show_help) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            if (show_version) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            has_other_option = true;
            show_progress = true;
        } else if (a == "-k") {
            if (show_help) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            if (show_version) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            has_other_option = true;
            if (i + 1 >= argc) { std::cerr << "Error: -k requires a path\n"; return 2; }
            key_path = argv[++i];
        } else if (a == "-x") {
            if (show_help) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            if (show_version) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            has_other_option = true;
            if (i + 1 >= argc) { std::cerr << "Error: -x requires a hex string\n"; return 2; }
            hex_key = argv[++i];
        } else if (a == "-i") {
            if (show_help) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            if (show_version) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            has_other_option = true;
            if (i + 1 >= argc) { std::cerr << "Error: -i requires a path\n"; return 2; }
            in_path = argv[++i];
        } else if (a == "-o") {
            if (show_help) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            if (show_version) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            has_other_option = true;
            if (i + 1 >= argc) { std::cerr << "Error: -o requires a path\n"; return 2; }
            out_path = argv[++i];
        } else if (a == "-m") {
            if (show_help) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            if (show_version) { std::cerr << "Error: -v cannot be combined with other options\n"; return 2; }
            has_other_option = true;
            if (i + 1 >= argc) { std::cerr << "Error: -m requires a value\n"; return 2; }
            const std::string value = argv[++i];
            if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos) {
                std::cerr << "Error: invalid -m value\n";
                return 2;
            }
            unsigned long parsed = 0;
            auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (result.ec != std::errc() || result.ptr != value.data() + value.size() || parsed == 0) {
                std::cerr << "Error: invalid -m value\n";
                return 2;
            }
            if (parsed > std::numeric_limits<size_t>::max() / 1024ull) {
                std::cerr << "Error: -m value is too large\n";
                return 2;
            }
            if (parsed > MAX_BLOCK_KB) {
                std::cerr << "Error: -m value exceeds the maximum of " << MAX_BLOCK_KB << " KB\n";
                return 2;
            }
            block_kb = static_cast<size_t>(parsed);
        } else if (a == "-h") {
            if (show_version) { std::cerr << "Error: -h and -v cannot be combined\n"; return 2; }
            if (has_other_option) { std::cerr << "Error: -h cannot be combined with other options\n"; return 2; }
            show_help = true;
        } else {
            std::cerr << "Unknown option: " << a << "\n";
            print_usage(argv[0]);
            return 2;
        }
    }

    if (show_help) {
        print_usage(argv[0]);
        return 0;
    }

    if (show_version) {
        std::cout << "Lock version " << VERSION << "\n";
        return 0;
    }

    if (key_path.empty() && hex_key.empty()) {
        std::cerr << "Error: key must be provided with -k or -x\n";
        return 2;
    }
    if (!key_path.empty() && !hex_key.empty()) {
        std::cerr << "Error: specify only one of -k or -x\n";
        return 2;
    }
    if (in_path.empty()) {
        std::cerr << "Error: input file (-i) is required\n";
        return 2;
    }

    try {
        std::vector<uint8_t> key;
        if (!hex_key.empty()) {
            if (!hex_to_bytes(hex_key, key)) {
                std::cerr << "Error: invalid hex key string\n";
                return 2;
            }
        } else {
            std::ifstream kf(key_path, std::ios::binary);
            if (!kf) { std::cerr << "Error: cannot open key file: " << key_path << "\n"; return 3; }
            key.assign(std::istreambuf_iterator<char>(kf), std::istreambuf_iterator<char>());
            kf.close();
        }
        if (key.empty()) { std::cerr << "Error: key is empty\n"; return 4; }

        // open input
        std::ifstream inf(in_path, std::ios::binary);
        if (!inf) { std::cerr << "Error: cannot open input file: " << in_path << "\n"; return 3; }

        // prepare output path
        if (out_path.empty()) {
            std::filesystem::path p(in_path);
            std::filesystem::path dir = p.parent_path();
            std::string name = p.filename().string();
            out_path = (dir / (std::string("out_") + name)).string();
        }

        if (std::filesystem::exists(out_path) && !force_overwrite) {
            std::cout << "Output file exists: " << out_path << ". Overwrite? Type 'yes' or 'on' to confirm [no]: ";
            std::string ans;
            if (!std::getline(std::cin, ans)) {
                std::cerr << "No input, aborting.\n";
                return 6;
            }
            for (char &c : ans) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (!(ans == "yes" || ans == "on")) {
                std::cerr << "Aborted: not overwriting.\n";
                return 6;
            }
        }

        std::error_code ec;
        if (!out_path.empty() && std::filesystem::exists(out_path, ec) &&
            std::filesystem::equivalent(in_path, out_path, ec)) {
            std::cerr << "Error: input and output file must be different\n";
            return 2;
        }

        const size_t BUF_SIZE = block_kb * 1024;
        std::vector<uint8_t> buf(BUF_SIZE);

        std::ofstream outf(out_path, std::ios::binary | std::ios::trunc);
        if (!outf) { std::cerr << "Error: cannot open output file: " << out_path << "\n"; return 3; }

        size_t key_len = key.size();
        size_t key_pos = 0;

        uint64_t processed = 0;
        while (inf) {
            inf.read(reinterpret_cast<char *>(buf.data()), static_cast<std::streamsize>(BUF_SIZE));
            std::streamsize got = inf.gcount();
            if (got <= 0) break;
            for (std::streamsize i = 0; i < got; ++i) {
                buf[i] ^= key[key_pos];
                key_pos = (key_pos + 1) % key_len;
            }
            outf.write(reinterpret_cast<const char *>(buf.data()), got);
            if (!outf) { std::cerr << "Error: write failed\n"; return 5; }
            if (show_progress) {
                processed += static_cast<uint64_t>(got);
                std::cout << "\rProcessed " << std::setw(12) << processed << " bytes" << std::flush;
            }
        }

        if (inf.bad()) { std::cerr << "Error: failed while reading input file\n"; return 5; }
        inf.close();
        outf.close();
        if (!outf) { std::cerr << "Error: failed to close output file\n"; return 5; }
        std::cout << "Processed " << in_path << " -> " << out_path << "\n";
    } catch (const std::exception &e) {
        std::cerr << "Exception: " << e.what() << "\n";
        return 6;
    }

    return 0;
}