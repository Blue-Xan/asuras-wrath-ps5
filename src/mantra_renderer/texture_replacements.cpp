#include "texture_replacements.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include <xxhash.h>

#include <rex/ui/vulkan/device.h>
#include <rex/ui/vulkan/instance.h>
#include <rex/ui/vulkan/util.h>

#if REX_PLATFORM_PS5
#include "../../ps5/common/file_io.h"
#endif

#include "mantra_log.h"
#include "texture_replacement_file.h"
#include "vk_image.h"

namespace mantra {

namespace util = rex::ui::vulkan::util;
namespace fs = std::filesystem;

namespace {

std::mutex g_folder_mutex;
std::string g_folder, g_ui_folder;

#if REX_PLATFORM_PS5
using File = recomp::File;
#else
class File {
 public:
  static File OpenForReading(const fs::path& path) { return File{std::ifstream(path, std::ios::binary)}; }
  bool ReadAt(uint64_t offset, void* data, size_t size) {
    return bool(stream.seekg(offset).read(static_cast<char*>(data), size));
  }
  std::ifstream stream;
};
#endif

bool ReadHeader(File& file, TextureReplacementHeader& header) {
  return file.ReadAt(0, &header, sizeof(header)) &&
         header.magic == TextureReplacementHeader::kMagic &&
         header.version == TextureReplacementHeader::kVersion && header.scale >= 2 &&
         header.scale <= 256 && header.width && header.height &&
         std::max(header.width, header.height) * uint64_t(header.scale) <= 16384 &&
         header.width <= 8192 && header.height <= 8192 &&
         header.levels >= 1 &&
         header.levels <= uint32_t(std::bit_width(std::max(header.width, header.height) *
                                                  header.scale)) &&
         header.size == TextureReplacementSize(header.width, header.height, header.scale,
                                               header.levels);
}

}  // namespace

TextureReplacements::Request::~Request() {
  const auto& dfn = device->functions();
  if (staging) dfn.vkDestroyBuffer(device->device(), staging, nullptr);
  if (staging_memory) dfn.vkFreeMemory(device->device(), staging_memory, nullptr);
  if (image) dfn.vkDestroyImage(device->device(), image, nullptr);
  FreeDeviceMemory(device, memory);
}

void TextureReplacements::Start(const rex::ui::vulkan::VulkanDevice* device) {
  Stop();
  {
    std::lock_guard lock(g_folder_mutex);
    folder_ = fs::path(g_folder);
    ui_folder_ = fs::path(g_ui_folder);
  }
  if (folder_.empty() && ui_folder_.empty()) return;
  VkFormatProperties unorm = {}, srgb = {};
  const auto& ifn = device->vulkan_instance()->functions();
  ifn.vkGetPhysicalDeviceFormatProperties(device->physical_device(), VK_FORMAT_BC7_UNORM_BLOCK,
                                          &unorm);
  ifn.vkGetPhysicalDeviceFormatProperties(device->physical_device(), VK_FORMAT_BC7_SRGB_BLOCK,
                                          &srgb);
  constexpr VkFormatFeatureFlags kNeeded =
      VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
  if ((unorm.optimalTilingFeatures & srgb.optimalTilingFeatures & kNeeded) != kNeeded) {
    MANTRA_INFO("texture replacements: the GPU can't sample BC7; not used");
    return;
  }
  if (!folder_.empty()) ReadFolder(folder_, false);
  if (!ui_folder_.empty()) ReadFolder(ui_folder_, true);
  if (entries_.empty()) return;
  device_ = device;
  quit_ = false;
  thread_ = std::thread([this] { Run(); });
}

void TextureReplacements::Stop() {
  {
    std::lock_guard lock(mutex_);
    quit_ = true;
    queue_.clear();
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
  entries_.clear();
  sizes_.clear();
}

std::shared_ptr<TextureReplacements::Request> TextureReplacements::Load(const Faces& faces,
                                                                       uint32_t layers, bool srgb,
                                                                       bool reduce) {
  auto request = std::make_shared<Request>(device_);
  for (uint32_t i = 0; i < layers; ++i) {
    Entry& entry = request->faces[i];
    entry = *faces[i];
    if (reduce) {
      // Use the file's next level, including for odd scales and streamed aliases.
      entry.width = entry.width * entry.scale / 2;
      entry.height = entry.height * entry.scale / 2;
      entry.scale = 1;
      ++entry.first_level;
      --entry.levels;
    }
  }
  request->layers = layers;
  request->srgb = srgb;
  {
    std::unique_lock lock(mutex_, std::try_to_lock);
    if (!lock) return {};
    queue_.push_back(request);
  }
  wake_.notify_one();
  return request;
}

void TextureReplacements::Run() {
  for (;;) {
    std::shared_ptr<Request> request;
    {
      std::unique_lock lock(mutex_);
      if (queue_.empty()) blocks_ = {};
      wake_.wait(lock, [this] { return quit_ || !queue_.empty(); });
      if (quit_) return;
      request = std::move(queue_.front());
      queue_.pop_front();
    }
    if (request.use_count() == 1) continue;  // the texture is gone
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    blocks_.clear();
    const auto& face = request->faces[0];
    blocks_.reserve(request->layers * TextureReplacementSize(face.width, face.height, face.scale,
                                                             face.levels));
    bool read = true;
    for (uint32_t i = 0; read && i < request->layers; ++i) {
      read = Read(request->faces[i], uint32_t(blocks_.size()));
    }
    const auto uploading = Clock::now();
    const bool loaded = read && Upload(*request);
    const auto ms = [](auto time) {
      return std::chrono::duration_cast<std::chrono::milliseconds>(time).count();
    };
    MANTRA_INFO("texture replacements: {:016x} read in {} ms, uploaded in {} ms", face.file,
                ms(uploading - start), ms(Clock::now() - uploading));
    const auto result = loaded ? Request::kReady : read ? Request::kUploadFailed : Request::kFailed;
    request->state.store(result, std::memory_order_release);
  }
}

void TextureReplacements::ReadFolder(const fs::path& folder, bool ui) {
  // Index aliases can name only real files in this folder.
  std::unordered_map<uint64_t, TextureReplacementHeader> files;
  size_t ambiguous = 0;
  const auto add = [&](uint64_t hash, uint32_t width, uint32_t height,
                       const TextureReplacementHeader& header) {
    if (!width || !height || width > 8192 || height > 8192) return;
    uint32_t w = header.width * header.scale, h = header.height * header.scale;
    uint32_t first = 0;
    while (w > width * kMaxReplacementScale && first + 1 < header.levels) {
      w = std::max(w / 2, 1u);
      h = std::max(h / 2, 1u);
      ++first;
    }
    const uint32_t scale = w / width;
    if (scale < 2 || scale > kMaxReplacementScale || width * scale != w || height * scale != h) {
      return;
    }
    const auto [it, added] = entries_.try_emplace(
        hash, Entry{width, height, scale, header.levels - first, header.guest_hash, ui, first});
    // Different pictures can have the same small mip. Do not guess which
    // larger file it came from, even if a later row repeats the first one.
    Entry& old = it->second;
    if (!added && old.width && (old.file != header.guest_hash || old.width != width ||
                                old.height != height || old.ui != ui)) {
      old = {};
      ++ambiguous;
    }
    sizes_.insert(uint64_t(width) << 32 | height);
  };
  const size_t before = entries_.size();
  std::error_code ec;
  fs::directory_iterator it(folder, ec);
  for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
    const std::string name = it->path().filename().string();
    const uint64_t hash = std::strtoull(name.c_str(), nullptr, 16);
    if (name != TextureReplacementName(hash)) continue;
    auto file = File::OpenForReading(it->path());
    TextureReplacementHeader header;
    if (ReadHeader(file, header) && header.guest_hash == hash) {
      files.emplace(hash, header);
      add(hash, header.width, header.height, header);
    }
  }
#if REX_PLATFORM_PS5
  const auto data = recomp::ReadWholeFile(folder / kTextureReplacementIndex);
  std::istringstream index(std::string(data.begin(), data.end()));
#else
  std::ifstream index(folder / kTextureReplacementIndex);
#endif
  // A truncated row must never take the next row's hash as its file.
  const auto parse = [](const std::string& text, auto& value, int base) {
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value, base);
    return result.ec == std::errc{} && result.ptr == end;
  };
  std::string line, key, w, h, target, extra;
  while (std::getline(index, line)) {
    std::istringstream row(line);
    uint64_t hash, file;
    uint32_t width, height;
    if (!(row >> key >> w >> h >> target) || (row >> extra) ||
        key.size() != 16 || target.size() != 16 ||
        !parse(key, hash, 16) || !parse(target, file, 16) ||
        !parse(w, width, 10) || !parse(h, height, 10)) {
      continue;
    }
    const auto found = files.find(file);
    if (found != files.end()) add(hash, width, height, found->second);
  }
  MANTRA_INFO("texture replacements: {} new keys in {}, {} ambiguous keys disabled",
              entries_.size() - before, folder.string(), ambiguous);
}

