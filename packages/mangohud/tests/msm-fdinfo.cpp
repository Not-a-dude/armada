#include <bits/stdc++.h>
#include <spdlog/spdlog.h>
#include <filesystem.h>
#define private public
#include "gpu_fdinfo.h"
#undef private
#include "gpu_fdinfo.cpp"

static int64_t sample_time = 1'000'000'000;
extern "C" int64_t os_time_get_nano(void) { return sample_time; }

int main(int argc, char **argv)
{
    assert(argc == 2);
    spdlog::set_level(spdlog::level::off);
    for (const auto& module : {"msm", "msm_drm", "msm_dpu"}) {
        GPU_fdinfo gpu(module, "", "", true);
        assert(gpu.drm_engine_type == "drm-engine-gpu");
        assert(gpu.drm_memory_type == "drm-resident-memory");
        gpu.kgsl_streams["gpu_busy_percentage"].open(argv[1]);
        gpu.fdinfo_data = {{{"drm-engine-gpu", "100000000 ns"}},
                           {{"drm-engine-gpu", "200000000 ns"}}};
        assert(gpu.get_gpu_load() == 0);
        sample_time += 1'000'000'000;
        gpu.fdinfo_data[0]["drm-engine-gpu"] = "350000000 ns";
        assert(gpu.get_gpu_load() == 25);
        sample_time += 1'000'000'000;
        assert(gpu.get_gpu_load() == 0);
        gpu.fdinfo_data[0]["drm-engine-gpu"] = "1 ns";
        sample_time += 1'000'000'000;
        assert(gpu.get_gpu_load() == 0);
        assert(gpu.get_gpu_load() == 0);
        gpu.fdinfo_data[0]["drm-engine-gpu"] = "2000000001 ns";
        sample_time += 1'000'000'000;
        assert(gpu.get_gpu_load() == 100);
        gpu.fdinfo_data.clear();
        assert(gpu.get_gpu_load() == 65);
        assert(gpu.get_gpu_load() == 65);
        gpu.fdinfo_data = {{{"drm-engine-gpu", "0 ns"}}};
        sample_time += 1'000'000'000;
        assert(gpu.get_gpu_load() == 0);
        gpu.fdinfo_data[0]["drm-engine-gpu"] = "500000000 ns";
        sample_time += 1'000'000'000;
        assert(gpu.get_gpu_load() == 50);
    }
    std::cout << "MSM fdinfo: all aliases, multi-client load, idle, reset, clamp and KGSL fallback passed\n";
}
