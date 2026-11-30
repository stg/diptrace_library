#pragma once

#include <diptrace/io.hpp>

#include <memory>

namespace diptrace::detail {

// Keep staged bytes private until the caller has handled the report.
class StagedSave {
public:
    explicit StagedSave(const std::filesystem::path& destination);
    StagedSave(const StagedSave&) = delete;
    StagedSave& operator=(const StagedSave&) = delete;
    ~StagedSave();

    void encode(const Document&, Format, const WriteContext&) const;
    void publish() const;
    void discard() noexcept;

private:
    std::filesystem::path destination_, publication_, directory_, file_;
};

[[nodiscard]] std::unique_ptr<StagedSave> prepare_write_file(
    const std::filesystem::path&, const Document&, Format, const WriteContext&);

} // namespace diptrace::detail