bool TextureReplacements::Read(const Entry& request, uint32_t start) {
  const fs::path path = (request.ui ? ui_folder_ : folder_) / TextureReplacementName(request.file);
  auto file = File::OpenForReading(path);
  TextureReplacementHeader header;
  if (!ReadHeader(file, header) || header.guest_hash != request.file ||
      (header.width * header.scale >> request.first_level) != request.width * request.scale ||
      (header.height * header.scale >> request.first_level) != request.height * request.scale ||
      header.levels != request.levels + request.first_level) {
    return false;
  }
  // Version 2 has one hash for the whole chain. Check skipped levels a piece
  // at a time, keeping only the requested tail for staging and the GPU image.
  const uint32_t bytes = TextureReplacementSize(request.width, request.height, request.scale,
                                                 request.levels);
  const uint32_t skip = header.size - bytes;
  blocks_.resize(start + std::max(bytes, std::min(skip, 4u << 20)));
  uint8_t* data = blocks_.data() + start;
  std::unique_ptr<XXH3_state_t, decltype(&XXH3_freeState)> state(XXH3_createState(), XXH3_freeState);
  if (!state || XXH3_64bits_reset(state.get()) != XXH_OK) return false;
  for (uint32_t offset = 0; offset < skip;) {
    const uint32_t size = std::min(skip - offset, 4u << 20);
    if (!file.ReadAt(sizeof(header) + offset, data, size)) return false;
    XXH3_64bits_update(state.get(), data, size);
    offset += size;
  }
  blocks_.resize(start + bytes);
  if (!file.ReadAt(sizeof(header) + skip, data, bytes)) return false;
  XXH3_64bits_update(state.get(), data, bytes);
  if (XXH3_64bits_digest(state.get()) != header.data_hash) {
    MANTRA_WARN("texture replacements: {} is damaged", path.filename().string());
    return false;
  }
  return true;
}

