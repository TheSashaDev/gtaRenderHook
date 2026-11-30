#include "tex_streaming.hpp"

#include <cassert>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>

using gta_rh::streaming::Config;
using gta_rh::streaming::CpuFeedback;
using gta_rh::streaming::DdsLayout;
using gta_rh::streaming::DdsFileSource;
using gta_rh::streaming::Stats;
using gta_rh::streaming::FrameId;
using gta_rh::streaming::ITextureSource;
using gta_rh::streaming::MipPayload;
using gta_rh::streaming::ResidencyManager;
using gta_rh::streaming::TextureId;
using gta_rh::streaming::TextureInfo;

class SyntheticSource final : public ITextureSource
{
  public:
    std::vector<MipPayload> ReadMipRange(TextureId texture, std::uint32_t first,
                                         std::uint32_t count) override
    {
        std::lock_guard<std::mutex> lock(mutex);
        calls.push_back(texture);
        std::vector<MipPayload> result;
        for (std::uint32_t offset = 0U; offset < count; ++offset)
        {
            const std::size_t size = m_bytes(texture, first + offset);
            result.push_back({first + offset, std::vector<std::uint8_t>(size, 0U)});
        }
        return result;
    }

    std::vector<TextureId> Calls() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        return calls;
    }

    std::size_t (*m_bytes)(TextureId, std::uint32_t) = [](TextureId, std::uint32_t) {
        return std::size_t(1024U);
    };

  private:
    mutable std::mutex mutex;
    std::vector<TextureId> calls;
};

static TextureInfo MakeTexture(TextureId id, std::size_t mip_bytes = 100U,
                               std::uint32_t mips = 8U)
{
    TextureInfo result;
    result.id = id;
    result.name = "texture_" + std::to_string(id);
    result.width = 4096U;
    result.height = 4096U;
    result.legacy_texture = id + 100000U;
    result.mip_bytes.assign(mips, mip_bytes);
    return result;
}

static void WaitAndUpload(ResidencyManager &manager, FrameId frame)
{
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        manager.ConsumeUploads(frame);
        if (manager.GetStats().upload_count > 0U)
            return;
    }
}

static void TestBudgetAndFloor()
{
    SyntheticSource source;
    source.m_bytes = [](TextureId, std::uint32_t) { return std::size_t(50U); };
    Config config;
    config.budget_bytes = 500U;
    config.upload_budget_bytes = 500U;
    config.resident_floor_mips = 3U;
    config.upgrade_confirm_frames = 1U;
    ResidencyManager manager(config, &source);
    manager.RegisterTexture(MakeTexture(1U, 50U));
    assert(manager.FloorBytes(1U) == 150U);
    manager.SubmitCpuFeedback({1U, 1.0F, 2048.0F, 2048.0F, 1.0F}, 1U);
    manager.BeginFrame(1U);
    WaitAndUpload(manager, 1U);
    const auto stats = manager.GetStats();
    assert(stats.resident_bytes + stats.reserved_bytes <= config.Budget());
    assert(manager.ResidentMinMip(1U) <= 5U); // no eviction below the last 3 mips
}

static void TestPriorityAndHysteresis()
{
    SyntheticSource source;
    source.m_bytes = [](TextureId, std::uint32_t) { return std::size_t(10U); };
    Config config;
    config.budget_bytes = 1000U;
    config.upload_budget_bytes = 1000U;
    config.resident_floor_mips = 2U;
    config.upgrade_confirm_frames = 2U;
    config.downgrade_delay_frames = 3U;
    ResidencyManager manager(config, &source);
    manager.RegisterTexture(MakeTexture(2U, 10U, 6U));
    manager.RegisterTexture(MakeTexture(3U, 10U, 6U));

    // One good frame is not enough to leave the floor: this is the upgrade side
    // of hysteresis, and avoids a one-frame camera/noise spike.
    manager.SubmitCpuFeedback({2U, 1.0F, 2048.0F, 2048.0F, 0.1F}, 1U);
    manager.BeginFrame(1U);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    assert(manager.GetStats().requested_count == 0U);
    manager.SubmitCpuFeedback({2U, 1.0F, 2048.0F, 2048.0F, 1.0F}, 2U);
    manager.SubmitCpuFeedback({3U, 1.0F, 2048.0F, 2048.0F, 0.2F}, 2U);
    manager.BeginFrame(2U);
    WaitAndUpload(manager, 2U);
    const auto calls = source.Calls();
    assert(!calls.empty());
    assert(calls.front() == 2U); // coverage*recency gives texture 2 first

    const std::uint32_t before = manager.ResidentMinMip(2U);
    for (FrameId frame = 3U; frame < 5U; ++frame)
    {
        manager.SubmitCpuFeedback({2U, 1.0F, 4096.0F, 4096.0F, 1.0F}, frame);
        manager.BeginFrame(frame);
    }
    assert(manager.ResidentMinMip(2U) <= before); // no oscillation eviction
}

