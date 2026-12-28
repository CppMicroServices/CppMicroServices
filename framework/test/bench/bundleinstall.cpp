#include <cstdlib>
#include <chrono>
#include <cppmicroservices/Bundle.h>
#include <cppmicroservices/BundleContext.h>
#include <cppmicroservices/BundleEvent.h>
#include <cppmicroservices/Framework.h>
#include <cppmicroservices/FrameworkEvent.h>
#include <cppmicroservices/FrameworkFactory.h>
#include <future>

#include "TestUtils.h"
#include "benchmark/benchmark.h"

class BundleInstallFixture : public ::benchmark::Fixture
{
  public:
    using benchmark::Fixture::SetUp;
    using benchmark::Fixture::TearDown;

    void
    SetUp(::benchmark::State const&)
    {
    }

    ~BundleInstallFixture() = default;

    static std::vector<cppmicroservices::Bundle>
    ConcurrentInstallHelper(cppmicroservices::Framework& framework, std::vector<std::string> const& bundlesToInstall)
    {
        using namespace cppmicroservices;
        auto fc = framework.GetBundleContext();

        std::vector<cppmicroservices::Bundle> bundles;
        for (auto const& b : bundlesToInstall)
        {
            auto bundle = testing::InstallLib(fc, b);
            bundles.push_back(bundle);
        }

        return bundles;
    }

  protected:
    void
    InstallWithCppFramework(benchmark::State& state, std::string const& bundleName)
    {
        using namespace std::chrono;
        using namespace cppmicroservices;

        auto framework = cppmicroservices::FrameworkFactory().NewFramework();
        framework.Start();
        auto context = framework.GetBundleContext();
        for (auto _ : state)
        {
            auto start = high_resolution_clock::now();
            auto bundle = testing::InstallLib(context, bundleName);
            auto end = high_resolution_clock::now();
            auto elapsed = duration_cast<duration<double>>(end - start);
            state.SetIterationTime(elapsed.count());
#ifdef US_BUILD_SHARED_LIBS
            bundle.Uninstall();
#endif
        }

        framework.Stop();
        framework.WaitForStop(std::chrono::milliseconds::zero());
    }

    void
    InstallConcurrently(benchmark::State& state, uint32_t numThreads)
    {
        using namespace std::chrono;

        std::string bundleBasePath = "bundles\\bundle_";
        auto framework = cppmicroservices::FrameworkFactory().NewFramework();
        framework.Start();

        // Generate paths to each bundle
        uint32_t count = 1;
        std::vector<std::string> str5kBundles(5000, bundleBasePath);
        std::transform(str5kBundles.begin(),
                       str5kBundles.end(),
                       str5kBundles.begin(),
                       [&count](std::string& s) -> std::string { return s.append(std::to_string(count++)); });

        // Split up bundles per thread
        uint32_t numBundlesToInstall = uint32_t(str5kBundles.size()) / numThreads;
        std::vector<std::string>::iterator lowerBound = str5kBundles.begin();
        std::vector<std::string>::iterator upperBound = str5kBundles.begin() + numBundlesToInstall;

        std::vector<std::vector<std::string>> bundlesToInstallPerThread;
        for (uint32_t i = 0; i < numThreads; i++)
        {
            bundlesToInstallPerThread.push_back(std::vector<std::string>(lowerBound, upperBound));

            lowerBound = upperBound;
            if (i + 1 == numThreads - 1)
            {
                upperBound = str5kBundles.end();
            }
            else if (i + 1 < numThreads)
            {
                // Don't do this if it is the last iteration of the for-loop,
                // if performed, exception is thrown.
                upperBound += numBundlesToInstall;
            }
        }

        std::vector<std::future<std::vector<cppmicroservices::Bundle>>> results;
        for (auto _ : state)
        {
            auto start = high_resolution_clock::now();

            for (auto const& bundlesToInstall : bundlesToInstallPerThread)
            {
                results.push_back(std::async(std::launch::async,
                                             ConcurrentInstallHelper,
                                             std::ref(framework),
                                             std::cref(bundlesToInstall)));
            }

            for (auto& res : results)
            {
                res.wait();
            }

            auto end = high_resolution_clock::now();
            auto elapsed_seconds = duration_cast<duration<double>>(end - start);
            state.SetIterationTime(elapsed_seconds.count());
        }

        framework.Stop();
        framework.WaitForStop(milliseconds::zero());
    }
};
BENCHMARK_DEFINE_F(BundleInstallFixture, BundleInstallCppFramework)
(benchmark::State& state) { InstallWithCppFramework(state, "dummyService"); }

BENCHMARK_DEFINE_F(BundleInstallFixture, LargeBundleInstallCppFramework)
(benchmark::State& state) { InstallWithCppFramework(state, "largeBundle"); }

