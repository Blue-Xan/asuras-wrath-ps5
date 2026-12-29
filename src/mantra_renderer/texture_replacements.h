#pragma once
// Loads the enlarged textures of texture_replacement_file.h for the texture
// cache. A thread of its own reads and checks a file, creates the image and
// fills an upload buffer; the render thread keeps drawing the guest's texture
// until that is done and then only records the copy.
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <rex/ui/vulkan/api.h>

namespace rex::ui::vulkan {
class VulkanDevice;
}

namespace mantra {

class TextureReplacements {
 public:
  struct Entry {
    uint32_t width = 0, height = 0;  // guest texels
    uint32_t scale = 0, levels = 0;
    uint64_t file = 0;
    bool ui = false;
    uint32_t first_level = 0;
  };
  // Entries stay fixed until the loader has joined. A cube needs all six.
  using Faces = std::array<const Entry*, 6>;
  // The cache holds a reference through the last GPU copy.
  struct Request {
    enum State : uint32_t { kLoading, kReady, kFailed, kUploadFailed };
    Request(const rex::ui::vulkan::VulkanDevice* device_in) : device(device_in) {}
    Request(const Request&) = delete;
    Request& operator=(const Request&) = delete;
    ~Request();

    const rex::ui::vulkan::VulkanDevice* device;
    // Each request owns its chosen first level, including all six cube faces.
    std::array<Entry, 6> faces = {};
    uint32_t layers = 1;
    bool srgb = false;
    // Set by the loader before kReady.
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint64_t image_bytes = 0;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_memory = VK_NULL_HANDLE;
    std::atomic<uint32_t> state{kLoading};
    // Render thread only. Copy from the smallest level back to level zero.
    uint64_t submission = 0;
    uint32_t bytes = 0, levels_left = 0, rows_done = 0, level_end = 0, layer = 0;
  };

  ~TextureReplacements() { Stop(); }

  // Takes the folder set by mantra_set_texture_replacements; does nothing
  // without one, or when the device can't sample BC7.
  void Start(const rex::ui::vulkan::VulkanDevice* device);
  void Stop();
  bool active() const { return !entries_.empty(); }

  // Whether any replacement is for a texture of this size (hashing the guest
  // data is only worth it then).
  bool HasSize(uint32_t width, uint32_t height) const {
    return sizes_.contains(uint64_t(width) << 32 | height);
  }
  // The replacement of the guest data with this hash; null: there is none.
  const Entry* Find(uint64_t guest_hash) const {
    const auto it = entries_.find(guest_hash);
    return it == entries_.end() || !it->second.width ? nullptr : &it->second;
  }
  // Null if the queue is busy. Try again on the next bind.
  std::shared_ptr<Request> Load(const Faces& faces, uint32_t layers, bool srgb, bool reduce);

 private:
  void Run();
  void ReadFolder(const std::filesystem::path& folder, bool ui);
  bool Read(const Entry& face, uint32_t offset);
  bool Upload(Request& request);

  const rex::ui::vulkan::VulkanDevice* device_ = nullptr;
  std::filesystem::path folder_, ui_folder_;
  std::unordered_map<uint64_t, Entry> entries_;  // fixed after Start
  std::unordered_set<uint64_t> sizes_;
  std::vector<uint8_t> blocks_;                    // the loader's
  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<std::shared_ptr<Request>> queue_;
  bool quit_ = false;
  std::thread thread_;
};

}  // namespace mantra