static void TestUploadBudget()
{
    SyntheticSource source;
    source.m_bytes = [](TextureId, std::uint32_t) { return std::size_t(100U); };
    Config config;
    config.budget_bytes = 2000U;
    config.upload_budget_bytes = 150U;
    config.resident_floor_mips = 1U;
    config.upgrade_confirm_frames = 1U;
    ResidencyManager manager(config, &source);
    manager.RegisterTexture(MakeTexture(4U, 100U, 5U));
    manager.SubmitCpuFeedback({4U, 1.0F, 2048.0F, 2048.0F, 1.0F}, 1U);
    manager.BeginFrame(1U);
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    const std::size_t first = manager.ConsumeUploads(1U);
    assert(first <= 150U);
    const std::size_t second = manager.ConsumeUploads(2U);
    assert(second <= 150U);
}

static void TestDdsOffsets()
{
    const std::size_t header = 148U;
    const auto check = [header](DdsLayout::Format format, std::size_t first,
                                std::size_t second) {
        assert(DdsLayout::MipOffset(13U, 7U, 0U, format) == header);
        assert(DdsLayout::MipOffset(13U, 7U, 1U, format) == header + first);
        assert(DdsLayout::MipOffset(13U, 7U, 2U, format) == header + first + second);
    };
    check(DdsLayout::Format::bc1, 4U * 2U * 8U, 2U * 1U * 8U);
    check(DdsLayout::Format::bc5, 4U * 2U * 16U, 2U * 1U * 16U);
    check(DdsLayout::Format::bc7, 4U * 2U * 16U, 2U * 1U * 16U);
    check(DdsLayout::Format::rgba8, 13U * 7U * 4U, 6U * 3U * 4U);
}

static void TestCitySimulation()
{
    SyntheticSource source;
    source.m_bytes = [](TextureId, std::uint32_t) { return std::size_t(1024U); };
    Config config;
    config.budget_bytes = 64U * 1024U * 1024U;
    config.upload_budget_bytes = 4U * 1024U * 1024U;
    config.resident_floor_mips = 3U;
    config.upgrade_confirm_frames = 1U;
    config.downgrade_delay_frames = 6U;
    ResidencyManager manager(config, &source);
    for (TextureId id = 0U; id < 10000U; ++id)
        manager.RegisterTexture(MakeTexture(id, 1024U, 9U));

    std::size_t hits = 0U;
    std::size_t samples = 0U;
    for (FrameId frame = 1U; frame <= 120U; ++frame)
    {
        const TextureId center = static_cast<TextureId>((frame * 37U) % 10000U);
        for (TextureId index = 0U; index < 200U; ++index)
        {
            const TextureId id = static_cast<TextureId>((center + index) % 10000U);
            manager.SubmitCpuFeedback({id, 1.0F, 512.0F, 512.0F, 1.0F}, frame);
            hits += manager.Resolve(id) == ResidencyManager::Binding::Override ? 1U : 0U;
            ++samples;
        }
        manager.BeginFrame(frame);
        manager.WaitForIo();
        manager.ConsumeUploads(frame);
    }
    const auto stats = manager.GetStats();
    std::cout << "city_textures=10000 hit_rate=" << (100.0 * static_cast<double>(hits) /
        static_cast<double>(samples)) << "% peak_vram=" << stats.peak_bytes << " bytes\n";
    assert(stats.peak_bytes <= config.Budget());
    assert(samples == 24000U);
}

static void TestDdsValidation();
static void TestReservationAndFenceProtection();
static void TestFeedbackOrderAndBadPayload();

int main()
{
    TestBudgetAndFloor();
    TestPriorityAndHysteresis();
    TestUploadBudget();
    TestDdsOffsets();
    TestDdsValidation();
    TestReservationAndFenceProtection();
    TestFeedbackOrderAndBadPayload();
    TestCitySimulation();
    std::cout << "streaming tests passed\n";
    return 0;
}

#include <cstdio>
#include <fstream>
#include <limits>

static void Put32(std::vector<std::uint8_t> &bytes, std::size_t offset,
                  std::uint32_t value)
{
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
    bytes[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
}

static std::string WriteDds(const std::string &path, std::uint32_t width,
                            std::uint32_t height, std::uint32_t mips,
                            std::uint32_t fourcc, std::uint32_t dxgi,
                            std::uint32_t array_size, std::uint32_t caps2,
                            std::size_t payload_bytes)
{
    const bool dx10 = fourcc == 0x30315844U;
    std::vector<std::uint8_t> bytes((dx10 ? 148U : 128U) + payload_bytes, 0U);
    Put32(bytes, 0U, 0x20534444U);
    Put32(bytes, 4U, 124U);
    Put32(bytes, 12U, height);
    Put32(bytes, 16U, width);
    Put32(bytes, 28U, mips);
    Put32(bytes, 76U, 32U);
    Put32(bytes, 80U, 0x4U);
    Put32(bytes, 84U, fourcc);
    Put32(bytes, 112U, caps2);
    if (dx10)
    {
        Put32(bytes, 128U, dxgi);
        Put32(bytes, 132U, 3U); // D3D10_RESOURCE_DIMENSION_TEXTURE2D
        Put32(bytes, 140U, array_size);
    }
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char *>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
    }
    return path;
}

