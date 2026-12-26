#ifndef RAVEL_TESTS_TEMP_DIR_HPP
#define RAVEL_TESTS_TEMP_DIR_HPP

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>

namespace ravel::tests {

// Отдельный каталог на экземпляр теста. create_directory атомарно разрешает
// коллизии между процессами, которые CTest запускает параллельно.
class TempDir {
 public:
  TempDir() {
    static std::atomic<std::uint64_t> counter{0};
    std::random_device random;
    for (int attempt = 0; attempt < 100; ++attempt) {
      const auto timestamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
      const auto sequence = counter.fetch_add(1, std::memory_order_relaxed);
      path_ = std::filesystem::temp_directory_path() /
              ("ravel-test-" + std::to_string(timestamp) + "-" + std::to_string(random()) + "-" +
               std::to_string(sequence));

      std::error_code ec;
      if (std::filesystem::create_directory(path_, ec)) {
        return;
      }
      if (ec && ec != std::errc::file_exists) {
        throw std::filesystem::filesystem_error("Cannot create test temporary directory", path_,
                                                ec);
      }
    }
    throw std::runtime_error("Cannot allocate unique test temporary directory");
  }

  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;

  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }

  [[nodiscard]] const std::filesystem::path& path() const {
    return path_;
  }

 private:
  std::filesystem::path path_;
};

}  // namespace ravel::tests

#endif  // RAVEL_TESTS_TEMP_DIR_HPP
