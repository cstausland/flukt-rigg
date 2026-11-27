#include <rigg/error.hpp>
#include <rigg/files.hpp>

#include <flukt/core/error.hpp>
#include <flukt/io/files.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace rigg {

namespace fs = std::filesystem;

namespace {

// Paths are UTF-8 in Rigg's strings; std::filesystem takes them as char8_t to be sure of that
// on Windows, where a plain string would be read in the local code page.
fs::path to_path(const std::string& path) {
    return fs::path(std::u8string(path.begin(), path.end()));
}

std::string from_path(const fs::path& path) {
    const std::u8string s = path.generic_u8string();
    return std::string(s.begin(), s.end());
}

std::string normalise(const std::string& path) {
    if (path.empty()) {
        return {};
    }
    std::string out = from_path(to_path(path).lexically_normal());
    while (out.size() > 1 && out.back() == '/' && !(out.size() == 3 && out[1] == ':')) {
        out.pop_back();
    }
    if (out == ".") {
        return {};
    }
    return out;
}

class FluktFiles final : public flukt::FileProvider {
public:
    explicit FluktFiles(const Files& files) : files_(files) {}
    std::string read(const std::string& path, const std::string& base_dir) const override {
        const std::string full = join_path(base_dir, path);
        if (auto content = files_.read(full)) {
            return *std::move(content);
        }
        throw flukt::Error("cannot read the file '" + full + "'");
    }

private:
    const Files& files_;
};

} // namespace

std::optional<std::string> DiskFiles::read(const std::string& path) const {
    std::error_code ec;
    if (!fs::is_regular_file(to_path(path), ec)) {
        return std::nullopt;
    }
    std::ifstream in(to_path(path), std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

void DiskFiles::write(const std::string& path, const std::string& content) {
    const fs::path p = to_path(path);
    std::error_code ec;
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
        if (ec) {
            throw Error("cannot make the folder '" + from_path(p.parent_path()) + "': " + ec.message());
        }
    }
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << content;
    out.close();
    if (!out) {
        throw Error("cannot write the file '" + path + "'");
    }
}

std::vector<std::string> DiskFiles::list(const std::string& folder) const {
    std::vector<std::string> out;
    std::error_code ec;
    const fs::path root = to_path(folder.empty() ? "." : folder);
    if (!fs::is_directory(root, ec)) {
        return out;
    }
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_regular_file(ec)) {
            out.push_back(from_path(it->path().lexically_relative(root)));
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool DiskFiles::exists(const std::string& path) const {
    std::error_code ec;
    return fs::is_regular_file(to_path(path), ec);
}

std::optional<std::string> MemoryFiles::read(const std::string& path) const {
    const auto it = files_.find(normalise(path));
    if (it == files_.end()) {
        return std::nullopt;
    }
    return it->second;
}

void MemoryFiles::write(const std::string& path, const std::string& content) {
    files_[normalise(path)] = content;
}

std::vector<std::string> MemoryFiles::list(const std::string& folder) const {
    const std::string root = normalise(folder);
    const std::string prefix = root.empty() ? "" : root + "/";
    std::vector<std::string> out;
    for (const auto& [path, content] : files_) {
        if (path.compare(0, prefix.size(), prefix) == 0) {
            out.push_back(path.substr(prefix.size()));
        }
    }
    return out;
}

std::string join_path(const std::string& folder, const std::string& path) {
    const fs::path p = to_path(path);
    if (folder.empty() || p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        return normalise(path);
    }
    return normalise(from_path(to_path(folder) / p));
}

std::string parent_folder(const std::string& path) {
    return normalise(from_path(to_path(normalise(path)).parent_path()));
}

std::string relative_path(const std::string& path, const std::string& folder) {
    if (folder.empty()) {
        return normalise(path);
    }
    const std::string out = from_path(to_path(normalise(path)).lexically_relative(to_path(normalise(folder))));
    return out.empty() ? normalise(path) : out;
}

std::shared_ptr<const flukt::FileProvider> flukt_file_provider(const Files& files) {
    return std::make_shared<FluktFiles>(files);
}

} // namespace rigg
