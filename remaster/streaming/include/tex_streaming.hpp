#ifndef GTA_RH_TEX_STREAMING_HPP
#define GTA_RH_TEX_STREAMING_HPP

#if defined(min)
#pragma push_macro("min")
#undef min
#define GTA_RH_RESTORE_MIN
#endif
#if defined(max)
#pragma push_macro("max")
#undef max
#define GTA_RH_RESTORE_MAX
#endif

#include <algorithm>
#include <cassert>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gta_rh::streaming
{
using TextureId = std::uint32_t;
using FrameId = std::uint64_t;

constexpr std::size_t mib(std::size_t value) { return value * 1024U * 1024U; }
constexpr std::size_t gib(std::size_t value) { return mib(value) * 1024U; }

struct DdsLayout
{
    enum class Format { bc1, bc5, bc7, rgba8 };

    static bool TryLevelBytes(std::uint32_t width, std::uint32_t height,
                              Format format, std::size_t &result)
    {
        if (width == 0U || height == 0U)
        {
            result = 0U;
            return true;
        }
        const std::size_t block_bytes = format == Format::rgba8 ? 4U
            : (format == Format::bc1 ? 8U : 16U);
        const std::size_t block_width = format == Format::rgba8 ? width
            : (static_cast<std::size_t>(width) + 3U) / 4U;
        const std::size_t block_height = format == Format::rgba8 ? height
            : (static_cast<std::size_t>(height) + 3U) / 4U;
        if (block_width != 0U && block_height >
            (std::numeric_limits<std::size_t>::max() / block_width))
            return false;
        const std::size_t elements = block_width * block_height;
        if (block_bytes != 0U && elements >
            (std::numeric_limits<std::size_t>::max() / block_bytes))
            return false;
        result = elements * block_bytes;
        return true;
    }

    static std::size_t LevelBytes(std::uint32_t width, std::uint32_t height,
                                  Format format)
    {
        std::size_t result = 0U;
        return TryLevelBytes(width, height, format, result)
            ? result : std::numeric_limits<std::size_t>::max();
    }

    static void MipDimensions(std::uint32_t width, std::uint32_t height,
                              std::uint32_t mip, std::uint32_t &mip_width,
                              std::uint32_t &mip_height)
    {
        // A 32-bit dimension reaches one after at most 32 shifts. Avoid a
        // loop controlled by untrusted mip counts.
        const std::uint32_t shift = (std::min)(mip, 31U);
        mip_width = (std::max)(1U, width >> shift);
        mip_height = (std::max)(1U, height >> shift);
    }

    static bool TryMipOffset(std::uint32_t width, std::uint32_t height,
                             std::uint32_t mip, Format format,
                             std::size_t payload_offset, std::size_t &result)
    {
        result = payload_offset;
        const std::uint32_t prefix_count = (std::min)(mip, 32U);
        for (std::uint32_t index = 0U; index < prefix_count; ++index)
        {
            std::uint32_t mip_width = 0U;
            std::uint32_t mip_height = 0U;
            MipDimensions(width, height, index, mip_width, mip_height);
            std::size_t level_bytes = 0U;
            if (!TryLevelBytes(mip_width, mip_height, format, level_bytes) ||
                result > std::numeric_limits<std::size_t>::max() - level_bytes)
                return false;
            result += level_bytes;
        }
        if (mip > prefix_count)
        {
            std::size_t tail_bytes = 0U;
            if (!TryLevelBytes(1U, 1U, format, tail_bytes) ||
                (tail_bytes != 0U &&
                 static_cast<std::size_t>(mip - prefix_count) >
                     std::numeric_limits<std::size_t>::max() / tail_bytes))
                return false;
            const std::size_t tail_count = static_cast<std::size_t>(mip - prefix_count);
            const std::size_t tail_total = tail_count * tail_bytes;
            if (result > std::numeric_limits<std::size_t>::max() - tail_total)
                return false;
            result += tail_total;
        }
        return true;
    }

    static std::size_t MipOffset(std::uint32_t width, std::uint32_t height,
                                 std::uint32_t mip, Format format,
                                 std::size_t payload_offset = 148U)
    {
        std::size_t result = 0U;
        return TryMipOffset(width, height, mip, format, payload_offset, result)
            ? result : std::numeric_limits<std::size_t>::max();
    }
};

struct TextureInfo
{
    TextureId id = 0U;
    std::string name;
    std::uint32_t width = 1U;
    std::uint32_t height = 1U;
    std::vector<std::size_t> mip_bytes;
    TextureId legacy_texture = 0U;
    bool has_override = true;
};

struct CpuFeedback
{
    TextureId texture = 0U;
    float distance = 1.0F;
    float projected_width = 1.0F;
    float projected_height = 1.0F;
    float coverage = 0.0F;
};

struct GpuFeedback
{
    TextureId texture = 0U;
    std::uint32_t min_mip = 0U;
    FrameId frame = 0U;
};

struct UploadRequest
{
    TextureId texture = 0U;
    std::uint32_t mip = 0U;
    std::size_t bytes = 0U;
    float priority = 0.0F;
};

struct MipPayload
{
    std::uint32_t mip = 0U;
    std::vector<std::uint8_t> bytes;
};

class ITextureSource
{
  public:
    virtual ~ITextureSource() = default;
    virtual std::vector<MipPayload> ReadMipRange(TextureId texture,
                                                  std::uint32_t first_mip,
                                                  std::uint32_t mip_count) = 0;
};

// File-backed DDS reader. Metadata is read from the file, not trusted from a
// manifest: only supported 2D, single-layer, non-cubemap DDS files are accepted.
class DdsFileSource final : public ITextureSource
{
  public:
    struct FileInfo
    {
        std::string path;
        // Kept for source compatibility with the old manifest API. The DDS
        // header is authoritative when a file is read.
        std::uint32_t width = 1U;
        std::uint32_t height = 1U;
        DdsLayout::Format format = DdsLayout::Format::rgba8;
        std::size_t payload_offset = 148U;
    };

    void SetFile(TextureId texture, FileInfo info)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_files[texture] = std::move(info);
    }

    std::vector<MipPayload> ReadMipRange(TextureId texture,
                                          std::uint32_t first_mip,
                                          std::uint32_t mip_count) override
    {
        FileInfo info;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            const auto found = m_files.find(texture);
            if (found == m_files.end())
                return {};
            info = found->second;
        }
        std::ifstream file(info.path, std::ios::binary);
        if (!file)
            return {};
        std::uint64_t file_size = 0U;
        file.seekg(0, std::ios::end);
        const std::streampos end = file.tellg();
        if (end < std::streampos(0))
            return {};
        file_size = static_cast<std::uint64_t>(end);
        file.seekg(0, std::ios::beg);

        ParsedDds parsed{};
        if (!ParseHeader(file, file_size, parsed) || mip_count == 0U ||
            first_mip >= parsed.mip_count ||
            mip_count > parsed.mip_count - first_mip)
            return {};

        std::vector<MipPayload> result;
        result.reserve(mip_count);
        for (std::uint32_t index = 0U; index < mip_count; ++index)
        {
            const std::uint32_t mip = first_mip + index;
            std::uint32_t mip_width = 0U;
            std::uint32_t mip_height = 0U;
            DdsLayout::MipDimensions(parsed.width, parsed.height, mip,
                                     mip_width, mip_height);
            const std::size_t size = DdsLayout::LevelBytes(
                mip_width, mip_height, parsed.format);
            std::size_t offset = 0U;
            if (size == std::numeric_limits<std::size_t>::max() ||
                !DdsLayout::TryMipOffset(parsed.width, parsed.height, mip,
                                         parsed.format, parsed.payload_offset,
                                         offset) ||
                offset > file_size || size > file_size - offset ||
                offset > static_cast<std::uint64_t>(
                    (std::numeric_limits<std::streamoff>::max)()) ||
                size > static_cast<std::size_t>(
                    (std::numeric_limits<std::streamsize>::max)()))
                return {};
            std::vector<std::uint8_t> bytes(size);
            file.clear();
            file.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
            if (!file || (size != 0U && !file.read(
                reinterpret_cast<char *>(bytes.data()),
                static_cast<std::streamsize>(size))))
                return {};
            result.push_back({mip, std::move(bytes)});
        }
        return result;
    }

  private:
    struct ParsedDds
    {
        std::uint32_t width = 0U;
        std::uint32_t height = 0U;
        std::uint32_t mip_count = 0U;
        DdsLayout::Format format = DdsLayout::Format::rgba8;
        std::size_t payload_offset = 0U;
    };

    static std::uint32_t U32(const std::uint8_t *bytes)
    {
        return static_cast<std::uint32_t>(bytes[0]) |
            (static_cast<std::uint32_t>(bytes[1]) << 8U) |
            (static_cast<std::uint32_t>(bytes[2]) << 16U) |
            (static_cast<std::uint32_t>(bytes[3]) << 24U);
    }

    static bool ParseHeader(std::ifstream &file, std::uint64_t file_size,
                            ParsedDds &parsed)
    {
        std::uint8_t header[128] = {};
        if (file_size < sizeof(header) ||
            !file.read(reinterpret_cast<char *>(header), sizeof(header)) ||
            U32(header) != 0x20534444U || U32(header + 4U) != 124U ||
            U32(header + 76U) != 32U)
            return false;
        parsed.height = U32(header + 12U);
        parsed.width = U32(header + 16U);
        parsed.mip_count = (std::max)(1U, U32(header + 28U));
        if (parsed.width == 0U || parsed.height == 0U || parsed.mip_count > 32U)
            return false;
        const std::uint32_t pf_flags = U32(header + 80U);
        const std::uint32_t fourcc = U32(header + 84U);
        if ((pf_flags & 0x4U) != 0U)
        {
            if (fourcc == 0x31545844U) // DXT1
                parsed.format = DdsLayout::Format::bc1;
            else if (fourcc == 0x32495441U || fourcc == 0x53354342U) // ATI2/BC5S
                parsed.format = DdsLayout::Format::bc5;
            else if (fourcc != 0x30315844U) // DX10
                return false;
            else
            {
                std::uint8_t dx10[20] = {};
                if (file_size < 148U ||
                    !file.read(reinterpret_cast<char *>(dx10), sizeof(dx10)))
                    return false;
                const std::uint32_t dxgi = U32(dx10);
                const std::uint32_t resource_dimension = U32(dx10 + 4U);
                const std::uint32_t misc_flag = U32(dx10 + 8U);
                const std::uint32_t array_size = U32(dx10 + 12U);
                if (resource_dimension != 3U || array_size != 1U ||
                    (misc_flag & 0x4U) != 0U)
                    return false;
                if (dxgi == 71U || dxgi == 72U)
                    parsed.format = DdsLayout::Format::bc1;
                else if (dxgi == 83U || dxgi == 84U)
                    parsed.format = DdsLayout::Format::bc5;
                else if (dxgi == 98U || dxgi == 99U)
                    parsed.format = DdsLayout::Format::bc7;
                else if (dxgi == 28U || dxgi == 29U)
                    parsed.format = DdsLayout::Format::rgba8;
                else
                    return false;
                parsed.payload_offset = 148U;
            }
        }
        else
        {
            // The only accepted legacy uncompressed layout is tightly packed RGBA8.
            if (U32(header + 88U) != 32U || U32(header + 92U) != 0x000000ffU ||
                U32(header + 96U) != 0x0000ff00U ||
                U32(header + 100U) != 0x00ff0000U ||
                U32(header + 104U) != 0xff000000U)
                return false;
            parsed.format = DdsLayout::Format::rgba8;
        }
        if ((U32(header + 112U) & 0x00000200U) != 0U) // DDSCAPS2_CUBEMAP
            return false;
        parsed.payload_offset = parsed.payload_offset == 0U ? 128U : parsed.payload_offset;
        std::size_t total = parsed.payload_offset;
        for (std::uint32_t mip = 0U; mip < parsed.mip_count; ++mip)
        {
            std::uint32_t mip_width = 0U;
            std::uint32_t mip_height = 0U;
            DdsLayout::MipDimensions(parsed.width, parsed.height, mip,
                                     mip_width, mip_height);
            std::size_t level = 0U;
            if (!DdsLayout::TryLevelBytes(mip_width, mip_height, parsed.format, level) ||
                total > std::numeric_limits<std::size_t>::max() - level)
                return false;
            total += level;
        }
        return total <= file_size;
    }

    std::mutex m_mutex;
    std::unordered_map<TextureId, FileInfo> m_files;
};

