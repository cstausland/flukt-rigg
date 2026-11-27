#pragma once

// Where Rigg reads and writes files. Every operation of the core takes its files through this
// interface, so that the same operations work on the disk, in memory (tests, WebAssembly) and
// in front ends that keep files elsewhere.

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace flukt {
class FileProvider;
}

namespace rigg {

/// A set of files. Paths use '/' and are relative to the current folder, or absolute.
class Files {
public:
    virtual ~Files() = default;

    /// The content of a file, or nothing if there is none.
    [[nodiscard]] virtual std::optional<std::string> read(const std::string& path) const = 0;

    /// Writes a file, making the folders it needs. Throws rigg::Error if it cannot.
    virtual void write(const std::string& path, const std::string& content) = 0;

    /// The files in a folder and in the folders below it, as paths relative to the folder,
    /// sorted. Empty if the folder does not exist.
    [[nodiscard]] virtual std::vector<std::string> list(const std::string& folder) const = 0;

    [[nodiscard]] virtual bool exists(const std::string& path) const { return read(path).has_value(); }
};

/// The files on the disk.
class DiskFiles final : public Files {
public:
    [[nodiscard]] std::optional<std::string> read(const std::string& path) const override;
    void write(const std::string& path, const std::string& content) override;
    [[nodiscard]] std::vector<std::string> list(const std::string& folder) const override;
    [[nodiscard]] bool exists(const std::string& path) const override;
};

/// Files kept in memory, by their normalised path.
class MemoryFiles final : public Files {
public:
    [[nodiscard]] std::optional<std::string> read(const std::string& path) const override;
    void write(const std::string& path, const std::string& content) override;
    [[nodiscard]] std::vector<std::string> list(const std::string& folder) const override;

    [[nodiscard]] const std::map<std::string, std::string>& all() const noexcept { return files_; }

private:
    std::map<std::string, std::string> files_;
};

/// Joins a path to the folder it is relative to; an absolute path stays as it is. The result
/// is normalised ("a/./b/../c" is "a/c") and uses '/'.
[[nodiscard]] std::string join_path(const std::string& folder, const std::string& path);

/// The folder a path is in: "a/b/c.jsonc" gives "a/b", "c.jsonc" gives "".
[[nodiscard]] std::string parent_folder(const std::string& path);

/// A path written relative to a folder, for messages and for the paths Rigg writes into files.
[[nodiscard]] std::string relative_path(const std::string& path, const std::string& folder);

/// A Flukt file provider that reads through `files`, so that Flukt's checks see the same files
/// as Rigg. `files` must outlive it.
[[nodiscard]] std::shared_ptr<const flukt::FileProvider> flukt_file_provider(const Files& files);

} // namespace rigg