bool TextureReplacements::Upload(Request& request) {
  const Entry& face = request.faces[0];
  VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  if (request.layers == 6) info.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = request.srgb ? VK_FORMAT_BC7_SRGB_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK;
  info.extent = {face.width * face.scale, face.height * face.scale, 1};
  info.mipLevels = face.levels;
  info.arrayLayers = request.layers;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (!util::CreateDedicatedAllocationImage(device_, info, util::MemoryPurpose::kDeviceLocal,
                                            request.image, request.memory)) {
    MANTRA_WARN("texture replacements: no image");
    return false;
  }
  const auto& dfn = device_->functions();
  const VkDevice device = device_->device();
  VkMemoryRequirements requirements = {};
  dfn.vkGetImageMemoryRequirements(device, request.image, &requirements);
  request.image_bytes = requirements.size;
  NoteDeviceMemory(request.memory, requirements.size);

  uint32_t memory_type = 0;
  VkDeviceSize memory_size = 0;
  void* mapping = nullptr;
  if (!util::CreateDedicatedAllocationBuffer(
          device_, blocks_.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, util::MemoryPurpose::kUpload,
          request.staging, request.staging_memory, &memory_type, &memory_size) ||
      dfn.vkMapMemory(device, request.staging_memory, 0, VK_WHOLE_SIZE, 0, &mapping) !=
          VK_SUCCESS) {
    MANTRA_WARN("texture replacements: no upload buffer");
    return false;
  }
  std::memcpy(mapping, blocks_.data(), blocks_.size());
  util::FlushMappedMemoryRange(device_, request.staging_memory, memory_type, 0, memory_size,
                               blocks_.size());
  dfn.vkUnmapMemory(device, request.staging_memory);
  return true;
}

}  // namespace mantra

void mantra_set_texture_replacements(const char* folder) {
  std::lock_guard lock(mantra::g_folder_mutex);
  mantra::g_folder = folder ? folder : "";
}

void mantra_set_interface_replacements(const char* folder) {
  std::lock_guard lock(mantra::g_folder_mutex);
  mantra::g_ui_folder = folder ? folder : "";
}