struct Config
{
    std::size_t device_local_heap_bytes = 0U;
    std::size_t reserve_bytes = mib(256U);
    std::size_t budget_bytes = 0U;
    std::size_t upload_budget_bytes = mib(32U);
    std::uint32_t resident_floor_mips = 3U;
    std::uint32_t feedback_latency_frames = 2U;
    std::uint32_t upgrade_confirm_frames = 2U;
    std::uint32_t downgrade_delay_frames = 8U;

    std::size_t Budget() const
    {
        if (budget_bytes != 0U)
            return budget_bytes;
        const std::size_t seventy_percent = device_local_heap_bytes >
            std::numeric_limits<std::size_t>::max() / 70U
            ? (device_local_heap_bytes / 100U) * 70U
            : device_local_heap_bytes * 70U / 100U;
        return seventy_percent > reserve_bytes ? seventy_percent - reserve_bytes : 0U;
    }
};

struct Stats
{
    std::size_t resident_bytes = 0U;
    std::size_t reserved_bytes = 0U;
    std::size_t peak_bytes = 0U;
    std::size_t upload_bytes = 0U;
    std::size_t upload_count = 0U;
    std::size_t requested_count = 0U;
    std::size_t fallback_count = 0U;
};

class ResidencyManager
{
  public:
    explicit ResidencyManager(Config config = {}, ITextureSource *source = nullptr)
        : m_config(std::move(config)), m_source(source)
    {
        m_worker = std::thread([this] { IoLoop(); });
    }

