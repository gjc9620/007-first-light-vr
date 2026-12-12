// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include <memory>
// A private child of the supplied directory, never the caller's directory.
class ScratchDirectory {
    std::filesystem::path child;
public:
    explicit ScratchDirectory(const std::filesystem::path& parent);
    ScratchDirectory(const ScratchDirectory&)=delete;
    ScratchDirectory& operator=(const ScratchDirectory&)=delete;
    ~ScratchDirectory();
    const std::filesystem::path& path() const { return child; }
    void publish(const std::filesystem::path& destination);
};

class SurfaceKernel {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    SurfaceKernel(const std::filesystem::path& shader,bool hardware);
    ~SurfaceKernel();
    void dispatch(const std::filesystem::path& input,const std::filesystem::path& output);
};
void dispatch_surface(const std::filesystem::path& shader,const std::filesystem::path& input,
                      const std::filesystem::path& output,bool hardware);
void self_test(const std::filesystem::path& folder);
