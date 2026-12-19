#include <iostream>
#include <fstream>
#include <random>
#include <vector>
#include <string>
#include <filesystem>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <algorithm> // std::min
#include <limits>

static const char *VERSION = "1.0.1";

uint64_t parse_size(const std::string &value) {
    if (value.empty()) {
        throw std::invalid_argument("empty size");
    }

    char suffix = value.back();
    uint64_t factor = 1;
    std::string digits = value;
    if (!std::isdigit(static_cast<unsigned char>(suffix))) {
        digits = value.substr(0, value.size() - 1);
        if (suffix == 'K' || suffix == 'k') {
            factor = 1024ull;
        } else if (suffix == 'M' || suffix == 'm') {
            factor = 1024ull * 1024ull;
        } else if (suffix == 'G' || suffix == 'g') {
            factor = 1024ull * 1024ull * 1024ull;
        } else {
            throw std::invalid_argument("invalid size suffix");
        }
    }

    if (digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos) {
        throw std::invalid_argument("invalid size value");
    }

    size_t pos = 0;
    uint64_t value_num = 0;
    try {
        value_num = std::stoull(digits, &pos);
    } catch (...) {
        throw std::out_of_range("size out of range");
    }
    if (pos != digits.size()) {
        throw std::invalid_argument("invalid size value");
    }
    if (factor != 0 && value_num > std::numeric_limits<uint64_t>::max() / factor) {
        throw std::out_of_range("size overflow");
    }
    uint64_t result = value_num * factor;
    if (result == 0) {
        throw std::invalid_argument("size must be greater than zero");
    }
    return result;
}

void print_usage(const char *prog) {
	std::cout << "Usage: " << prog << " [-v] [-h] [-f] [-p] [-o output_path] [-s size]\n";
	std::cout << "  -v            Show version and exit\n";
	std::cout << "  -h            Show this help\n";
	std::cout << "  -f            Force overwrite output file if it exists\n";
	std::cout << "  -p            Show progress while writing\n";
	std::cout << "  -o <path>     Output file path (default: random.bin)\n";
	std::cout << "  -s <size>     Output size in bytes, support K/M/G suffixes\n";
}

#if defined(__linux__)
static void fill_random_bytes(uint8_t *ptr, size_t len) {
    static std::ifstream urandom("/dev/urandom", std::ios::binary);
    if (!urandom) {
        throw std::runtime_error("cannot open /dev/urandom");
    }

    urandom.read(reinterpret_cast<char *>(ptr), static_cast<std::streamsize>(len));
    if (urandom.gcount() != static_cast<std::streamsize>(len)) {
        throw std::runtime_error("failed to read enough bytes from /dev/urandom");
    }
}

#elif defined(__FreeBSD__)
static void fill_random_bytes(uint8_t *ptr, size_t len) {
    arc4random_buf(ptr, len);
}
#elif defined(__APPLE__)
#include <Security/SecRandom.h>

static void fill_random_bytes(uint8_t *ptr, size_t len) {
    if (SecRandomCopyBytes(kSecRandomDefault, len, ptr) != errSecSuccess) {
        throw std::runtime_error("failed to generate random bytes on macOS");
    }
}
#elif defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>