#if defined(PERFORM_LARGE_CONCURRENCY_TEST)
BENCHMARK_DEFINE_F(BundleInstallFixture, ConcurrentBundleInstall1Thread)
(benchmark::State& state) { InstallConcurrently(state, 1); }

BENCHMARK_DEFINE_F(BundleInstallFixture, ConcurrentBundleInstall2Threads)
(benchmark::State& state) { InstallConcurrently(state, 2); }

BENCHMARK_DEFINE_F(BundleInstallFixture, ConcurrentBundleInstall4Threads)
(benchmark::State& state) { InstallConcurrently(state, 4); }

BENCHMARK_DEFINE_F(BundleInstallFixture, ConcurrentBundleInstallMaxThreads)
(benchmark::State& state) { InstallConcurrently(state, std::thread::hardware_concurrency()); }
BENCHMARK_DEFINE_F(BundleInstallFixture, ConcurrentBundleInstall1ThreadPerBundle)
(benchmark::State& state) { InstallConcurrently(state, 5000); }
#endif

// Register functions as benchmark
BENCHMARK_REGISTER_F(BundleInstallFixture, BundleInstallCppFramework)->UseManualTime();
BENCHMARK_REGISTER_F(BundleInstallFixture, LargeBundleInstallCppFramework)->UseManualTime();
#if defined(PERFORM_LARGE_CONCURRENCY_TEST)
BENCHMARK_REGISTER_F(BundleInstallFixture, ConcurrentBundleInstall1Thread)->UseManualTime();
BENCHMARK_REGISTER_F(BundleInstallFixture, ConcurrentBundleInstall2Threads)->UseManualTime();
BENCHMARK_REGISTER_F(BundleInstallFixture, ConcurrentBundleInstall4Threads)->UseManualTime();
BENCHMARK_REGISTER_F(BundleInstallFixture, ConcurrentBundleInstallMaxThreads)->UseManualTime();
BENCHMARK_REGISTER_F(BundleInstallFixture, ConcurrentBundleInstall1ThreadPerBundle)->UseManualTime();
#endif

// Installs N single-bundle files into one framework, then uninstalls them. Every install checks
// whether a bundle with the same symbolic name and version is already installed, so this shows
// how that lookup scales with the number of installed bundles.
// US_MANY_BUNDLES_DIR must name a directory holding bundle_0.zip ... bundle_<N-1>.zip, each a zip
// with one top-level directory bundle_<i>/ containing a manifest.json. Skipped if unset.
static void
InstallManyBundles(benchmark::State& state)
{
    using namespace std::chrono;

    // Read once on the benchmark thread before any framework threads exist, so the race that
    // concurrency-mt-unsafe warns about cannot happen here.
    char const* dir = std::getenv("US_MANY_BUNDLES_DIR"); // NOLINT(concurrency-mt-unsafe)
    if (dir == nullptr)
    {
        state.SkipWithError("US_MANY_BUNDLES_DIR is not set");
        return;
    }
    auto const n = static_cast<int>(state.range(0));
    std::vector<std::string> paths;
    for (int i = 0; i < n; ++i)
    {
        paths.push_back(std::string(dir) + "/bundle_" + std::to_string(i) + ".zip");
    }

    double installSeconds = 0;
    double uninstallSeconds = 0;
    for (auto _ : state)
    {
        auto framework = cppmicroservices::FrameworkFactory().NewFramework();
        framework.Start();
        auto context = framework.GetBundleContext();
        std::vector<cppmicroservices::Bundle> bundles;
        bundles.reserve(paths.size());

        auto t0 = high_resolution_clock::now();
        for (auto const& p : paths)
        {
            auto installed = context.InstallBundles(p);
            bundles.insert(bundles.end(), installed.begin(), installed.end());
        }
        auto t1 = high_resolution_clock::now();
        for (auto& b : bundles)
        {
            b.Uninstall();
        }
        auto t2 = high_resolution_clock::now();

        installSeconds += duration<double>(t1 - t0).count();
        uninstallSeconds += duration<double>(t2 - t1).count();
        state.SetIterationTime(duration<double>(t2 - t0).count());

        framework.Stop();
        framework.WaitForStop(milliseconds::zero());
    }
    auto const iterations = static_cast<double>(state.iterations());
    state.counters["install_ms"] = benchmark::Counter(installSeconds * 1000 / iterations);
    state.counters["uninstall_ms"] = benchmark::Counter(uninstallSeconds * 1000 / iterations);
}
BENCHMARK(InstallManyBundles)->RangeMultiplier(2)->Range(500, 8000)->UseManualTime()->Unit(benchmark::kMillisecond);