    ~ResidencyManager()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stopping = true;
        }
        m_work_available.notify_all();
        if (m_worker.joinable())
            m_worker.join();
    }

    ResidencyManager(const ResidencyManager &) = delete;
    ResidencyManager &operator=(const ResidencyManager &) = delete;

    static std::size_t DefaultBudget(std::size_t heap_bytes,
                                     std::size_t reserve_bytes = mib(256U))
    {
        Config config;
        config.device_local_heap_bytes = heap_bytes;
        config.reserve_bytes = reserve_bytes;
        return config.Budget();
    }

    void RegisterTexture(TextureInfo info)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_entries.find(info.id) != m_entries.end())
            return; // Do not invalidate an IO generation in flight.
        if (info.mip_bytes.empty())
            info.mip_bytes.push_back(0U);
        const std::uint32_t floor = FloorFor(info);
        std::size_t floor_bytes = 0U;
        if (!SumFrom(info.mip_bytes, floor, floor_bytes) ||
            floor_bytes > m_config.Budget() ||
            m_resident_bytes > m_config.Budget() - floor_bytes ||
            m_reserved_bytes > m_config.Budget() - floor_bytes - m_resident_bytes)
        {
            ++m_stats_fallback;
            return;
        }
        Entry entry;
        entry.info = std::move(info);
        entry.resident_min_mip = floor;
        entry.stable_mip = floor;
        entry.raw_mip = floor;
        entry.floor = floor;
        entry.mip_resident.assign(entry.info.mip_bytes.size(), false);
        entry.mip_requested.assign(entry.info.mip_bytes.size(), false);
        entry.in_use_until.assign(entry.info.mip_bytes.size(), 0U);
        for (std::size_t mip = floor; mip < entry.mip_resident.size(); ++mip)
        {
            entry.mip_resident[mip] = true;
            m_resident_bytes += entry.info.mip_bytes[mip];
        }
        m_peak_bytes = (std::max)(m_peak_bytes, m_resident_bytes);
        m_entries.emplace(entry.info.id, std::move(entry));
    }

    void SubmitCpuFeedback(const CpuFeedback &feedback, FrameId frame)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = m_entries.find(feedback.texture);
        if (found == m_entries.end())
            return;
        Entry &entry = found->second;
        const std::uint32_t candidate = DesiredMip(entry.info, feedback);
        entry.coverage = std::isfinite(feedback.coverage)
            ? (std::max)(0.0F, feedback.coverage) : 0.0F;
        entry.last_used = frame;
        Observe(entry, candidate);
    }

    void SubmitGpuFeedback(const GpuFeedback &feedback)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto position = m_gpu_feedback.end();
        while (position != m_gpu_feedback.begin())
        {
            auto previous = position;
            --previous;
            if (previous->frame <= feedback.frame)
                break;
            position = previous;
        }
        m_gpu_feedback.insert(position, feedback);
    }

    void BeginFrame(FrameId frame)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_frame = frame;
        m_frame_upload_bytes = 0U;
        for (auto sample = m_gpu_feedback.begin(); sample != m_gpu_feedback.end();)
        {
            const bool due = sample->frame <= frame &&
                frame - sample->frame >= m_config.feedback_latency_frames;
            if (!due)
            {
                ++sample;
                continue;
            }
            const GpuFeedback current = *sample;
            sample = m_gpu_feedback.erase(sample);
            const auto found = m_entries.find(current.texture);
            if (found != m_entries.end())
            {
                Entry &entry = found->second;
                entry.coverage = (std::max)(entry.coverage, 0.001F);
                entry.last_used = frame;
                Observe(entry, (std::min)(current.min_mip,
                    static_cast<std::uint32_t>(entry.info.mip_bytes.size() - 1U)));
            }
        }
        ScheduleLoads();
    }

    std::vector<UploadRequest> PendingUploads() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<UploadRequest> result;
        result.reserve(m_pending.size());
        for (const Pending &pending : m_pending)
            result.push_back({pending.texture, pending.mip, pending.bytes, pending.priority});
        return result;
    }

    bool CommitUpload(TextureId texture, std::uint32_t mip, std::size_t bytes)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (bytes > m_config.upload_budget_bytes ||
            m_frame_upload_bytes > m_config.upload_budget_bytes - bytes)
            return false;
        const auto found = m_entries.find(texture);
        if (found == m_entries.end() || mip >= found->second.mip_resident.size() ||
            found->second.mip_resident[mip] || bytes != found->second.info.mip_bytes[mip])
            return false;
        Pending *pending = nullptr;
        for (auto item = m_pending.begin(); item != m_pending.end(); ++item)
        {
            if (item->texture == texture && item->mip == mip)
            {
                pending = &*item;
                break;
            }
        }
        bool inflight = false;
        for (const Pending &item : m_inflight_requests)
            inflight = inflight || (item.texture == texture && item.mip == mip);
        if (inflight)
            return false;
        if (pending != nullptr)
        {
            const Pending retry = *pending;
            ReleaseReservation(retry.bytes);
            found->second.mip_requested[mip] = false;
            m_pending.erase(std::find_if(m_pending.begin(), m_pending.end(),
                [texture, mip](const Pending &item) {
                    return item.texture == texture && item.mip == mip;
                }));
            if (!EnsureRoom(bytes))
            {
                m_pending.push_front(retry);
                m_reserved_bytes += retry.bytes;
                found->second.mip_requested[mip] = true;
                return false;
            }
        }
        else if (!EnsureRoom(bytes))
            return false;
        return CommitUploadUnlocked(texture, mip, bytes);
    }

    void WaitForIo()
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_io_finished.wait(lock, [this] {
            return m_pending.empty() && m_io_inflight == 0U;
        });
    }

    std::size_t ConsumeUploads(FrameId frame)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_frame = frame;
        m_frame_upload_bytes = 0U;
        std::size_t committed = 0U;
        while (!m_completed.empty())
        {
            Completed &item = m_completed.front();
            if (item.bytes.size() > m_config.upload_budget_bytes)
            {
                ReleaseCompletedReservation(item);
                m_completed.pop_front();
                continue;
            }
            if (m_frame_upload_bytes > m_config.upload_budget_bytes - item.bytes.size())
                break;
            // This completed item already owns a reservation. Release that
            // reservation while checking room for the actual resident bytes.
            const std::size_t item_bytes = item.bytes.size();
            ReleaseReservation(item_bytes);
            if (!EnsureRoom(item_bytes))
            {
                m_reserved_bytes += item_bytes;
                break;
            }
            const TextureId texture = item.texture;
            const std::uint32_t mip = item.mip;
            const std::size_t bytes = item.bytes.size();
            const auto found = m_entries.find(texture);
            if (found == m_entries.end() || mip >= found->second.mip_resident.size() ||
                found->second.mip_resident[mip] || bytes != found->second.info.mip_bytes[mip])
            {
                const auto stale = m_entries.find(texture);
                if (stale != m_entries.end() && mip < stale->second.mip_requested.size())
                    stale->second.mip_requested[mip] = false;
                m_completed.pop_front();
                continue;
            }
            m_completed.pop_front();
            if (CommitUploadUnlocked(texture, mip, bytes))
                committed += bytes;
        }
        return committed;
    }

    enum class Binding { Legacy, Override };
    Binding Resolve(TextureId texture) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = m_entries.find(texture);
        if (found == m_entries.end() || !found->second.info.has_override)
            return Binding::Legacy;
        return found->second.resident_min_mip <= found->second.stable_mip
            ? Binding::Override : Binding::Legacy;
    }

    std::uint32_t ResidentMinMip(TextureId texture) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = m_entries.find(texture);
        return found == m_entries.end() ? std::numeric_limits<std::uint32_t>::max()
                                         : found->second.resident_min_mip;
    }

    // Mark a mip as referenced by submitted GPU work. It cannot be evicted
    // until NotifyFrameComplete reaches this frame.
    void MarkMipInUse(TextureId texture, std::uint32_t mip, FrameId frame)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = m_entries.find(texture);
        if (found != m_entries.end() && mip < found->second.in_use_until.size())
            found->second.in_use_until[mip] = (std::max)(found->second.in_use_until[mip], frame);
    }

    void NotifyFrameComplete(FrameId frame)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_completed_frame = (std::max)(m_completed_frame, frame);
    }

    Stats GetStats() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return {m_resident_bytes, m_reserved_bytes, m_peak_bytes,
                m_stats_upload_bytes, m_stats_upload_count, m_stats_requested,
                m_stats_fallback};
    }

    std::size_t BudgetBytes() const { return m_config.Budget(); }
    std::size_t FloorBytes(TextureId texture) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = m_entries.find(texture);
        return found == m_entries.end() ? 0U : found->second.FloorBytes();
    }

  private:
    struct Entry
    {
        TextureInfo info;
        std::vector<bool> mip_resident;
        std::vector<bool> mip_requested;
        std::vector<FrameId> in_use_until;
        std::uint32_t floor = 0U;
        std::uint32_t resident_min_mip = 0U;
        std::uint32_t stable_mip = 0U;
        std::uint32_t raw_mip = 0U;
        std::uint32_t better_count = 0U;
        std::uint32_t worse_count = 0U;
        float coverage = 0.0F;
        FrameId last_used = 0U;

        std::size_t FloorBytes() const
        {
            std::size_t result = 0U;
            return SumFrom(info.mip_bytes, floor, result) ? result
                : std::numeric_limits<std::size_t>::max();
        }
    };
    struct Pending
    {
        TextureId texture = 0U;
        std::uint32_t mip = 0U;
        std::size_t bytes = 0U;
        float priority = 0.0F;
    };
    struct Completed
    {
        TextureId texture = 0U;
        std::uint32_t mip = 0U;
        std::vector<std::uint8_t> bytes;
    };

    Config m_config;
    ITextureSource *m_source = nullptr;
    mutable std::mutex m_mutex;
    std::condition_variable m_work_available;
    std::unordered_map<TextureId, Entry> m_entries;
    std::deque<GpuFeedback> m_gpu_feedback;
    std::deque<Pending> m_pending;
    std::deque<Pending> m_inflight_requests;
    std::deque<Completed> m_completed;
    std::thread m_worker;
    bool m_stopping = false;
    FrameId m_frame = 0U;
    FrameId m_completed_frame = 0U;
    std::size_t m_resident_bytes = 0U;
    std::size_t m_reserved_bytes = 0U;
    std::size_t m_peak_bytes = 0U;
    std::size_t m_frame_upload_bytes = 0U;
    std::size_t m_stats_upload_bytes = 0U;
    std::size_t m_stats_upload_count = 0U;
    std::size_t m_stats_requested = 0U;
    std::size_t m_stats_fallback = 0U;
    std::size_t m_io_inflight = 0U;
    std::condition_variable m_io_finished;

    static bool SumFrom(const std::vector<std::size_t> &values, std::uint32_t first,
                        std::size_t &result)
    {
        result = 0U;
        if (first > values.size())
            return false;
        for (std::size_t index = first; index < values.size(); ++index)
        {
            if (result > std::numeric_limits<std::size_t>::max() - values[index])
                return false;
            result += values[index];
        }
        return true;
    }

    std::uint32_t FloorFor(const TextureInfo &info) const
    {
        const std::size_t count = info.mip_bytes.size();
        const std::size_t requested = m_config.resident_floor_mips;
        return static_cast<std::uint32_t>(count > requested ? count - requested : 0U);
    }

    static std::uint32_t DesiredMip(const TextureInfo &info, const CpuFeedback &feedback)
    {
        const float projected_width = std::isfinite(feedback.projected_width)
            ? (std::max)(feedback.projected_width, 0.0F) : 0.0F;
        const float projected_height = std::isfinite(feedback.projected_height)
            ? (std::max)(feedback.projected_height, 0.0F) : 0.0F;
        const float projected = (std::max)(projected_width, projected_height);
        const float distance = std::isfinite(feedback.distance)
            ? (std::max)(feedback.distance, 1.0F) : 1.0F;
        const float distance_scale = std::sqrt(distance);
        const float effective_projected = projected > 0.0F
            ? projected / distance_scale : 1.0F;
        const float dimension = static_cast<float>((std::max)(info.width, info.height));
        const float texel_density = (std::max)(dimension / effective_projected, 1.0F);
        const float mip_value = std::floor(std::log2(texel_density));
        const float max_mip = static_cast<float>(info.mip_bytes.size() - 1U);
        const float safe_value = std::isfinite(mip_value)
            ? (std::min)(max_mip, (std::max)(0.0F, mip_value)) : 0.0F;
        const std::uint32_t mip = static_cast<std::uint32_t>(safe_value);
        return (std::min)(mip, static_cast<std::uint32_t>(info.mip_bytes.size() - 1U));
    }

    void Observe(Entry &entry, std::uint32_t candidate)
    {
        entry.raw_mip = candidate;
        if (candidate < entry.stable_mip)
        {
            entry.worse_count = 0U;
            if (entry.better_count != (std::numeric_limits<std::uint32_t>::max)())
                ++entry.better_count;
            if (m_config.upgrade_confirm_frames == 0U ||
                entry.better_count >= m_config.upgrade_confirm_frames)
            {
                entry.stable_mip = candidate;
                entry.better_count = 0U;
            }
        }
        else if (candidate > entry.stable_mip)
        {
            entry.better_count = 0U;
            if (entry.worse_count != (std::numeric_limits<std::uint32_t>::max)())
                ++entry.worse_count;
            if (m_config.downgrade_delay_frames == 0U ||
                entry.worse_count >= m_config.downgrade_delay_frames)
            {
                entry.stable_mip = candidate;
                entry.worse_count = 0U;
            }
        }
        else
        {
            entry.better_count = 0U;
            entry.worse_count = 0U;
        }
    }

    float Priority(const Entry &entry) const
    {
        const FrameId age = m_frame >= entry.last_used ? m_frame - entry.last_used : 0U;
        const float recency = 1.0F / (1.0F + static_cast<float>(age));
        return entry.coverage * recency;
    }

    bool EnsureRoom(std::size_t incoming)
    {
        if (incoming > m_config.Budget())
            return false;
        if (m_resident_bytes <= m_config.Budget() - incoming &&
            m_reserved_bytes <= m_config.Budget() - incoming - m_resident_bytes)
            return true;
        TrimToBudget(incoming);
        return m_resident_bytes <= m_config.Budget() - incoming &&
            m_reserved_bytes <= m_config.Budget() - incoming - m_resident_bytes;
    }

    void ScheduleLoads()
    {
        std::vector<Pending> candidates;
        for (auto &pair : m_entries)
        {
            Entry &entry = pair.second;
            const float priority = Priority(entry);
            for (std::uint32_t mip = entry.resident_min_mip; mip > entry.stable_mip; --mip)
            {
                const std::uint32_t upload_mip = mip - 1U;
                bool queued = false;
                for (const Pending &item : m_pending)
                    queued = queued || (item.texture == pair.first && item.mip == upload_mip);
                for (const Completed &item : m_completed)
                    queued = queued || (item.texture == pair.first && item.mip == upload_mip);
                if (!entry.mip_resident[upload_mip] && !entry.mip_requested[upload_mip] && !queued)
                    candidates.push_back({pair.first, upload_mip,
                                          entry.info.mip_bytes[upload_mip], priority});
            }
        }
        std::sort(candidates.begin(), candidates.end(), [](const Pending &left, const Pending &right) {
            if (left.priority != right.priority)
                return left.priority > right.priority;
            if (left.texture != right.texture)
                return left.texture < right.texture;
            return left.mip < right.mip;
        });
        for (const Pending &candidate : candidates)
        {
            // A request is an atomic upload; an individual mip larger than
            // the per-frame cap would otherwise remain at the queue front forever.
            if (candidate.bytes > m_config.upload_budget_bytes)
                continue;
            if (!EnsureRoom(candidate.bytes))
                continue;
            m_pending.push_back(candidate);
            m_entries.find(candidate.texture)->second.mip_requested[candidate.mip] = true;
            m_reserved_bytes += candidate.bytes;
            ++m_stats_requested;
        }
        if (!candidates.empty())
            m_work_available.notify_one();
    }

    void TrimToBudget(std::size_t incoming = 0U)
    {
        while (m_resident_bytes > m_config.Budget() ||
               incoming > m_config.Budget() -
                   (m_resident_bytes <= m_config.Budget() ? m_resident_bytes : m_config.Budget()) ||
               (m_resident_bytes <= m_config.Budget() &&
                m_reserved_bytes > m_config.Budget() - m_resident_bytes -
                    (incoming <= m_config.Budget() - m_resident_bytes ? incoming : 0U)))
        {
            Entry *victim = nullptr;
            std::uint32_t victim_mip = 0U;
            float victim_priority = std::numeric_limits<float>::max();
            TextureId victim_id = 0U;
            for (auto &pair : m_entries)
            {
                Entry &entry = pair.second;
                if (entry.resident_min_mip <= entry.floor)
                    continue;
                const std::uint32_t mip = entry.resident_min_mip;
                if (entry.in_use_until[mip] > m_completed_frame)
                    continue;
                const float priority = Priority(entry);
                if (victim == nullptr || priority < victim_priority ||
                    (priority == victim_priority && pair.first < victim_id))
                {
                    victim = &entry;
                    victim_mip = mip;
                    victim_priority = priority;
                    victim_id = pair.first;
                }
            }
            if (victim == nullptr)
                break;
            victim->mip_resident[victim_mip] = false;
            m_resident_bytes -= victim->info.mip_bytes[victim_mip];
            ++victim->resident_min_mip;
        }
    }

    bool CommitUploadUnlocked(TextureId texture, std::uint32_t mip, std::size_t bytes)
    {
        const auto found = m_entries.find(texture);
        if (found == m_entries.end())
            return false;
        Entry &entry = found->second;
        if (mip >= entry.mip_resident.size() || entry.mip_resident[mip] ||
            bytes != entry.info.mip_bytes[mip])
            return false;
        entry.mip_resident[mip] = true;
        entry.mip_requested[mip] = false;
        entry.resident_min_mip = (std::min)(entry.resident_min_mip, mip);
        m_resident_bytes += bytes;
        m_frame_upload_bytes += bytes;
        m_stats_upload_bytes += bytes;
        ++m_stats_upload_count;
        m_peak_bytes = (std::max)(m_peak_bytes, m_resident_bytes);
        return true;
    }

    void ReleaseReservation(std::size_t bytes)
    {
        assert(m_reserved_bytes >= bytes);
        m_reserved_bytes = m_reserved_bytes >= bytes ? m_reserved_bytes - bytes : 0U;
    }

    void ReleaseCompletedReservation(const Completed &item)
    {
        ReleaseReservation(item.bytes.size());
        const auto found = m_entries.find(item.texture);
        if (found != m_entries.end() && item.mip < found->second.mip_requested.size())
            found->second.mip_requested[item.mip] = false;
    }

    void IoLoop()
    {
        for (;;)
        {
            Pending request;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_work_available.wait(lock, [this] { return m_stopping || !m_pending.empty(); });
                if (m_stopping && m_pending.empty())
                    return;
                request = m_pending.front();
                m_pending.pop_front();
                m_inflight_requests.push_back(request);
                ++m_io_inflight;
            }
            std::vector<MipPayload> payloads;
            if (m_source != nullptr)
            {
                try
                {
                    payloads = m_source->ReadMipRange(request.texture, request.mip, 1U);
                }
                catch (...)
                {
                    payloads.clear();
                }
            }
            std::lock_guard<std::mutex> lock(m_mutex);
            const auto inflight = std::find_if(m_inflight_requests.begin(),
                m_inflight_requests.end(), [request](const Pending &item) {
                    return item.texture == request.texture && item.mip == request.mip;
                });
            if (inflight != m_inflight_requests.end())
                m_inflight_requests.erase(inflight);
            bool delivered = false;
            const auto found = m_entries.find(request.texture);
            if (found != m_entries.end())
            {
                for (MipPayload &payload : payloads)
                {
                    if (payload.mip == request.mip && payload.bytes.size() == request.bytes)
                    {
                        m_completed.push_back({request.texture, payload.mip,
                                               std::move(payload.bytes)});
                        delivered = true;
                        break;
                    }
                }
                if (!delivered && request.mip < found->second.mip_requested.size())
                    found->second.mip_requested[request.mip] = false;
            }
            // The reservation belongs to this request until commit or this
            // failure path, including while the source is doing IO.
            if (!delivered)
                ReleaseReservation(request.bytes);
            --m_io_inflight;
            m_io_finished.notify_all();
        }
    }
};
} // namespace gta_rh::streaming

#if defined(GTA_RH_RESTORE_MAX)
#pragma pop_macro("max")
#undef GTA_RH_RESTORE_MAX
#endif
#if defined(GTA_RH_RESTORE_MIN)
#pragma pop_macro("min")
#undef GTA_RH_RESTORE_MIN
#endif

#endif