static void fill_random_bytes(uint8_t *ptr, size_t len) {
    NTSTATUS status = BCryptGenRandom(
        NULL,
        ptr,
        static_cast<ULONG>(len),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG
    );

    if (status != 0) {
        throw std::runtime_error("failed to generate random bytes on Windows");
    }
}
#else
static void fill_random_bytes(uint8_t *ptr, size_t len) {
    static std::random_device rd;
    static std::mt19937_64 gen(rd());
    static std::uniform_int_distribution<uint32_t> dist(0, 0xFFFFFFFFu);

    size_t written = 0;
    while (written + 4 <= len) {
        uint32_t v = dist(gen);
        ptr[written + 0] = static_cast<uint8_t>(v & 0xFF);
        ptr[written + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
        ptr[written + 2] = static_cast<uint8_t>((v >> 16) & 0xFF);
        ptr[written + 3] = static_cast<uint8_t>((v >> 24) & 0xFF);
        written += 4;
    }

    if (written < len) {
        uint32_t v = dist(gen);
        for (size_t j = written; j < len; ++j) {
            ptr[j] = static_cast<uint8_t>(v & 0xFF);
            v >>= 8;
        }
    }
}
#endif

int main(int argc, char **argv) {
	std::string out_path = "random.bin";
	uint64_t size = 0;
	bool show_help = false;
	bool show_version = false;
	bool force_overwrite = false;
	bool show_progress = false;
	bool has_other_option = false;

	for (int i = 1; i < argc; ++i) {
		std::string a = argv[i];
		if (a == "-v") {
			if (show_help) {
				std::cerr << "Error: -h and -v cannot be combined\n";
				return 2;
			}
			if (has_other_option) {
				std::cerr << "Error: -v cannot be combined with other options\n";
				return 2;
			}
			show_version = true;
		} else if (a == "-h") {
			if (show_version) {
				std::cerr << "Error: -h and -v cannot be combined\n";
				return 2;
			}
			if (has_other_option) {
				std::cerr << "Error: -h cannot be combined with other options\n";
				return 2;
			}
			show_help = true;
		} else if (a == "-f") {
			if (show_help) {
				std::cerr << "Error: -h cannot be combined with other options\n";
				return 2;
			}
			if (show_version) {
				std::cerr << "Error: -v cannot be combined with other options\n";
				return 2;
			}
			has_other_option = true;
			force_overwrite = true;
		} else if (a == "-p") {
			if (show_help) {
				std::cerr << "Error: -h cannot be combined with other options\n";
				return 2;
			}
			if (show_version) {
				std::cerr << "Error: -v cannot be combined with other options\n";
				return 2;
			}
			has_other_option = true;
			show_progress = true;
		} else if (a == "-o") {
			if (show_help) {
				std::cerr << "Error: -h cannot be combined with other options\n";
				return 2;
			}
			if (show_version) {
				std::cerr << "Error: -v cannot be combined with other options\n";
				return 2;
			}
			has_other_option = true;
			if (i + 1 >= argc) {
				std::cerr << "Error: -o requires a path\n";
				return 2;
			}
			out_path = argv[++i];
		} else if (a == "-s") {
			if (show_help) {
				std::cerr << "Error: -h cannot be combined with other options\n";
				return 2;
			}
			if (show_version) {
				std::cerr << "Error: -v cannot be combined with other options\n";
				return 2;
			}
			has_other_option = true;
			if (i + 1 >= argc) {
				std::cerr << "Error: -s requires a size\n";
				return 2;
			}
			try {
				size = parse_size(argv[++i]);
			} catch (...) {
				std::cerr << "Error: invalid size\n";
				return 2;
			}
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
		std::cout << "RandomKey version " << VERSION << "\n";
		return 0;
	}

	if (size == 0) {
		std::cerr << "Error: size must be specified with -s and > 0\n";
		print_usage(argv[0]);
		return 2;
	}

	try {
		std::filesystem::path p(out_path);

		if (std::filesystem::exists(p) && !force_overwrite) {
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

		if (p.has_parent_path()) {
			std::filesystem::create_directories(p.parent_path());
		}

		std::ofstream ofs(out_path, std::ios::binary | std::ios::trunc);
		if (!ofs) {
			std::cerr << "Error: cannot open output file: " << out_path << "\n";
			return 3;
		}

		const size_t BUF_SIZE = 64u * 1024u; // 64 KiB buffer
		std::vector<uint8_t> buf(BUF_SIZE);

		uint64_t remaining = size;
		int last_percent = -1;
		while (remaining > 0) {
			size_t to_write = static_cast<size_t>(std::min<uint64_t>(BUF_SIZE, remaining));
			fill_random_bytes(buf.data(), to_write);

			ofs.write(reinterpret_cast<const char *>(buf.data()), to_write);
			if (!ofs) {
				std::cerr << "Error: write failed\n";
				return 4;
			}
			remaining -= to_write;
			if (show_progress) {
				const uint64_t written = size - remaining;
				const long double percent_value =
					static_cast<long double>(written) * 100.0L /
					static_cast<long double>(size);
				int percent = static_cast<int>(percent_value);
				if (percent != last_percent) {
					std::cout << "\rProgress: " << percent << "%" << std::flush;
					last_percent = percent;
				}
			}
		}
		ofs.close();
		if (!ofs) {
			std::cerr << "Error: failed to close output file\n";
			return 4;
		}
		if (show_progress) {
			std::cout << "\rProgress: 100%" << std::flush;
		}
		std::cout << "\n";
		std::cout << "Wrote " << size << " bytes to " << out_path << "\n";
	} catch (const std::exception &e) {
		std::cerr << "Exception: " << e.what() << "\n";
		return 5;
	}

	return 0;
}