static void TestDdsValidation()
{
    const std::string base = "gta_rh_streaming_dds_test_";
    const std::string valid = WriteDds(base + "valid.dds", 13U, 7U, 2U,
                                       0x30315844U, 71U, 1U, 0U, 80U);
    DdsFileSource source;
    source.SetFile(7U, {valid, 1U, 1U, DdsLayout::Format::rgba8, 0U});
    const auto level = source.ReadMipRange(7U, 0U, 2U);
    assert(level.size() == 2U);
    assert(level.front().bytes.size() == 4U * 2U * 8U);
    assert(level.back().bytes.size() == 2U * 1U * 8U);

    const std::string legacy = WriteDds(base + "legacy.dds", 13U, 7U, 1U,
                                         0x31545844U, 0U, 1U, 0U, 64U);
    source.SetFile(11U, {legacy, 13U, 7U, DdsLayout::Format::bc1, 128U});
    assert(source.ReadMipRange(11U, 0U, 1U).front().bytes.size() == 64U);

    const std::string bc7 = WriteDds(base + "bc7.dds", 13U, 7U, 1U,
                                      0x30315844U, 98U, 1U, 0U, 128U);
    source.SetFile(12U, {bc7, 13U, 7U, DdsLayout::Format::bc7, 148U});
    assert(source.ReadMipRange(12U, 0U, 1U).front().bytes.size() == 128U);

    const std::string array = WriteDds(base + "array.dds", 4U, 4U, 1U,
                                       0x30315844U, 71U, 2U, 0U, 8U);
    source.SetFile(8U, {array, 4U, 4U, DdsLayout::Format::bc1, 148U});
    assert(source.ReadMipRange(8U, 0U, 1U).empty());

    const std::string short_file = WriteDds(base + "short.dds", 13U, 7U, 2U,
                                             0x30315844U, 71U, 1U, 0U, 8U);
    source.SetFile(9U, {short_file, 13U, 7U, DdsLayout::Format::bc1, 148U});
    assert(source.ReadMipRange(9U, 0U, 2U).empty());

    const std::string cube = WriteDds(base + "cube.dds", 4U, 4U, 1U,
                                      0x30315844U, 71U, 1U, 0x200U, 8U);
    source.SetFile(10U, {cube, 4U, 4U, DdsLayout::Format::bc1, 148U});
    assert(source.ReadMipRange(10U, 0U, 1U).empty());
    std::remove(valid.c_str());
    std::remove(array.c_str());
    std::remove(legacy.c_str());
    std::remove(bc7.c_str());
    std::remove(short_file.c_str());
    std::remove(cube.c_str());
    assert(DdsLayout::LevelBytes((std::numeric_limits<std::uint32_t>::max)(),
                                 (std::numeric_limits<std::uint32_t>::max)(),
                                 DdsLayout::Format::rgba8) ==
           (std::numeric_limits<std::size_t>::max)());
}

static void TestReservationAndFenceProtection()
{
    SyntheticSource source;
    source.m_bytes = [](TextureId, std::uint32_t) { return std::size_t(100U); };
    Config config;
    config.budget_bytes = 200U;
    config.upload_budget_bytes = 200U;
    config.resident_floor_mips = 1U;
    config.upgrade_confirm_frames = 1U;
    ResidencyManager manager(config, &source);
    manager.RegisterTexture(MakeTexture(20U, 100U, 3U));
    manager.SubmitCpuFeedback({20U, 1.0F, 4096.0F, 4096.0F, 1.0F}, 1U);
    manager.BeginFrame(1U);
    manager.WaitForIo();
    const Stats pending = manager.GetStats();
    assert(pending.resident_bytes + pending.reserved_bytes <= config.Budget());
    manager.MarkMipInUse(20U, 2U, 10U);
    manager.RegisterTexture(MakeTexture(21U, 100U, 3U));
    assert(manager.ResidentMinMip(20U) == 2U);
    manager.NotifyFrameComplete(10U);
}

static void TestFeedbackOrderAndBadPayload()
{
    SyntheticSource source;
    source.m_bytes = [](TextureId, std::uint32_t) { return std::size_t(10U); };
    Config config;
    config.budget_bytes = 1000U;
    config.upload_budget_bytes = 1000U;
    config.resident_floor_mips = 1U;
    config.upgrade_confirm_frames = 1U;
    ResidencyManager manager(config, &source);
    manager.RegisterTexture(MakeTexture(30U, 10U, 4U));
    manager.SubmitGpuFeedback({30U, 0U, 5U});
    manager.SubmitGpuFeedback({30U, 1U, 3U});
    manager.BeginFrame(5U);
    assert(manager.PendingUploads().size() >= 1U);
    assert(DdsLayout::MipOffset(1U, 1U, (std::numeric_limits<std::uint32_t>::max)(),
                                DdsLayout::Format::bc1) !=
           (std::numeric_limits<std::size_t>::max)());
}
